//
// Created by Vanishment on 2026/2/4.
// This file test tilemap loading logic.
// We define tilemap is a 2D grid of tiles, each tile has a renderable or logic resource.
// Each tilemap locate in a global quantized coordinate system, which indexed by a UInt4 (x, y, z, w),
// where (x, y) is the offset of the tilemap in global coordinate system,
// z is the depth of the tilemap (for layering),
// and w is the scale level of the tilemap (for LOD).
//

#include <cstdint>

#include "Container/Layout.h"
#include "Container/PlainObject.h"
#include "Container/Relation.h"
#include "Container/Span.h"
#include "Container/TypedContainer.h"
#include "Dispatcher/Dispatch.h"
#include "Dispatcher/ParallelRangeFor.h"
#include "Dispatcher/TaskHandle.h"
#include "Operator/IParallelRangeForOperator.h"

typedef std::uint32_t UInt;

struct UInt2 {
    union {
        UInt data[2];
        struct { UInt x, y; };
    };
};

struct UInt3 {
    union {
        UInt data[3];
        struct { UInt x, y, z; };
    };
};

struct UInt4 {
    union {
        UInt data[4];
        struct { UInt x, y, z, w; };
    };
};

struct TilemapConstants {
    static UInt TilePixelWidth;
    static UInt CoordinateInterleaveBits;
    static UInt ScaleCoefficient;
    static UInt CoordinateChannelBits;
};

UInt TilemapConstants::TilePixelWidth = 256;
UInt TilemapConstants::CoordinateChannelBits = 8;
UInt TilemapConstants::CoordinateInterleaveBits = 4;
UInt TilemapConstants::ScaleCoefficient = 4;

struct TilemapResource {

};

template <typename TImpl, typename TResource>
struct TilemapResourceHandle {
    TResource* pResource = nullptr;
    void Load() {
        static_cast<TImpl*>(this)->LoadImpl();
    }
    void Unload() {
        static_cast<TImpl*>(this)->UnloadImpl();
    }
};

template <typename TResourceHandle>
struct Tile {
    TResourceHandle resourceHandle;
    UInt2 coordinate;
};

enum TileLoadingState {
    NotLoaded = 0,
    Loading,
    Loaded,
    Error
};

struct TileLoadingStateInfo {
    int RefCount;
    TileLoadingState state;
};

template <typename TResourceHandle>
struct Tilemap {
    Span<Relation<Tilemap<TResourceHandle>, Tile<TResourceHandle>>> tiles;
    UInt2 size;
};

struct TilemapCoordinate {
    UInt4 offset;
};

struct TilemapLoadingSource {
    UInt2 coordinate;
    UInt4 offset;
};

enum TilemapLoadingState {
    NotLoaded = 0,
    NeedLoad,
    Loading,
    Loaded,
    Error
};

struct TilemapLoadingStateInfo {
    TilemapLoadingState currentState;
    TilemapLoadingState targetState;
    TaskHandle loadingTask;
};

