# TypedContainer Development Guide

**Version:** 1.1  
**Date:** February 9, 2026  
**Target Audience:** Developers implementing type-safe container management systems

---

## Table of Contents

1. [Overview](#overview)
2. [System Architecture](#system-architecture)
3. [Design Decisions](#design-decisions)
4. [Core Concepts](#core-concepts)
5. [Component Specifications](#component-specifications)
6. [Layout Management](#layout-management)
7. [Reference Implementation](#reference-implementation)

---

## Overview

### What is TypedContainer?

The `TypedContainer` is a type-safe, layout-based container management system designed for heterogeneous data storage. It acts as a central repository for component data, offering:
- **Type-safe access** via `TypedContainerAccessor`.
- **Dynamic Layout Transformation**: Ability to switch between separate arrays (Structure-of-Arrays) and interleaved arrays (Array-of-Structures) at runtime.
- **Raw Memory Control**: Data is stored as raw bytes (`Vector<uint8_t>`), enabling custom memory layout strategies.
- **DOP Support**: Designed for Data-Oriented Programming styles.

### Key Features

✅ **Accessor Pattern**: Interaction with data is mediated through `TypedContainerAccessor<T>`, which handles stride calculation and batch operations.  
✅ **Layout Flexibility**: Supports converting multiple independent component streams into a single interleaved storage for better cache locality when needed.  
✅ **Interleaved Storage**: Configurable interleaving width (1, 2, ... -1) to optimize for specific access patterns.  
✅ **Relation Management**: Automatic tracking of relationships (`Relation<A,B>`) between data types when layouts are dissolved.  
✅ **Deferred Modification**: Removals and compactions are handled during the accessor's lifecycle to ensure data consistency.

---

## System Architecture

### Component Hierarchy

```
┌─────────────────────────────────────────────────────────────┐
│                     TypedContainer                          │
│  ┌──────────────────────────────────────────────────────┐  │
│  │   Type Registry (DenseHashMap<TypeId, Storage>)      │  │
│  └──────────────────────────────────────────────────────┘  │
│         │ Map TypeId -> Storage (Vector<uint8_t>)          │
└─────────┼───────────────────────────────────────────────────┘
          │
          ▼
   Raw Memory Storage (Vector<uint8_t>)
          ▲
          │ Pointers & Offsets
          │
┌──────────────────────────────────────┐
│     TypedContainerAccessor<T>        │
│  - Create/Add/Remove operations      │
│  - Returns Span<T> with stride       │
│  - Manages "transactional" updates   │
└──────────────────────────────────────┘
```

### Data Flow

1.  **Creation**: `TypedContainer::Create<T>()` initiates storage for a type.
2.  **Access**: `TypedContainer::Get<T>()` returns a `TypedContainerAccessor<T>`.
3.  **Read/Write**: The Accessor provides a `Span<T>` which may point to contiguous elements or strided elements within a larger interleaved block.
4.  **Layout**: `CreateLayout` merges separate storages into one. `DestroyLayout` splits them back, generating `Relation` data to link indices.

---

## Design Decisions

### Storage Strategy: Raw Bytes & Strides

**Decision:** Storage is type-erased (`Vector<uint8_t>`) and access is strided.

**Rationale:**
1.  **Layout flexibility**: By storing bytes, we can freely rearrange data (interleave A and B) without the container needing hardcoded knowlege of the types' composition.
2.  **Span Abstraction**: The `Span<T>` class supports a `stride` parameter. This effectively hides the underlying memory layout (contiguous vs interleaved) from the user code iterating over the data.
3.  **Zero-Overhead Reorganization**: Transforming layouts is a memory operation (copy/move) that updates the strides and offsets used by new Accessors, without changing the Accessor API.

### Accessor Lifecycle

**Decision:** Modifications (specifically Removals) are processed during `TypedContainerAccessor` destruction or via specific flush points.

**Rationale:**
1.  **Batch Processing**: Removing items one by one from a `Vector` is O(N^2). Marking them for removal and compacting once (O(N)) is more efficient.
2.  **Safety**: Ensures that gaps created by removal are filled and relations are updated consistently before the next access session begins.

---

## Core Concepts

### 1. TypedContainerAccessor

The primary handle for working with data. It is transient: you get it, perform work, and let it go out of scope.
- **Storage Pointer**: Points to the raw byte buffer in the main container.
- **Offset**: derived from layout (e.g., if interleaving `[Pos, Vel]`, Vel has offset `sizeof(Pos)`).
- **Destructor**: Crucial for applying "playback remove operations" — actually freeing space and compacting arrays.

### 2. Relation

```cpp
template <typename T, typename U>
struct Relation {
    int index;
};
```
Defines a link between two types. When types are interleaved, their indices align implicitly (Index `i` of A corresponds to Index `i` of B). When the layout is destroyed (split), `Relation<A,B>` is created to explicitly store "Item X of B belongs to Item Y of A".

### 3. Layout

Defines a grouping of types.
- **Interleave Width**: Specifies how data is chunked.
    - `1`: `A B C A B C` (SOA-like access within a struct)
    - `2`: `A A B B C C A A B B C C`
    - `-1`: `A...A B...B C...C` (Contiguous blocks in one huge allocation)

---

## Component Specifications

### TypedContainerAccessor<TElement>

```cpp
template <typename TElement>
class TypedContainerAccessor {
public:
    // Create 'n' new elements, returning a view to them.
    Span<TElement> Create(int n);

    // Add elements to the end.
    void Add(Span<TElement> elements);
    void Add(const TElement& element);

    // Mark index for removal. Actual removal happens on destruction.
    void Remove(int index);

    // Destructor: Plays back removals, fills gaps, updates Relations.
    ~TypedContainerAccessor();
};
```

### TypedContainer

```cpp
class TypedContainer {
private:
    struct Storage {
        Vector<uint8_t> storage;
        int elementCount;
    };
    DenseHashMap<TypeId, Storage> storage;

public:
    // Initialize storage for TElement. Returns Accessor.
    template<typename TElement>
    TypedContainerAccessor<TElement> Create();

    // Get Accessor for existing TElement.
    template<typename TElement>
    TypedContainerAccessor<TElement> Get();

    // Merge independent storages into one interleaved storage.
    // Fills missing data with default constructors.
    // Establishes implicit index alignment.
    template <typename TLayout>
    void CreateLayout();

    // Split interleaved storage back into independent storages.
    // Generates Relation<FirstType, OtherType> to preserve associations.
    template <typename TLayout>
    void DestroyLayout();
};
```

---

## Layout Management

### CreateLayout Logic
When `CreateLayout<TLayout>` is called:
1.  Identify all types in `TLayout`.
2.  Ensure storage exists for all types (allocating if necessary).
3.  If a `Relation` exists (e.g. from a previous split), use it to align data.
4.  Allocate a new destination buffer.
5.  Interleave data according to `TLayout::interleaveWidth` into the new buffer.
6.  Update internal `storage` map to point all involved types to this new shared buffer (with different offsets/strides).

### DestroyLayout Logic
When `DestroyLayout<TLayout>` is called:
1.  Identify types.
2.  Allocate separate buffers for each type.
3.  De-interleave data from the shared buffer into separate buffers.
4.  Create `Relation<KeyType, DependentType>` components in the container.
    - The `KeyType` (first in layout) acts as the anchor.
    - `Relation` maps indices to preserve the fact that these elements were associated.

---

## Reference Implementation

See `TypedContainer.h` for the live specification.

```cpp
// Example Usage
TypedContainer container;

// 1. Create independent containers
{
    auto posAcc = container.Create<Position>();
    auto velAcc = container.Create<Velocity>();
    
    posAcc.Add(Position{0,0,0});
    velAcc.Add(Velocity{1,1,1});
}

// 2. Access them independently
{
    auto posAcc = container.Get<Position>();
    Span<Position> positions = posAcc.Create(0); // get span? (Need API to get full span)
    // Actually Accessor methods usually return Spans or allow iteration
}

// 3. Create a Layout to optimize for physics system
struct PhysicsLayout : Layout<Position, Velocity> {
    static constexpr int interleaveWidth = 1; 
};
container.CreateLayout<PhysicsLayout>(); 
// Now Position and Velocity are interleaved in memory [P, V, P, V...]

// 4. Access via Accessor is unchanged
{
    auto posAcc = container.Get<Position>();
    // Internal pointer arithmetic handles the stride
}

// 5. Destroy layout
container.DestroyLayout<PhysicsLayout>();
// Data is split. Relation<Position, Velocity> is created.
```
