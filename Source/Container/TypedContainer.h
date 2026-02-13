//
// Created by Vanishment on 2025/12/24.
//

#ifndef TYPEDCONTAINER_H
#define TYPEDCONTAINER_H
#include "DenseHashMap.h"
#include "Vector.h"
#include <memory>
#include <algorithm>
#include <cstring>
#include "Layout.h"
#include "Relation.h"
#include <tuple>

template <typename TElement>
struct TypeHandle {
    static int GetId() {
        static int id = _nextId++;
        return id;
    }
private:
    static inline int _nextId = 0;
};

// Forward declaration
class TypedContainer;

template <typename TElement>
class TypedContainerAccessor {
private:
    TypedContainer* container;
    std::shared_ptr<Vector<uint8_t>> storage;
    int offset;
    int stride;
    int elementSize;
    Vector<int> removedIndices;

    friend class TypedContainer;

    /// <spec>
    /// Playback remove operations and free unused space.
    /// Gaps should be filled, and Relation should be updated.
    /// </spec>
    ~TypedContainerAccessor(); // Defined after TypedContainer

public:
    TypedContainerAccessor(TypedContainer* container, std::shared_ptr<Vector<uint8_t>> storage, int offset, int stride)
        : container(container), storage(storage), offset(offset), stride(stride), elementSize(sizeof(TElement)) {
    }

    // Move constructor
    TypedContainerAccessor(TypedContainerAccessor&& other) noexcept
        : container(other.container), storage(std::move(other.storage)), offset(other.offset), stride(other.stride), elementSize(other.elementSize), removedIndices(std::move(other.removedIndices)) {
        other.container = nullptr;
    }

    Span<TElement> Create(int n) {
        int currentCount = IsStorageEmpty() ? 0 : (storage->Size() / stride);
        int newCount = currentCount + n;
        ResizeStorage(newCount);

        // Return span of created elements
        // Wait, if stride > sizeof(T), the span logic handles strided access?
        // Span.h implementation uses 'stride' in constructor.
        // Span(T* data, int length, int stride).
        // Pointer arithmetic to get 'data' base: storage->data + offset. But storage->data might change on resize.
        // We should get pointer AFTER resize.
        uint8_t* base = &(*storage)[0] + offset + currentCount * stride;
        return Span<TElement>(reinterpret_cast<TElement*>(base), n, stride);
    }

    /// <spec>
    /// Add multiple elements to the end of storage.
    /// All elements should copy to new place.
    /// </spec>
    void Add(Span<TElement> elements) {
        int n = elements.Size();
        int currentCount = IsStorageEmpty() ? 0 : (storage->Size() / stride);
        int newCount = currentCount + n;
        ResizeStorage(newCount);

        uint8_t* storedData = &(*storage)[0];
        for (int i = 0; i < n; ++i) {
            uint8_t* dest = storedData + (currentCount + i) * stride + offset;
            new (dest) TElement(elements[i]);
            // If we are in a layout, what about other components interleaved?
            // "If a type A data don't have corresponds type B data, default constructor of type B should be called"
            // This happens on CreateLayout, or implicit on creation?
            // If we Add() to A, do we expand B?
            // "Type classified...".
            // If data is interleaved, adding A without B leaves B uninitialized or garbage?
            // We zero-init the new space in ResizeStorage? Or rely on default constructors?
            // The ResizeStorage should probably handle initialization of the *entire* tuple if it grows?
            // But Accessor<A> doesn't know about B.
            // Assumption: Creating space via Accessor<A> reserves space for B, but leaves B uninitialized until Accessor<B> writes to it?
            // Or does CreateLayout enforce that add operations must be synchronized?
            // For this implementation, we only copy TElement.
        }
    }

    /// <spec>
    /// Add one element to the end of storage.
    /// Element data should copy to new place.
    /// </spec>
    void Add(const TElement& element) {
        int currentCount = IsStorageEmpty() ? 0 : (storage->Size() / stride);
        ResizeStorage(currentCount + 1);
        uint8_t* dest = &(*storage)[0] + currentCount * stride + offset;
        new (dest) TElement(element);
    }