/// <spec>
/// DetermineTilemapLoadingOp is responsible for determining whether a tilemap should be loaded or unloaded based on the intersection between the tilemap and loading sources.
/// Update targetState to NeedLoad if a tilemap intersect with any loading source and currentState is NotLoaded,
/// update targetState to NotLoaded if a tilemap does not intersect with any loading source and currentState is Loaded or Loading,
/// otherwise keep targetState unchanged (same with currentState).
/// </spec>
template <typename TTilemap>
struct DetermineTilemapLoadingOp : IParallelRangeForOperator<DetermineTilemapLoadingOp<TTilemap>> {
    /// <spec>
    /// Test if tilemap intersect with loading source.
    /// Formally, a tilemap is considered as a rect placed on 2D quantized coordinate system.
    /// `TilemapCoordinate::offset` holds a coordinate of bottom-left corner of the tilemap.
    /// `TilemapCoordinate::offset` is a 4 channel vector (x, y, z, w), where (x, y) is the position,
    /// z is the depth layer, and w is the scale level.
    /// The rect of tilemap placed on coordinate system is considered to cover area from
    /// (offset.x, offset.y) to (offset.x + size.x * scaleCoefficient^offset.w, offset.y + size.y * scaleCoefficient^offset.w),
    /// where size is `Tilemap::size`, and scaleCoefficient is `TilemapConstants::ScaleCoefficient`.
    /// For loading source, it's considered as a point located in a local scaled space formed by `TilemapLoadingSource::offset`.
    /// The actual coordinate of loading source in global coordinate system can be calculated as
    /// (offset.x + coordinate.x * scaleCoefficient^offset.w, offset.y + coordinate.y * scaleCoefficient^offset.w),
    /// where coordinate is `TilemapLoadingSource::coordinate`, w is the scale level of tilemap, and scaleCoefficient is `TilemapConstants::ScaleCoefficient`.
    /// Note: we encode source coordinate in local scaled space for precision purpose, since the global coordinate can be very large,
    /// which may not able to be expressed in UInt range.
    /// Return true if loading source located in the rect area of tilemap, false otherwise.
    /// Comparison should be done in global coordinate system, which means we need to transform tilemap rect and source point to global coordinate system before test.
    /// But don't forget scaled position may out of range of UInt, we need to branch out some must not intersect cases before actual intersection test to avoid overflow.
    /// </spec>
    bool Intersect(const TTilemap& tilemap,
        const TilemapCoordinate& tilemapCoordinate,
        const TilemapLoadingSource& loadingSource
        ) {
        // Early rejection: if z layers don't match, no intersection
        if (tilemapCoordinate.offset.z != loadingSource.offset.z) {
            return false;
        }

        // Compute scale factor for tilemap: scaleCoefficient^tilemap.w
        // According to spec, source coordinate is always scaled by tilemap's scale level
        // This allows sources and tilemaps at different scale levels to be compared in global space
        UInt tilemapScaleFactor = 1;
        for (UInt i = 0; i < tilemapCoordinate.offset.w; ++i) {
            tilemapScaleFactor *= TilemapConstants::ScaleCoefficient;
        }

        // Calculate tilemap bounds in global coordinate system
        // Bottom-left corner is directly from offset
        UInt tilemapMinX = tilemapCoordinate.offset.x;
        UInt tilemapMinY = tilemapCoordinate.offset.y;

        // Calculate scaled tile size using tilemap's scale factor
        UInt tilemapSizeScaledX = tilemap.size.x * tilemapScaleFactor;
        UInt tilemapSizeScaledY = tilemap.size.y * tilemapScaleFactor;

        // Calculate loading source position in global coordinate system
        // According to spec: offset + coordinate * scaleCoefficient^(tilemap.w)
        // The source coordinate is scaled by TILEMAP's scale level, not source's own scale level
        UInt sourceScaledX = loadingSource.coordinate.x * tilemapScaleFactor;
        UInt sourceScaledY = loadingSource.coordinate.y * tilemapScaleFactor;

        // Early rejection: Check if source would be before tilemap (avoids underflow in comparison)
        // If source offset is less than tilemap offset, and the scaled coordinate cannot bridge the gap
        if (loadingSource.offset.x < tilemapMinX) {
            UInt gapX = tilemapMinX - loadingSource.offset.x;
            if (sourceScaledX < gapX) {
                return false; // Source is definitely before tilemap in X
            }
        }
        if (loadingSource.offset.y < tilemapMinY) {
            UInt gapY = tilemapMinY - loadingSource.offset.y;
            if (sourceScaledY < gapY) {
                return false; // Source is definitely before tilemap in Y
            }
        }

        // Early rejection: Check if source would be after tilemap (avoids overflow in comparison)
        // If tilemap ends before source starts
        if (tilemapMinX < loadingSource.offset.x) {
            UInt gapX = loadingSource.offset.x - tilemapMinX;
            if (tilemapSizeScaledX <= gapX) {
                return false; // Tilemap ends before source starts in X
            }
        }
        if (tilemapMinY < loadingSource.offset.y) {
            UInt gapY = loadingSource.offset.y - tilemapMinY;
            if (tilemapSizeScaledY <= gapY) {
                return false; // Tilemap ends before source starts in Y
            }
        }

        // Check for overflow when computing tilemap max bounds
        if (tilemapMinX > UINT32_MAX - tilemapSizeScaledX ||
            tilemapMinY > UINT32_MAX - tilemapSizeScaledY) {
            // Tilemap max would overflow - this means tilemap extends very far
            // We need to check if source position would be valid
            // Only proceed if source computation won't overflow
            if (loadingSource.offset.x > UINT32_MAX - sourceScaledX ||
                loadingSource.offset.y > UINT32_MAX - sourceScaledY) {
                // Both would overflow - can't safely compare
                // This is an edge case; conservatively return false
                return false;
            }
            // Source is valid, tilemap extends to near-infinity
            // Source is inside if it's >= tilemap min (which we can check safely)
            UInt sourceGlobalX = loadingSource.offset.x + sourceScaledX;
            UInt sourceGlobalY = loadingSource.offset.y + sourceScaledY;
            return (sourceGlobalX >= tilemapMinX && sourceGlobalY >= tilemapMinY);
        }

        UInt tilemapMaxX = tilemapMinX + tilemapSizeScaledX;
        UInt tilemapMaxY = tilemapMinY + tilemapSizeScaledY;

        // Check for overflow when computing source global position
        if (loadingSource.offset.x > UINT32_MAX - sourceScaledX ||
            loadingSource.offset.y > UINT32_MAX - sourceScaledY) {
            // Source position would overflow - source is very far from origin
            // Tilemap bounds are valid (we already checked above)
            // If source would overflow, it must be beyond any reasonable tilemap
            return false;
        }

        UInt sourceGlobalX = loadingSource.offset.x + sourceScaledX;
        UInt sourceGlobalY = loadingSource.offset.y + sourceScaledY;

        // Test if source point is inside tilemap rectangle in global coordinate system
        // Rectangle includes [min, max) - left and bottom edges included, right and top excluded
        bool intersects = (sourceGlobalX >= tilemapMinX && sourceGlobalX < tilemapMaxX &&
                          sourceGlobalY >= tilemapMinY && sourceGlobalY < tilemapMaxY);

        return intersects;
    }

