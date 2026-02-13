# Tilemap Loader System Development Guide

**Version:** 1.0  
**Date:** February 8, 2026  
**Target Audience:** Developers implementing tilemap loading systems for game engines

---

## Table of Contents

1. [Overview](#overview)
2. [System Architecture](#system-architecture)
3. [Core Concepts](#core-concepts)
4. [Component Specifications](#component-specifications)
5. [Implementation Guide](#implementation-guide)
6. [Coordinate System Details](#coordinate-system-details)
7. [State Management](#state-management)
8. [Common Patterns](#common-patterns)
9. [Reference Implementation](#reference-implementation)

---

## Overview

### What is the Tilemap Loader System?

The Tilemap Loader System is a data-driven, asynchronous framework for managing tilemap resources in game engines. It handles:
- **Dynamic loading/unloading** of tilemaps based on camera/player position
- **Multi-level LOD** (Level of Detail) support via scale levels
- **Reference counting** for shared tile resources
- **Parallel processing** of loading operations
- **State management** for async resource lifecycle

### Key Features

✅ **Quantized Coordinate System**: Tilemaps positioned on a 4D grid (x, y, z, w)  
✅ **Automatic LOD**: Scale level (w) determines tilemap resolution  
✅ **Reference Counting**: Tiles shared between tilemaps are loaded once  
✅ **Async Loading**: Non-blocking resource loading with state tracking  
✅ **Parallel Processing**: Uses `ParallelRangeForOperator` for efficient batch operations  
✅ **Intersection Testing**: Smart detection of which tilemaps should be loaded

---

## System Architecture

### Component Hierarchy

```
┌─────────────────────────────────────────────────────────────┐
│                  Tilemap Loading System                      │
└───────────────────────────┬─────────────────────────────────┘
                            │
        ┌───────────────────┼───────────────────┐
        ▼                   ▼                   ▼
  ┌───────────┐      ┌────────────┐     ┌──────────────┐
  │  Tilemap  │      │ Loading    │     │   Tile       │
  │  Manager  │      │ Sources    │     │   Manager    │
  └─────┬─────┘      └─────┬──────┘     └──────┬───────┘
        │                  │                    │
        │   Intersection   │                    │
        │   Testing        │                    │
        └──────────────────┴────────────────────┘
                           │
                ┌──────────┴──────────┐
                ▼                     ▼
          ┌──────────┐          ┌─────────┐
          │ Loading  │          │Unloading│
          │ Operator │          │Operator │
          └──────────┘          └─────────┘
```

### Data Flow

```
1. Update Loading Sources
   └─> DetermineTilemapLoadingOp
       └─> Intersect() for each tilemap-source pair
           └─> Update targetState (NeedLoad / NotLoaded)

2. Dispatch Loading Operations
   └─> TilemapLoadingDispatchOperator
       ├─> NotLoaded → Loading: TilemapLoadingOperator
       │   └─> TileLoadingOperator (increment ref count)
       ├─> Loading → Loaded: Check task completion
       ├─> Loaded → NotLoaded: TilemapUnloadingOperator
       └─> Loading → NotLoaded: Cancel + TilemapUnloadingOperator
           └─> TileUnloadOperator (decrement ref count)

3. Update Loading States
   └─> TileLoadingStateUpdateOperator (check tile task status)
   └─> TilemapLoadingStateUpdateOperator (check all tiles done)
```

---

## Core Concepts

### 1. Quantized Coordinate System

Tilemaps are positioned using **UInt4 coordinates** (x, y, z, w):

```cpp
struct UInt4 {
    UInt x;  // Horizontal offset in global space
    UInt y;  // Vertical offset in global space
    UInt z;  // Depth layer (for rendering order)
    UInt w;  // Scale level (LOD)
};
```

**Scale Factor Calculation:**
```cpp
UInt scaleFactor = pow(ScaleCoefficient, w);
// Default ScaleCoefficient = 4
// w=0: scaleFactor=1   (highest detail)
// w=1: scaleFactor=4
// w=2: scaleFactor=16  (lowest detail)
```

**Tilemap Bounds:**
```cpp
// Bottom-left corner (inclusive)
globalMin = (offset.x, offset.y)

// Top-right corner (exclusive)
globalMax = (offset.x + size.x * scaleFactor,
             offset.y + size.y * scaleFactor)
```

### 2. Loading Sources

Loading sources represent points of interest (camera, player) that trigger tilemap loading:

```cpp
struct TilemapLoadingSource {
    UInt2 coordinate;  // Local coordinate in scaled space
    UInt4 offset;      // Base offset + scale level
};
```

**Global Position Calculation:**
```cpp
UInt sourceScaleFactor = pow(ScaleCoefficient, tilemapW);
globalX = offset.x + coordinate.x * sourceScaleFactor;
globalY = offset.y + coordinate.y * sourceScaleFactor;
```

**Why Local Coordinates?**  
Prevents overflow when dealing with very large worlds. The local coordinate stays within UInt range while the base offset can be at any world position.

### 3. Tile Reference Counting

Tiles can be shared between multiple tilemaps. Reference counting ensures:
- **Efficient Memory**: Load once, use many times
- **Safe Unloading**: Only unload when no tilemaps reference the tile

```cpp
struct TileLoadingStateInfo {
    int RefCount;              // Number of tilemaps using this tile
    TileLoadingState state;    // NotLoaded, Loading, Loaded, Error
};
```

**Loading Logic:**
```cpp
RefCount++;
if (RefCount == 1) {
    // First reference - start loading
    resourceHandle.Load();
    state = Loading;
}
```

**Unloading Logic:**
```cpp
RefCount--;
if (RefCount == 0) {
    // Last reference - unload resource
    resourceHandle.Unload();
    state = NotLoaded;
}
```

### 4. State Machine

**Tile States:**
- `NotLoaded`: No resource loaded
- `Loading`: Async load in progress
- `Loaded`: Resource ready to use
- `Error`: Load failed (don't retry)

**Tilemap States:**
- `NotLoaded`: No tiles loading
- `NeedLoad`: Detected need to load (intermediate state)
- `Loading`: Tiles are being loaded
- `Loaded`: All tiles ready
- `Error`: One or more tiles failed

---

## Component Specifications

### DetermineTilemapLoadingOp

**Purpose:** Determine which tilemaps should be loaded/unloaded based on intersection with loading sources.

**Spec:**
```
For each tilemap:
  If intersects ANY loading source AND currentState == NotLoaded:
    → targetState = NeedLoad
  Else if NOT intersects ANY loading source AND currentState in {Loaded, Loading}:
    → targetState = NotLoaded
  Else:
    → targetState = currentState (no change)
```

**Key Method: Intersect()**

Tests if a loading source point falls within a tilemap rectangle in global coordinate space.

**Implementation Considerations:**
1. **Z-layer matching**: Early reject if `tilemap.z != source.z`
2. **Overflow prevention**: Check for potential overflow before calculations
3. **Early rejection**: Use gap tests to avoid expensive calculations
4. **Scale factor**: Apply to both tilemap size and source position

**Example:**
```cpp
// Early rejection: different layers
if (tilemapCoordinate.offset.z != loadingSource.offset.z) {
    return false;
}

// Calculate scale factor
UInt scaleFactor = pow(ScaleCoefficient, tilemapCoordinate.offset.w);

// Tilemap bounds
UInt minX = tilemapCoordinate.offset.x;
UInt maxX = minX + tilemap.size.x * scaleFactor;

// Source position
UInt sourceX = loadingSource.offset.x + 
               loadingSource.coordinate.x * scaleFactor;

// Test intersection
return (sourceX >= minX && sourceX < maxX && ...);
```

### TileLoadingOperator

**Purpose:** Increment tile reference count and initiate loading if needed.

**Spec:**
```
For each tile:
  If state == Error:
    → Skip (don't retry failed loads)
  
  RefCount++
  
  If RefCount == 1:
    → resourceHandle.Load()
    → state = Loading
```

**Usage:** Called by `TilemapLoadingOperator` for each tile in a tilemap.

### TileUnloadOperator

**Purpose:** Decrement tile reference count and unload if no longer needed.

**Spec:**
```
For each tile:
  RefCount--
  
  If RefCount == 0:
    → resourceHandle.Unload()
    → state = NotLoaded
```

**Usage:** Called by `TilemapUnloadingOperator` for each tile in a tilemap.

### TilemapLoadingOperator

**Purpose:** Iterate over all tiles in a tilemap and dispatch loading operations.

**Spec:**
```
For given tilemap:
  For each tile relation:
    Get tile data from world using relation.index
    Dispatch TileLoadingOperator for this tile
```

**Implementation Pattern:**
```cpp
TaskHandle operator()(PlainObject<TypedContainer> world, 
                      Span<Tilemap<THandle>> tilemap) {
    TaskHandle deps;
    for (int i = 0; i < tilemap.Size(); ++i) {
        auto tiles = tilemap[i].tiles;  // Span<Relation<Tilemap, Tile>>
        for (int j = 0; j < tiles.Size(); ++j) {
            // Use relation index to get tile data
            auto tileData = world.value.Get<Tile<THandle>>();
            auto stateData = world.value.Get<TileLoadingStateInfo>();
            
            auto tileSpan = tileData.Subspan(tiles[j].index, 1);
            auto stateSpan = stateData.Subspan(tiles[j].index, 1);
            
            deps = Dispatch(TileLoadingOperator<THandle>{}, 
                          deps, tileSpan, stateSpan);
        }
    }
    return deps;
}
```

### TilemapUnloadingOperator

**Purpose:** Iterate over all tiles in a tilemap and dispatch unloading operations.

**Spec:**
```
For given tilemap:
  For each tile relation:
    Get tile data from world using relation.index
    Dispatch TileUnloadOperator for this tile
```

**Implementation:** Nearly identical to `TilemapLoadingOperator`, but dispatches `TileUnloadOperator` instead.

### TilemapLoadingDispatchOperator

**Purpose:** Handle state transitions for tilemaps and dispatch appropriate loading/unloading operations.

**Spec:**
```
For each tilemap:
  
  Case 1: NotLoaded → Loading
    If currentState == NotLoaded AND targetState == NeedLoad:
      → Dispatch TilemapLoadingOperator
      → Store TaskHandle in loadingTask
      → currentState = Loading
  
  Case 2: Loading → Loaded/Error
    If currentState == Loading:
      → Check if loadingTask is finished
      → If success: currentState = Loaded
      → If failed: currentState = Error
  
  Case 3: Loaded → NotLoaded
    If currentState == Loaded AND targetState == NotLoaded:
      → Dispatch TilemapUnloadingOperator
      → currentState = NotLoaded
  
  Case 4: Loading → NotLoaded (cancellation)
    If currentState == Loading AND targetState == NotLoaded:
      → Try to cancel loadingTask
      → If already running: Dispatch TilemapUnloadingOperator
      → currentState = NotLoaded
```

**Important:** This operator must implement `IParallelRangeForOperator` interface.

### TileLoadingStateUpdateOperator

**Purpose:** Check completion status of tile loading tasks.

**Spec:**
```
For each tile:
  If state == Loading:
    → Check if loading task is finished
    → If success: state = Loaded
    → If failed: state = Error
```

**Note:** Requires backend support for checking task completion status.

### TilemapLoadingStateUpdateOperator

**Purpose:** Update tilemap state when all tiles are loaded.

**Spec:**
```
For each tilemap:
  If currentState == Loading:
    Check all tiles used by this tilemap
    
    If all tiles are in {Loaded, Error}:
      → currentState = Loaded
```

**Implementation:**
```cpp
auto tileStates = world.value.Get<TileLoadingStateInfo>();

for (int i = 0; i < tilemaps.Size(); ++i) {
    if (tilemapStates[i].currentState == Loading) {
        bool allDone = true;
        auto tiles = tilemaps[i].tiles;
        
        for (int j = 0; j < tiles.Size(); ++j) {
            auto state = tileStates[tiles[j].index].state;
            if (state != Loaded && state != Error) {
                allDone = false;
                break;
            }
        }
        
        if (allDone) {
            tilemapStates[i].currentState = Loaded;
        }
    }
}
```

---

## Implementation Guide

### Step 1: Define Data Structures

```cpp
// Basic types
typedef std::uint32_t UInt;

struct UInt2 { UInt x, y; };
struct UInt3 { UInt x, y, z; };
struct UInt4 { UInt x, y, z, w; };

// Configuration
struct TilemapConstants {
    static UInt TilePixelWidth;          // e.g., 256
    static UInt CoordinateInterleaveBits; // e.g., 4
    static UInt ScaleCoefficient;         // e.g., 4
    static UInt CoordinateChannelBits;    // e.g., 8
};

// Resource handle (implement load/unload)
template <typename TImpl, typename TResource>
struct TilemapResourceHandle {
    TResource* pResource = nullptr;
    void Load() { static_cast<TImpl*>(this)->LoadImpl(); }
    void Unload() { static_cast<TImpl*>(this)->UnloadImpl(); }
};

// Tile
template <typename TResourceHandle>
struct Tile {
    TResourceHandle resourceHandle;
    UInt2 coordinate;
};

// Tilemap
template <typename TResourceHandle>
struct Tilemap {
    Span<Relation<Tilemap, Tile<TResourceHandle>>> tiles;
    UInt2 size;
};

// State tracking
enum TileLoadingState {
    NotLoaded = 0, Loading, Loaded, Error
};

struct TileLoadingStateInfo {
    int RefCount;
    TileLoadingState state;
};

enum TilemapLoadingState {
    NotLoaded = 0, NeedLoad, Loading, Loaded, Error
};

struct TilemapLoadingStateInfo {
    TilemapLoadingState currentState;
    TilemapLoadingState targetState;
    TaskHandle loadingTask;
};
```

### Step 2: Implement Operators

Follow the specifications in [Component Specifications](#component-specifications) section.

**Order of Implementation:**
1. `TileLoadingOperator` - simplest, handles ref counting
2. `TileUnloadOperator` - similar to loading
3. `TilemapLoadingOperator` - dispatches tile loading
4. `TilemapUnloadingOperator` - dispatches tile unloading
5. `DetermineTilemapLoadingOp` - intersection testing
6. `TilemapLoadingDispatchOperator` - state machine logic
7. `TileLoadingStateUpdateOperator` - task completion checking
8. `TilemapLoadingStateUpdateOperator` - aggregate state checking

### Step 3: Initialize the System

```cpp
template <typename THandle>
struct TilemapLoaderInitOperator {
    typedef Layout<TileLoadingStateInfo, Tile<THandle>> TileLayout;
    
    TaskHandle operator()(PlainObject<TypedContainer> world) {
        // Create containers for tilemaps
        world.value.Create<Tilemap<THandle>>();
        world.value.Create<TilemapCoordinate>();
        world.value.Create<TilemapLoadingSource>();
        world.value.Create<TilemapLoadingStateInfo>();
        
        // Create containers for tiles
        world.value.Create<Tile<THandle>>();
        world.value.Create<TileLoadingStateInfo>();
        
        // Create layout (SOA - Structure of Arrays)
        world.value.CreateLayout<TileLayout>();
        
        return TaskHandle();
    }
};
```

### Step 4: Update Loop Integration

```cpp
template <typename THandle>
struct TilemapLoaderUpdateOperator {
    DetermineTilemapLoadingOp<Tilemap<THandle>> determineLoadingOp;
    TilemapLoadingDispatchOperator<THandle> dispatchOp;
    TileLoadingStateUpdateOperator tileStateUpdateOp;
    TilemapLoadingStateUpdateOperator<THandle> tilemapStateUpdateOp;
    
    TaskHandle operator()(PlainObject<TypedContainer> world) {
        auto deps = TaskHandle();
        
        // Get containers
        auto tilemaps = world.value.Get<Tilemap<THandle>>();
        auto coords = world.value.Get<TilemapCoordinate>();
        auto sources = world.value.Get<TilemapLoadingSource>();
        auto states = world.value.Get<TilemapLoadingStateInfo>();
        
        // Step 1: Determine what needs loading
        deps = ParallelRangeFor(determineLoadingOp, deps,
            TileableVector(tilemaps),
            TileableVector(coords),
            sources,
            TileableVector(states));
        
        // Step 2: Dispatch loading/unloading operations
        deps = ParallelRangeFor(dispatchOp, deps,
            PlainObject(world),
            TileableVector(tilemaps),
            TileableVector(states));
        
        // Step 3: Update tile states
        auto tileStates = world.value.Get<TileLoadingStateInfo>();
        deps = ParallelRangeFor(tileStateUpdateOp, deps,
            TileableVector(tileStates));
        
        // Step 4: Update tilemap states
        deps = ParallelRangeFor(tilemapStateUpdateOp, deps,
            PlainObject(world),
            TileableVector(tilemaps),
            TileableVector(states));
        
        return deps;
    }
};
```

---

## Coordinate System Details

### Understanding the W Dimension

The **w** coordinate represents the **scale level** for LOD:

```
w = 0: Finest detail (scaleFactor = 1)
       Each tile represents TilePixelWidth × TilePixelWidth pixels

w = 1: Medium detail (scaleFactor = 4)
       Each tile represents 4×4 fine tiles

w = 2: Coarse detail (scaleFactor = 16)
       Each tile represents 16×16 fine tiles
```

### Scale Factor Consistency

**Critical Rule:** When testing intersection, the source coordinate is scaled by the **tilemap's** scale level, not its own.

```cpp
// CORRECT:
UInt tilemapScale = pow(ScaleCoefficient, tilemapW);
UInt sourceX = sourceOffset.x + sourceCoord.x * tilemapScale;

// WRONG:
UInt sourceScale = pow(ScaleCoefficient, sourceW);
UInt sourceX = sourceOffset.x + sourceCoord.x * sourceScale;
```

**Why?** All comparisons must happen in the same coordinate space. We choose to compare in the tilemap's scaled space.

### Overflow Handling

When dealing with large worlds, coordinate calculations can overflow:

```cpp
// Check if addition would overflow
if (minX > UINT32_MAX - sizeScaled) {
    // Handle overflow case
}

// Check if multiplication would overflow
if (size > UINT32_MAX / scaleFactor) {
    // Handle overflow case
}
```

**Strategies:**
1. **Early rejection**: Test gaps before full calculation
2. **Conservative bounds**: Assume intersection when overflow detected
3. **Upgrade to 64-bit**: Use `uint64_t` for intermediate calculations

---

## State Management

### Tile State Transitions

```
          Load()
NotLoaded ────────> Loading
   ▲                   │
   │                   │ (async complete)
   │                   ▼
   │               ┌───────┐
   │               │Loaded │
   │               └───┬───┘
   │                   │
   │ Unload()          │ (error)
   │ (RefCount=0)      │
   └───────────────────┴────> Error
                            (terminal state)
```

### Tilemap State Transitions

```
              Intersect Detected
NotLoaded ─────────────────────> NeedLoad
   ▲                                │
   │                                │ Dispatch Load
   │                                ▼
   │                            Loading
   │                          ┌─────┴─────┐
   │                          │           │
   │ No Intersection          │ All Tiles │
   │ Detected                 │ Done      │
   │                          ▼           ▼
   └────────────────────── Loaded      Error
```

### Reference Count Scenarios

**Scenario 1: Single Tilemap Loading**
```
Tile initially: RefCount=0, state=NotLoaded
Tilemap A loads tile:
  → RefCount=1, state=Loading
  → (async) state=Loaded
```

**Scenario 2: Shared Tile**
```
Tile initially: RefCount=0, state=NotLoaded
Tilemap A loads: RefCount=1, state=Loading
Tilemap B loads: RefCount=2, state=Loading (no second load!)
Tilemap A unloads: RefCount=1, state=Loaded (still loaded)
Tilemap B unloads: RefCount=0, state=NotLoaded (now unload)
```

**Scenario 3: Error Handling**
```
Tile initially: RefCount=0, state=NotLoaded
Tilemap A loads: RefCount=1, state=Loading
  → (async) Load fails → state=Error
Tilemap A unloads: RefCount=0, state=Error (stays in Error)
Tilemap B loads: RefCount=1, state=Error (don't retry!)
```

---

## Common Patterns

### Pattern 1: Streaming Based on Camera Position

```cpp
void UpdateLoadingSources(CameraPosition camera, TypedContainer& world) {
    auto sources = world.Get<TilemapLoadingSource>();
    
    // Clear old sources
    sources.Resize(0);
    
    // Add camera position at each LOD level
    for (int w = 0; w <= maxLOD; ++w) {
        TilemapLoadingSource source;
        source.offset.x = camera.globalX;
        source.offset.y = camera.globalY;
        source.offset.z = camera.layer;
        source.offset.w = w;
        source.coordinate.x = 0;  // Center of tile
        source.coordinate.y = 0;
        sources.PushBack(source);
    }
}
```

### Pattern 2: Radius-Based Loading

```cpp
void UpdateLoadingSourcesWithRadius(CameraPosition camera, 
                                   int radius, 
                                   TypedContainer& world) {
    auto sources = world.Get<TilemapLoadingSource>();
    sources.Resize(0);
    
    UInt scaleFactor = pow(ScaleCoefficient, camera.lodLevel);
    
    for (int dx = -radius; dx <= radius; ++dx) {
        for (int dy = -radius; dy <= radius; ++dy) {
            if (dx*dx + dy*dy <= radius*radius) {
                TilemapLoadingSource source;
                source.offset.x = camera.globalX;
                source.offset.y = camera.globalY;
                source.offset.z = camera.layer;
                source.offset.w = camera.lodLevel;
                source.coordinate.x = dx;
                source.coordinate.y = dy;
                sources.PushBack(source);
            }
        }
    }
}
```

### Pattern 3: Priority-Based Loading

```cpp
struct PriorityTilemapLoadingDispatchOperator 
    : IParallelRangeForOperator<PriorityTilemapLoadingDispatchOperator> {
    
    // Sort by distance to nearest loading source
    std::vector<int> CalculatePriorities(/*...*/) {
        std::vector<int> priorities;
        // Calculate distance-based priorities
        return priorities;
    }
    
    TaskHandle operator()(/*...*/) {
        auto priorities = CalculatePriorities(/*...*/);
        
        // Process high-priority tilemaps first
        for (auto idx : priorities) {
            // Dispatch loading for tilemap[idx]
        }
    }
};
```

---

## Reference Implementation

See `Tests/TilemapLoaderTest/TilemapLoaderTest.cpp` for the complete reference implementation.

**Key Files:**
- `TilemapLoaderTest.cpp` - Complete tilemap loading system
- `ParallelRangeForOperator-Development-Guide.md` - Parallel operator patterns

**Testing the Implementation:**

```cpp
int main() {
    // Initialize world
    TypedContainer world;
    TilemapLoaderInitOperator<TilemapResourceHandleStub> initOp;
    initOp(PlainObject(world)).Wait();
    
    // Add tilemaps and sources
    auto tilemaps = world.Get<Tilemap<TilemapResourceHandleStub>>();
    auto sources = world.Get<TilemapLoadingSource>();
    // ... populate data ...
    
    // Update loop
    TilemapLoaderUpdateOperator<TilemapResourceHandleStub> updateOp;
    for (int frame = 0; frame < 100; ++frame) {
        updateOp(PlainObject(world)).Wait();
        // ... render frame ...
    }
    
    // Cleanup
    TilemapLoaderDestroyOperator<TilemapResourceHandleStub> destroyOp;
    destroyOp(PlainObject(world)).Wait();
    
    return 0;
}
```

---

## Advanced Topics

### Handling Very Large Worlds

For worlds exceeding UInt32 range:

1. **Chunked Coordinate System**: Divide world into sectors
2. **Relative Coordinates**: Store positions relative to player
3. **Double Precision**: Use `double` for source positions, convert to UInt for tilemap tests

### Optimizing Intersection Tests

**Spatial Partitioning:**
```cpp
// Use octree or grid to avoid testing all tilemaps
struct SpatialIndex {
    std::unordered_map<uint64_t, std::vector<int>> grid;
    
    void Insert(int tilemapIdx, UInt4 bounds);
    std::vector<int> Query(UInt4 point);
};
```

**Bounding Volume Hierarchy:**
```cpp
// Group tilemaps into hierarchical bounding boxes
struct BVH {
    struct Node {
        UInt4 bounds;
        std::vector<int> tilemapIndices;
        Node* children[8];
    };
    
    void Build(Span<Tilemap> tilemaps);
    void Query(TilemapLoadingSource source, 
               std::vector<int>& results);
};
```

### Async Resource Loading

**Integration with Asset System:**
```cpp
struct AsyncTilemapResourceHandle 
    : TilemapResourceHandle<AsyncTilemapResourceHandle, Texture2D> {
    
    std::future<Texture2D*> loadFuture;
    
    void LoadImpl() {
        loadFuture = AssetManager::LoadAsync("tilemap_texture.png");
    }
    
    bool IsLoaded() {
        return loadFuture.wait_for(0s) == std::future_status::ready;
    }
    
    void UnloadImpl() {
        if (pResource) {
            AssetManager::Unload(pResource);
            pResource = nullptr;
        }
    }
};
```

---

## Troubleshooting

### Issue: Tiles Not Loading

**Symptoms:** Tilemaps stay in `NotLoaded` state  
**Causes:**
- Loading sources not intersecting tilemaps (check coordinates)
- `TilemapLoaderUpdateOperator` not being called
- Intersection test logic incorrect (especially scale factors)

**Debug Steps:**
1. Log all loading source positions
2. Log tilemap bounds in global space
3. Add debug visualization of intersection tests
4. Verify `DetermineTilemapLoadingOp` is setting `targetState = NeedLoad`

### Issue: Memory Leaks

**Symptoms:** Memory usage grows unbounded  
**Causes:**
- Tiles not being unloaded (ref count never reaches 0)
- Loading sources never leaving areas (tilemaps stay loaded)
- Error state tiles not releasing resources

**Debug Steps:**
1. Track ref count changes with logging
2. Verify `TileUnloadOperator` is being called
3. Check that `resourceHandle.Unload()` actually frees memory
4. Add destructor logs to resource types

### Issue: Flickering / Reloading

**Symptoms:** Tilemaps unload and reload rapidly  
**Causes:**
- Loading sources oscillating at tilemap boundaries
- Intersection test has off-by-one errors
- State updates happening in wrong order

**Solutions:**
1. Add hysteresis to intersection tests (larger load radius than unload)
2. Use inclusive/exclusive bounds consistently
3. Ensure `DetermineTilemapLoadingOp` runs before `TilemapLoadingDispatchOperator`

---

## Performance Considerations

### Benchmarking Targets

**Intersection Testing:**
- Target: <0.1ms per 10,000 tilemap-source pairs
- Optimize: Use spatial partitioning for >1000 tilemaps

**Loading Dispatch:**
- Target: <0.5ms per 100 state transitions
- Optimize: Batch dispatch operations

**State Updates:**
- Target: <0.05ms per 1,000 tiles
- Optimize: Skip tiles not in Loading state

### Memory Footprint

**Per Tilemap:**
- ~48 bytes (struct + state info)
- Plus tile relations: 4-8 bytes per tile

**Per Tile:**
- ~32-64 bytes (resource handle + state info)
- Plus actual resource size

**Optimization:**
- Use packed structures where possible
- Share tile data across tilemaps (SOA layout)
- Stream tiles from disk instead of keeping all in memory

---

## Conclusion

This guide provides a complete foundation for implementing a production-ready tilemap loading system. Key takeaways:

1. **Coordinate System**: Understand 4D quantized space and scale factors
2. **Reference Counting**: Essential for shared tile resources
3. **State Management**: Careful handling of async loading states
4. **Intersection Testing**: Optimize with spatial data structures
5. **Parallel Processing**: Use `ParallelRangeForOperator` for batch operations

For additional support, refer to:
- `ParallelRangeForOperator-Development-Guide.md`
- Source code in `Tests/TilemapLoaderTest/`
- Backend documentation for async task handling

**Happy coding!** 🎮🗺️