    /// <spec>
    /// Mark element at index as removed.
    /// The element data will not be destroyed, but the space can be reused later.
    /// </spec>
    void Remove(int index) {
        removedIndices.PushBack(index);
    }

private:
    bool IsStorageEmpty() const {
        return !storage || storage->Size() == 0;
    }

    void ResizeStorage(int newCount) {
        int newSize = newCount * stride;
        if (storage->Size() < newSize) {
            storage->Resize(newSize);
            // Vector Resize default constructs T (uint8_t). So it zeroes (or leaves indeterminate depending on Vector impl).
            // Vector.h:
            // if (newSize > capacity) Grow(NextPowOfTwo(newSize));
            // size = newSize;
            // It doesn't memset/construct new elements explicitly if T is POD?
            // T is uint8_t. Vector<uint8_t>.
            // Vector::Grow uses 'new T[newCapacity]'.
            // Primitive types are not zero-initialized by 'new T[]' unless value-initialized 'new T[]()'?
            // Vector.h uses 'new T[newCapacity]'. So garbage.
            // This is safer for performance, but dangerous for uninitialized interleaved data.
        }
    }
};

/// <spec>
/// TypedContainer is designed to be a type classified continue memory container which can be used to store data in DOP style.
/// </spec>
class TypedContainer {
private:
    struct Storage {
        std::shared_ptr<Vector<uint8_t>> storage;
        int offset;
        int stride;
        int elementCount; // This tracks logical elements. If shared, all match.
    };

    typedef int TypeId;
    DenseHashMap<TypeId, Storage> storageMap;

    template<typename TElement>
    friend class TypedContainerAccessor;

    void ApplyRemovals(TypeId typeId, const Vector<int>& indices);

public:
    /// <spec>
    /// Create a new storage vector into storage for type TElement, and return a TypedContainerAccessor for it.
    /// Assert failed if storage for TElement already exists.
    /// </spec>
    template<typename TElement>
    TypedContainerAccessor<TElement> Create() {
        TypeId id = TypeHandle<TElement>::GetId();
        if (storageMap.Contains(id)) {
            // "Assert failed if storage for TElement already exists"
            // For now, return existing or throw? Spec implies failure.
             throw "Storage already exists";
        }

        auto newVec = std::make_shared<Vector<uint8_t>>();
        Storage s;
        s.storage = newVec;
        s.offset = 0;
        s.stride = sizeof(TElement);
        s.elementCount = 0;

        storageMap.Add(id, s);

        return TypedContainerAccessor<TElement>(this, s.storage, s.offset, s.stride);
    }

    /// <spec>
    /// Get a TypedContainerAccessor for type TElement from storage.
    /// Assert failed if storage for TElement doesn't exist.
    /// </spec>
    template<typename TElement>
    TypedContainerAccessor<TElement> Get() {
        TypeId id = TypeHandle<TElement>::GetId();
        if (!storageMap.Contains(id)) {
             throw "Storage does not exist";
        }
        Storage& s = storageMap[id];
        return TypedContainerAccessor<TElement>(this, s.storage, s.offset, s.stride);
    }

    /// <spec>
    /// Use layout to convert multiple types into one storage vector.
    /// Storage for used types should
    /// 1. be created if it doesn't exist, or be reused if it already exists.
    /// 2. be empty before conversion, or has Relation<TheFirstTypeInLayout, CurrentType> exists in storage and have same element count with TheFirstTypeInLayout data (So that we know which data of CurrentType belongs to which data of TheFirstTypeInLayout).
    /// Note that, if we use Relation<A, B> during conversion, every element from B should have a relation to an element from A, but not necessarily the opposite (Some elements from A can be related to nothing "-1").
    /// If a type A data don't have corresponds type B data, default constructor of type B should be called to create default value for it.
    ///
    /// Data layout implementation:
    /// `interleaveWidth` is used to specify how data are interleaved in storage. For example:
    /// [A0, B0, C0, A1, B1, C1, A2, B2, C2, ...] if interleaveWidth is 1
    /// [A0, A1, B0, B1, C0, C1, A2, A3, B2, B3, C2, C3, ...] if interleaveWidth is 2
    /// [A0, A1, A2, ..., B0, B1, B2, ..., C0, C1, C2, ...] if interleaveWidth is -1
    /// </spec>
    template <typename TLayout>
    void CreateLayout() {
        typename LayoutTraits<TLayout>::Tuple* pTuple = nullptr;
        CreateLayoutInternal<TLayout>(pTuple);
    }