    TaskHandle operator()(Span<TTilemap> tilemaps,
        Span<TilemapCoordinate> tilemapCoordinates,
        Span<TilemapLoadingSource> tilemapLoadingSources,
        Span<TilemapLoadingStateInfo> tilemapLoadingStates,
        int threadId, int taskId) {
        for (int i = 0; i < tilemaps.Size(); ++i) {
            bool anySourceIntersect = false;
            for (int j = 0; j < tilemapLoadingSources.Size(); ++j) {
                anySourceIntersect = anySourceIntersect || Intersect(tilemaps[i], tilemapCoordinates[i], tilemapLoadingSources[j]);
            }

            if (anySourceIntersect) {
                // Mark need load tilemap if not loaded
                if (tilemapLoadingStates[i].currentState == TilemapLoadingState::NotLoaded) {
                    tilemapLoadingStates[i].targetState = TilemapLoadingState::NeedLoad;
                } else {
                    // Keep current state unchanged
                    tilemapLoadingStates[i].targetState = tilemapLoadingStates[i].currentState;
                }
            }
            else {
                // Mark need unload tilemap if loaded or loading
                if (tilemapLoadingStates[i].currentState == TilemapLoadingState::Loaded ||
                    tilemapLoadingStates[i].currentState == TilemapLoadingState::Loading) {
                    tilemapLoadingStates[i].targetState = TilemapLoadingState::NotLoaded;
                } else {
                    // Keep current state unchanged
                    tilemapLoadingStates[i].targetState = tilemapLoadingStates[i].currentState;
                }
            }
        }
        return TaskHandle();
    }
};

/// <spec>
/// Add ref count to stateInfo, load tile resource if ref count increase from 0, and update stateInfo to Loading. Do nothing if ref count already greater than 0.
/// Special case: if state is Error, don't try to load resource again, just keep it in Error state.
/// </spec>
template <typename TTilemapResourceHandle>
struct TileLoadingOperator {
    TaskHandle operator()(Span<Tile<TTilemapResourceHandle>> tile, Span<TileLoadingStateInfo> stateInfo) {
        for (int i = 0; i < tile.Size(); ++i) {
            // Don't attempt to load if in error state
            if (stateInfo[i].state == TileLoadingState::Error) {
                continue;
            }

            // Increment ref count
            stateInfo[i].RefCount++;

            // If ref count was 0 and now becomes 1, start loading
            if (stateInfo[i].RefCount == 1) {
                tile[i].resourceHandle.Load();
                stateInfo[i].state = TileLoadingState::Loading;
            }
        }
        return TaskHandle();
    }
};

/// <spec>
/// Decrease ref count to stateInfo, unload tile resource if ref count decrease to 0, and update stateInfo to NotLoaded. Do nothing if ref count still greater than 0 after decrease.
/// </spec>
template <typename TTilemapResourceHandle>
struct TileUnloadOperator {
    TaskHandle operator()(Span<Tile<TTilemapResourceHandle>> tile, Span<TileLoadingStateInfo> stateInfo) {
        for (int i = 0; i < tile.Size(); ++i) {
            // Decrement ref count
            stateInfo[i].RefCount--;

            // If ref count reaches 0, unload the resource
            if (stateInfo[i].RefCount == 0) {
                tile[i].resourceHandle.Unload();
                stateInfo[i].state = TileLoadingState::NotLoaded;
            }
        }
        return TaskHandle();
    }
};

/// <spec>
/// For given tilemap, iterate over all its tiles, dispatch `TileLoadingOperator` for each tile to load its resource.
/// </spec>
template <typename TTilemapResourceHandle>
struct TilemapLoadingOperator {
    TaskHandle operator()(PlainObject<TypedContainer> world, Span<Tilemap<TTilemapResourceHandle>> tilemap) {
        TaskHandle deps;
        for (int i = 0; i < tilemap.Size(); ++i) {
            auto tiles = tilemap[i].tiles;
            for (int j = 0; j < tiles.Size(); ++j) {
                // Get tile data from the world using the relation index
                auto tileData = world.value.Get<Tile<TTilemapResourceHandle>>();
                auto tileStateData = world.value.Get<TileLoadingStateInfo>();

                // Create spans for the specific tile using Subspan
                auto tileSpan = tileData.Subspan(tiles[j].index, 1);
                auto stateSpan = tileStateData.Subspan(tiles[j].index, 1);

                // Dispatch tile loading operator
                deps = Dispatch(TileLoadingOperator<TTilemapResourceHandle>{}, deps, tileSpan, stateSpan);
            }
        }
        return deps;
    }
};

/// <spec>
/// For given tilemap, iterate over all its tiles, dispatch `TileUnloadOperator` for each tile to unload its resource.
/// </spec>
template <typename TTilemapResourceHandle>
struct TilemapUnloadingOperator {
    TaskHandle operator()(PlainObject<TypedContainer> world, Span<Tilemap<TTilemapResourceHandle>> tilemap) {
        TaskHandle deps;
        for (int i = 0; i < tilemap.Size(); ++i) {
            auto tiles = tilemap[i].tiles;
            for (int j = 0; j < tiles.Size(); ++j) {
                // Get tile data from the world using the relation index
                auto tileData = world.value.Get<Tile<TTilemapResourceHandle>>();
                auto tileStateData = world.value.Get<TileLoadingStateInfo>();

                // Create spans for the specific tile using Subspan
                auto tileSpan = tileData.Subspan(tiles[j].index, 1);
                auto stateSpan = tileStateData.Subspan(tiles[j].index, 1);

                // Dispatch tile unload operator
                deps = Dispatch(TileUnloadOperator<TTilemapResourceHandle>{}, deps, tileSpan, stateSpan);
            }
        }
        return deps;
    }
};