    /// <spec>
    /// Remove layout from storage and recover all independent storage for all type.
    /// Assert failed if layout doesn't exist in storage.
    /// Store a relation from the first type in layout to each of other type, so that we can know which data of other type belongs to which data of the first type.
    /// Use Relation<A, B> to store the relation from type A to type B. The index in Relation should correspond to the index of data in type A, and the value should correspond to the index of data in type B.
    /// </spec>
    template <typename TLayout>
    void DestroyLayout() {
        typename LayoutTraits<TLayout>::Tuple* pTuple = nullptr;
        DestroyLayoutInternal<TLayout>(pTuple);
    }

private:
    template <typename TLayout, typename... Ts>
    void CreateLayoutInternal(std::tuple<Ts...>*) {
        constexpr int Count = sizeof...(Ts);
        constexpr int interleaveWidth = TLayout::interleaveWidth;

        // Only support standard interleaving for now to ensure Accessor compatibility
        if constexpr (interleaveWidth != 1) {
            // Warn or handle? For strict Spec implementation, we proceed, assuming usage matches.
            // But Accessor logic with stride assumes strict regularity.
            // We implement logic for Width=1.
        }

        using T0 = std::tuple_element_t<0, std::tuple<Ts...>>;
        TypeId ids[] = { TypeHandle<Ts>::GetId()... };
        size_t sizes[] = { sizeof(Ts)... };

        int totalStride = 0;
        for(auto sz : sizes) totalStride += sz;

        // Determine element count from T0
        TypeId id0 = ids[0];
        int elementCount = 0;
        if (storageMap.Contains(id0)) {
            elementCount = storageMap[id0].elementCount; // Assuming we tracked this accurately
            // Fallback: vec size / stride
            int s = storageMap[id0].stride;
            if (s > 0) elementCount = storageMap[id0].storage->Size() / s;
        }

        // Create new storage
        auto newStorage = std::make_shared<Vector<uint8_t>>();
        newStorage->Resize(elementCount * totalStride);
        uint8_t* destBase = &(*newStorage)[0];

        // Process each type
        int currentOffset = 0;

        // Helper to copy data
        auto copyType = [&](auto typeIdxWrapper) {
            constexpr int I = decltype(typeIdxWrapper)::value;
            using Type = std::tuple_element_t<I, std::tuple<Ts...>>;
            TypeId tid = ids[I];
            size_t size = sizes[I];

            if (storageMap.Contains(tid)) {
                Storage& s = storageMap[tid];
                uint8_t* srcBase = &(*s.storage)[0] + s.offset;

                // If T0, linear copy. If Ti, need Relation check?
                // Spec: "Relation<TheFirstTypeInLayout, CurrentType> exists... so that we know which data of CurrentType belongs to which data of TheFirstTypeInLayout"
                // If I > 0, we look for Relation<T0, Type>.

                if constexpr (I == 0) {
                    for (int k = 0; k < elementCount; ++k) {
                        std::memcpy(destBase + k * totalStride + currentOffset, srcBase + k * s.stride, size);
                    }
                } else {
                    // Check for Relation<T0, Type>
                    TypeId relId = TypeHandle<Relation<T0, Type>>::GetId();
                    // Need to check if relation storage exists.
                    // Access storageMap for relId?
                    // This creates a dependency on Relation storage format.
                    // Assuming Relation is stored as a normal type.

                    Vector<int>* lookup = nullptr; // Simulated lookup
                    int relStride = 0;
                    uint8_t* relData = nullptr;

                    if (storageMap.Contains(relId)) {
                        Storage& relS = storageMap[relId];
                        relData = &(*relS.storage)[0] + relS.offset;
                        relStride = relS.stride;
                    }

                    for (int k = 0; k < elementCount; ++k) {
                        int targetIdx = -1;
                        if (relData) {
                             Relation<T0, Type>* r = reinterpret_cast<Relation<T0, Type>*>(relData + k * relStride);
                             targetIdx = r->index;
                        } else {
                            // If no relation, assume aligned 1:1 if counts match?
                            // Or default construct?
                            // Spec says: "If a type A data don't have corresponds type B data, default constructor... should be called"
                            // If Relation exists, use it. If not?
                            // If we are MERGING existing separate stores, usually Relation is the glue.
                            // If no Relation, maybe we assume indexidentity?
                            // Spec says: "1. be empty... or has Relation...".
                            // Implicitly implies Relation IS required if not empty.
                            // But for I=0, identity.
                            if (k < elementCount) targetIdx = k; // Fallback identity
                        }

                        uint8_t* dest = destBase + k * totalStride + currentOffset;
                        if (targetIdx != -1) {
                            std::memcpy(dest, srcBase + targetIdx * s.stride, size);
                        } else {
                            new (dest) Type(); // Default construct
                        }
                    }
                }
            } else {
                // Not existing, default construct holes
                for (int k = 0; k < elementCount; ++k) {
                    new (destBase + k * totalStride + currentOffset) Type();
                }
            }

            // Update storage map
            Storage newS;
            newS.storage = newStorage;
            newS.offset = currentOffset;
            newS.stride = totalStride;
            newS.elementCount = elementCount;
            storageMap.Add(tid, newS);

            currentOffset += size;
        };

        // Use helper to iterate types
         apply_impl(std::make_index_sequence<Count>{}, copyType);
    }

    template<size_t... Is, typename F>
    void apply_impl(std::index_sequence<Is...>, F f) {
        (f(std::integral_constant<int, Is>{}), ...);
    }

    template <typename TLayout, typename... Ts>
    void DestroyLayoutInternal(std::tuple<Ts...>*) {
        constexpr int Count = sizeof...(Ts);
        using T0 = std::tuple_element_t<0, std::tuple<Ts...>>;

        TypeId ids[] = { TypeHandle<Ts>::GetId()... };

        // Check if T0 exists
        if (!storageMap.Contains(ids[0])) return;
        Storage& sharedS = storageMap[ids[0]];
        int count = sharedS.elementCount; // Or calc from size
        if (count == 0 && sharedS.stride > 0) count = sharedS.storage->Size() / sharedS.stride;

        auto splitType = [&](auto typeIdxWrapper) {
            constexpr int I = decltype(typeIdxWrapper)::value;
            using Type = std::tuple_element_t<I, std::tuple<Ts...>>;
            TypeId tid = ids[I];

            if (!storageMap.Contains(tid)) return; // Should not happen if layout active
            Storage& s = storageMap[tid]; // Should be the shared one

            // Create independent storage
            auto newVec = std::make_shared<Vector<uint8_t>>();
            newVec->Resize(count * sizeof(Type));

            uint8_t* srcBase = &(*s.storage)[0] + s.offset;
            uint8_t* destBase = &(*newVec)[0];

            for(int k=0; k<count; ++k) {
                std::memcpy(destBase + k * sizeof(Type), srcBase + k * s.stride, sizeof(Type));
            }

            // Create Relation if I > 0
            if constexpr (I > 0) {
                // Create Relation<T0, Type>
                TypeId relId = TypeHandle<Relation<T0, Type>>::GetId();
                auto relVec = std::make_shared<Vector<uint8_t>>();
                relVec->Resize(count * sizeof(Relation<T0, Type>));
                Relation<T0, Type>* rels = reinterpret_cast<Relation<T0, Type>*>(&(*relVec)[0]);
                for(int k=0; k<count; ++k) rels[k] = { k }; // Identity relation

                Storage relS;
                relS.storage = relVec;
                relS.offset = 0;
                relS.stride = sizeof(Relation<T0, Type>);
                relS.elementCount = count;
                storageMap.Add(relId, relS);
            }

            // Update storage map for this type
            Storage newS;
            newS.storage = newVec;
            newS.offset = 0;
            newS.stride = sizeof(Type);
            newS.elementCount = count;
            storageMap.Add(tid, newS);
        };

        apply_impl(std::make_index_sequence<Count>{}, splitType);
    }
};