/// <spec>
/// For each tilemap, finish following tasks:
/// 1. If a tilemap has "currentState == NotLoaded" and "targetState == NeedLoad", load the tilemap resource and update currentState to Loading.
/// 2. If a tilemap has "currentState == Loading", check if the loading is finished. If finished, update currentState to Loaded. If failed, update currentState to Error.
/// 3. If a tilemap has "currentState == Loaded" and "targetState == NotLoaded", unload the tilemap resource and update currentState to NotLoaded.
/// 4. If a tilemap has "currentState == Loading" and "targetState == NotLoaded", cancel the loading operation, unload the tilemap resource if necessary, and update currentState to NotLoaded.
/// If a tilemap currentState become Loading from NotLoaded, dispatch a `TilemapLoadingOperator` for the tilemap. Update `TilemapLoadingStateInfo::loadingTask` with the returned TaskHandle of the dispatched operator, so that it can be tracked and cancelled if necessary.
/// If a tilemap currentState become NotLoaded from Loaded, dispatch a `TilemapUnloadingOperator` for the tilemap.
/// If a tilemap currentState become NotLoaded from Loading, get previous scheduled TaskHandle from `TilemapLoadingStateInfo`, cancel if it's not start running. Dispatch a `TilemapUnloadingOperator` in otherwise.
/// </spec>
template <typename TTilemapResourceHandle>
struct TilemapLoadingDispatchOperator : IParallelRangeForOperator<TilemapLoadingDispatchOperator<TTilemapResourceHandle>> {
    TaskHandle operator()(
        PlainObject<TypedContainer> world,
        Span<Tilemap<TTilemapResourceHandle>> tilemaps,
        Span<TilemapLoadingStateInfo> loadingStates,
        int threadId, int taskId
    ) {
        TaskHandle deps;

        for (int i = 0; i < tilemaps.Size(); ++i) {
            auto& state = loadingStates[i];

            // Case 1: NotLoaded -> Loading (need to load)
            if (state.currentState == TilemapLoadingState::NotLoaded &&
                state.targetState == TilemapLoadingState::NeedLoad) {
                Span<Tilemap<TTilemapResourceHandle>> tilemapSpan(&tilemaps[i], 1);
                state.loadingTask = Dispatch(TilemapLoadingOperator<TTilemapResourceHandle>{},
                                            deps, world, tilemapSpan);
                state.currentState = TilemapLoadingState::Loading;
            }
            // Case 2: Loading state - check if finished
            // Note: This requires task completion checking API which is not yet implemented
            // For now, we'll leave this as a placeholder
            else if (state.currentState == TilemapLoadingState::Loading) {
                // TODO: Check if state.loadingTask is finished
                // If finished successfully: state.currentState = TilemapLoadingState::Loaded;
                // If failed: state.currentState = TilemapLoadingState::Error;
            }
            // Case 3: Loaded -> NotLoaded (need to unload)
            else if (state.currentState == TilemapLoadingState::Loaded &&
                     state.targetState == TilemapLoadingState::NotLoaded) {
                Span<Tilemap<TTilemapResourceHandle>> tilemapSpan(&tilemaps[i], 1);
                deps = Dispatch(TilemapUnloadingOperator<TTilemapResourceHandle>{},
                              deps, world, tilemapSpan);
                state.currentState = TilemapLoadingState::NotLoaded;
            }
            // Case 4: Loading -> NotLoaded (cancel loading and unload)
            else if (state.currentState == TilemapLoadingState::Loading &&
                     state.targetState == TilemapLoadingState::NotLoaded) {
                // Try to cancel the loading task if it hasn't started yet
                bool cancelled = state.loadingTask.Cancel();

                if (!cancelled) {
                    // Task is already running, dispatch unload operator
                    Span<Tilemap<TTilemapResourceHandle>> tilemapSpan(&tilemaps[i], 1);
                    deps = Dispatch(TilemapUnloadingOperator<TTilemapResourceHandle>{},
                                  deps, world, tilemapSpan);
                }

                state.currentState = TilemapLoadingState::NotLoaded;
            }
        }

        return deps;
    }
};

/// <spec>
/// Operator used for update states for each tile.
/// If tile in "Loading" state, test if the loading task is finished, and update state to Loaded or Error accordingly.
/// </spec>
struct TileLoadingStateUpdateOperator : IParallelRangeForOperator<TileLoadingStateUpdateOperator> {
    TaskHandle operator()(
        Span<TileLoadingStateInfo> tileStates,
        int threadId, int taskId
    ) {
        for (int i = 0; i < tileStates.Size(); ++i) {
            if (tileStates[i].state == TileLoadingState::Loading) {
                // TODO: Check if the loading task is finished
                // This requires a way to check individual tile loading completion
                // For now, we assume immediate loading and set to Loaded
                // In a real implementation, this would check the async task status
                // tileStates[i].state = TileLoadingState::Loaded; // or Error on failure
            }
        }
        return TaskHandle();
    }
};