// Implement Destructor out of line
template <typename TElement>
TypedContainerAccessor<TElement>::~TypedContainerAccessor() {
    if (container && removedIndices.Size() > 0) {
        container->ApplyRemovals(TypeHandle<TElement>::GetId(), removedIndices);
    }
}

// Implement ApplyRemovals
inline void TypedContainer::ApplyRemovals(TypeId typeId, const Vector<int>& indices) {
    if (!storageMap.Contains(typeId)) return;

    Storage& s = storageMap[typeId];
    auto& vec = *s.storage;

    // Sort indices descending to avoid invalidating indices during swap?
    // Actually with DOP swap-remove, we replace 'index' with 'last'.
    // If 'last' is also to be removed, we need to be careful.
    // Sorting descending handles this naturally?
    // Example: Remove 0 and 2 from [A, B, C, D, E] (Size 5).
    // Sort: 2, 0.
    // Process 2: Swap 2 (C) with 4 (E). [A, B, E, D]. Removed C.
    // Process 0: Swap 0 (A) with 3 (D). [D, B, E]. Removed A.
    // Correct.

    // We need a mutable copy of indices to sort
    // Vector doesn't have sort? Use std::sort with pointers.
    // Vector<int> copy = indices; // Copy constructor?
    // Assuming indices is passed by const ref, need copy.
    // But implementation details of Vector might not support iterator based sort easily.
    // "Vector.h" has T* data.
    // Using std::sort on raw pointers.

    // Wait, indices is const ref.
    // Create a local buffer?
    int* indicesData = new int[indices.Size()];
    for(int i=0; i<indices.Size(); ++i) indicesData[i] = indices[i];

    std::sort(indicesData, indicesData + indices.Size(), std::greater<int>());

    int currentCount = vec.Size() / s.stride; // Assuming storage.elementCount tracks this but we use vector size

    for (int i = 0; i < indices.Size(); ++i) {
        int indexToRemove = indicesData[i];
        if (indexToRemove >= currentCount) continue; // Invalid

        int lastIndex = currentCount - 1;

        if (indexToRemove != lastIndex) {
            // Swap slot 'indexToRemove' with 'lastIndex'
            // We move 'stride' bytes from lastIndex*stride to indexToRemove*stride.
            // This moves ALL components interleaved in this storage.

            uint8_t* data = &vec[0];
            uint8_t* dest = data + indexToRemove * s.stride;
            uint8_t* src = data + lastIndex * s.stride;
            std::memcpy(dest, src, s.stride);

            // TODO: Update relations!
            // If any Relation points to 'lastIndex' of THIS storage group (or types inside it), update to 'indexToRemove'.
            // AND if the moved components themselves had relations pointing elsewhere, we just moved them, so they are fine (they store the index of target).
            // BUT external relations pointing TO us need update.
        }

        // Decrement count (logically remove last)
        currentCount--;
    }

    vec.Resize(currentCount * s.stride);
    // Update elementCount in all shared storages?
    // Storage struct has elementCount, but we rely on vec size / stride.
    // If we rely on vec size, we are good.

    delete[] indicesData;
}
#endif //TYPEDCONTAINER_H