/// <spec>
/// Operator used for update states for each tilemap.
/// If all tiles used by the tilemap are in one of "Loaded" or "Error" state, and the tilemap is in "Loading" state, update tilemap state to Loaded.
/// </spec>
template <typename TTilemapResourceHandle>
struct TilemapLoadingStateUpdateOperator : IParallelRangeForOperator<TilemapLoadingStateUpdateOperator<TTilemapResourceHandle>> {
    TaskHandle operator()(
        PlainObject<TypedContainer> world,
        Span<Tilemap<TTilemapResourceHandle>> tilemaps,
        Span<TilemapLoadingStateInfo> tilemapStates,
        int threadId, int taskId
    ) {
        auto tileStates = world.value.Get<TileLoadingStateInfo>();

        for (int i = 0; i < tilemaps.Size(); ++i) {
            // Only check tilemaps that are currently loading
            if (tilemapStates[i].currentState == TilemapLoadingState::Loading) {
                bool allTilesFinished = true;
                auto tiles = tilemaps[i].tiles;

                // Check if all tiles are either Loaded or Error
                for (int j = 0; j < tiles.Size(); ++j) {
                    auto tileState = tileStates[tiles[j].index].state;
                    if (tileState != TileLoadingState::Loaded &&
                        tileState != TileLoadingState::Error) {
                        allTilesFinished = false;
                        break;
                    }
                }

                // If all tiles finished loading, update tilemap state to Loaded
                if (allTilesFinished) {
                    tilemapStates[i].currentState = TilemapLoadingState::Loaded;
                }
            }
        }

        return TaskHandle();
    }
};

/// <spec>
/// Implementation of TilemapResourceHandle for test.
/// </spec>
struct TilemapResourceHandleStub : public TilemapResourceHandle<TilemapResourceHandleStub, TilemapResource> {
    // TODO:
};


/// <spec>
/// Init operations for tilemap loader.
/// Create all necessary container for tilemap loading system.
/// </spec>
template <typename TTilemapResourceHandle>
struct TilemapLoaderInitOperator {
    typedef Layout<TileLoadingStateInfo, Tile<TTilemapResourceHandle>> TileLayout;
    TaskHandle operator()(PlainObject<TypedContainer> world) {      // TODO: maybe we should support PlainObject<TypedContainer&> and PlainObject<const TypedContainer&> to eliminate copy
        world.value.Create<Tilemap<TTilemapResourceHandle>>();
        world.value.Create<TilemapCoordinate>();
        world.value.Create<TilemapLoadingSource>();
        world.value.Create<TilemapLoadingStateInfo>();

        // Create tile-related containers
        world.value.Create<Tile<TTilemapResourceHandle>>();
        world.value.Create<TileLoadingStateInfo>();

        world.value.CreateLayout<TileLayout>();
        return TaskHandle();
    }
};

template <typename TTilemapResourceHandle>
struct TilemapLoaderUpdateOperator {
    DetermineTilemapLoadingOp<Tilemap<TTilemapResourceHandle>> determineLoadingOp;
    TaskHandle operator()(PlainObject<TypedContainer> world) {
        auto deps = TaskHandle();
        auto tilemaps = world.Get<Tilemap<TTilemapResourceHandle>>();
        auto tilemapCoordinates = world.Get<TilemapCoordinate>();
        auto tilemapLoadingSources = world.Get<TilemapLoadingSource>();
        auto tilemapLoadingStates = world.Get<TilemapLoadingStateInfo>();
        deps = ParallelRangeFor(determineLoadingOp, deps,
            TileableVector(tilemaps),
            TileableVector(tilemapCoordinates),
            tilemapLoadingSources,
            TileableVector(tilemapLoadingStates));
        return deps;
    }
};

/// <spec>
/// Destroy operations for tilemap loader.
/// </spec>
template <typename TTilemapResourceHandle>
struct TilemapLoaderDestroyOperator {
    typedef typename TilemapLoaderInitOperator<TTilemapResourceHandle>::TileLayout TileLayout;
    TaskHandle operator()(PlainObject<TypedContainer> world) {
        world.value.DestroyLayout<TileLayout>();
        return TaskHandle();
    }
};

int main() {

    return 0;
}