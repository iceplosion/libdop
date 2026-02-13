# StrideSpan Analysis: Should We Introduce This Feature?

**Date:** February 8, 2026  
**Status:** Analysis & Recommendation  
**Context:** TypedContainer development - evaluating `StrideSpan<T>` vs extending `Span<T>`

---

## Executive Summary

**Recommendation: Do NOT introduce `StrideSpan` as a separate type at this time.**

**Rationale:**
1. No current usage of stride-based access patterns in codebase
2. Would fragment the API surface (two span types)
3. Adds complexity to `ContainerTypeConverter` system
4. Can be added later if needed without breaking existing code
5. Alternative approaches are more aligned with current architecture

---

## Current Usage Analysis

### Span<T> Usage Patterns

**Total occurrences analyzed:** 100+ usages across codebase

**Primary usage contexts:**
1. **Type conversion** (TypeConverter.h): 15+ specializations converting containers to Span
2. **Operator parameters** (TilemapLoaderTest.cpp): ~20 usages as function parameters
3. **Contiguous data views**: Vector::Subspan(), zero-copy slicing
4. **Parallel operator interfaces**: IParallelRangeForOperator takes Span parameters

**Key characteristics of all current Span usages:**
- ✅ **Contiguous memory access** (data[i], data[i+1], ...)
- ✅ **Sequential iteration** (for i in 0..size)
- ✅ **Block-based parallelism** (Subspan with offset/length)
- ❌ **NO stride-based access** (data[i*stride])
- ❌ **NO interleaved data patterns**
- ❌ **NO structure-of-arrays-of-structs (SoAoS) patterns**

### Current Container Ecosystem

```
Vector<T> ─────┬──> Span<T> ──────> Operators (contiguous access)
               │
TileableVector<T> ─> Span<T> ──────> ParallelOperators (tiled)
               │
Span<T> ───────┘
```

**All containers convert to `Span<T>` for uniform interface:**
- Simple, single abstraction
- Well-understood by all operators
- Type conversion system is built around it
- Documentation assumes contiguous access

---

## Proposed StrideSpan Design

```cpp
template <typename TElement>
struct StrideSpan {
    uint8_t* data;    // Byte pointer for generic stride
    int offset;       // Starting offset (redundant with data?)
    int stride;       // Bytes between elements
};
```

**Intended use case:**
- Access interleaved data in TypedContainer
- Support structure-of-arrays-of-structs layouts
- Extract single field from interleaved records

**Example:**
```cpp
// Interleaved: [x0,y0,z0, x1,y1,z1, x2,y2,z2, ...]
StrideSpan<float> xCoords = {
    .data = basePtr,
    .offset = 0,
    .stride = sizeof(float) * 3  // Skip y and z
};
```

---

## Problems with StrideSpan

### 1. API Fragmentation

**Current (unified):**
```cpp
TaskHandle operator()(Span<Position> positions, int threadId, int taskId);
TaskHandle operator()(Span<Velocity> velocities, int threadId, int taskId);
```

**With StrideSpan (fragmented):**
```cpp
// Which one to use?
TaskHandle operator()(Span<Position> positions, ...);       // Contiguous
TaskHandle operator()(StrideSpan<Position> positions, ...); // Strided

// Need different operator implementations!
struct ProcessPositions_Contiguous { ... };
struct ProcessPositions_Strided { ... };
```

### 2. Type Conversion Complexity

**Current TypeConverter (10 specializations for Span):**
```cpp
ContainerTypeConverter<Vector<T>> → Span<T>
ContainerTypeConverter<TileableVector<T>> → Span<T>
ContainerTypeConverter<Span<T>&> → Span<T>
// ... etc
```

**With StrideSpan (20+ specializations needed):**
```cpp
// Duplicate for StrideSpan
ContainerTypeConverter<Vector<T>> → Span<T> OR StrideSpan<T>?
ContainerTypeConverter<InterleavedVector<T>> → StrideSpan<T>
// How to decide which conversion?
```

### 3. Operator Interface Complexity

**Current (simple):**
```cpp
template <typename TOperator, typename... TContainer>
TaskHandle ParallelRangeFor(TOperator op, TaskHandle deps, TContainer&&... containers);

// Operator receives Span<T>
TaskHandle operator()(Span<T> data, int threadId, int taskId);
```

**With StrideSpan (complex):**
```cpp
// Need template specialization for stride support
template<typename T>
T& Access(Span<T>& span, int i) { return span[i]; }

template<typename T>
T& Access(StrideSpan<T>& span, int i) {
    return *reinterpret_cast<T*>(span.data + i * span.stride);
}

// Operator must handle both
TaskHandle operator()(auto data, int threadId, int taskId) {
    for (int i = 0; i < Length(data); ++i) {
        Process(Access(data, i));  // Different code paths
    }
}
```

### 4. Performance Concerns

**Strided access is inherently slow:**
- Poor cache locality (skipping data)
- Cannot vectorize effectively
- Unpredictable memory access patterns

**Better alternative:** Transform to contiguous SoA layout:
```cpp
// Bad: Interleaved with stride access
struct Particle { float x, y, z; };
Vector<Particle> particles;  // [x0,y0,z0, x1,y1,z1, ...]
StrideSpan<float> xCoords(particles, offsetof(Particle, x), sizeof(Particle));

// Good: Contiguous SoA (cache-friendly)
Vector<float> xCoords;  // [x0, x1, x2, ...]
Vector<float> yCoords;  // [y0, y1, y2, ...]
Vector<float> zCoords;  // [z0, z1, z2, ...]
Span<float> xSpan = xCoords.Subspan(0, xCoords.Size());
```

---

## TypedContainer Use Case Analysis

### StrideSpan Motivation (Hypothesized)

From TypedContainer design:
```cpp
class TypedContainerAccessor {
private:
    Vector<uint8_t>* storage;  // Raw byte storage
    int offset;                // Type offset in interleaved layout
public:
    Span<TElement> Create(int n);
    void Add(Span<TElement> elements);
    void Remove(int index);
};
```

**Possible intent:** Store multiple types interleaved in single `Vector<uint8_t>`:
```
[Type0_elem0, Type1_elem0, Type2_elem0, Type0_elem1, Type1_elem1, ...]
```

**Problem:** This is an **Array-of-Structures (AoS)** pattern, which contradicts:
- Your DOP (Data-Oriented Programming) philosophy
- The "type classified continue memory container" specification
- The entire purpose of SoA for cache efficiency

### Correct TypedContainer Architecture

**Structure-of-Arrays (SoA) - what you actually want:**
```cpp
class TypedContainer {
private:
    // Separate contiguous storage per type
    std::unordered_map<TypeID, VectorBase*> typeRegistry;
    // Type0: [elem0, elem1, elem2, ...]
    // Type1: [elem0, elem1, elem2, ...]
    // Type2: [elem0, elem1, elem2, ...]
};
```

**No stride needed - each type is contiguous!**

---

## Alternatives to StrideSpan

### Alternative 1: Maintain SoA Architecture (Recommended)

```cpp
class TypedContainer {
private:
    std::unordered_map<size_t, VectorBase*> typeRegistry;

public:
    template<typename T>
    Vector<T>& Create() {
        auto* vec = new TypedVector<T>();
        typeRegistry[TypeID<T>()] = vec;
        return vec->data;  // Contiguous Vector<T>
    }

    template<typename T>
    Span<T> GetSpan() {
        auto* vec = Get<T>();
        return vec->Subspan(0, vec->Size());  // Contiguous Span<T>
    }
};
```

**Benefits:**
- ✅ Natural fit with existing Span-based system
- ✅ Excellent cache locality (SoA)
- ✅ No API changes needed
- ✅ Aligns with DOP principles

### Alternative 2: View/Projection Pattern (If Stride Really Needed)

**Only introduce stride if you have a proven need:**

```cpp
// Advanced feature - add ONLY when needed
template<typename T>
class ProjectionView {
private:
    uint8_t* base;
    size_t stride;
    size_t count;

public:
    T& operator[](size_t i) {
        return *reinterpret_cast<T*>(base + i * stride);
    }
    
    // Convert to contiguous for processing
    Vector<T> Materialize() const {
        Vector<T> result;
        for (size_t i = 0; i < count; ++i) {
            result.PushBack((*this)[i]);
        }
        return result;
    }
};
```

**Usage pattern:**
```cpp
// Extract interleaved data -> materialize -> process
auto projection = container.Project<float>(offset, stride, count);
Vector<float> contiguous = projection.Materialize();
Span<float> span = contiguous.Subspan(0, contiguous.Size());
// Process with existing operators
```

### Alternative 3: Layout Transformation (Best for DOP)

```cpp
template<typename TLayout>
class TypedContainer {
public:
    // Define layout transforms
    template<typename TInterleaved>
    void ImportInterleaved(Span<TInterleaved> data) {
        // Transform AoS -> SoA
        auto& field1 = Create<Field1Type>();
        auto& field2 = Create<Field2Type>();
        
        for (auto& elem : data) {
            field1.PushBack(elem.field1);
            field2.PushBack(elem.field2);
        }
    }
};
```

---

## Decision Matrix

| Criterion | Span Only | StrideSpan | Projection | Transform |
|-----------|-----------|------------|------------|-----------|
| API Simplicity | ✅✅✅ | ❌ | ✅✅ | ✅✅ |
| Performance | ✅✅✅ | ❌❌ | ✅ | ✅✅✅ |
| Cache Locality | ✅✅✅ | ❌❌ | ✅ | ✅✅✅ |
| DOP Philosophy | ✅✅✅ | ❌ | ✅✅ | ✅✅✅ |
| Current System Fit | ✅✅✅ | ❌❌ | ✅✅ | ✅✅ |
| Learning Curve | ✅✅✅ | ❌ | ✅ | ✅✅ |
| Type Converter Complexity | ✅✅✅ | ❌❌ | ✅✅ | ✅✅ |
| Existing Code Impact | ✅✅✅ | ❌❌ | ✅✅✅ | ✅✅✅ |

**Legend:** ✅✅✅ Excellent | ✅✅ Good | ✅ Acceptable | ❌ Poor | ❌❌ Very Poor

---

## Recommendations

### Immediate Actions (Phase 1)

1. **Remove `StrideSpan` from TypedContainer.h**
   ```cpp
   // DELETE THIS:
   template <typename TElement>
   struct StrideSpan {
       uint8_t* data;
       int offset;
       int stride;
   };
   ```

2. **Implement TypedContainer with SoA architecture**
   - Store separate `Vector<T>` per type
   - Return `Span<T>` views (contiguous)
   - Align with existing container ecosystem

3. **Update documentation** to emphasize SoA patterns

### Future Considerations (Phase 2+)

**IF** you encounter a legitimate use case for stride access:

1. **Validate the need first:**
   - Is the source data truly interleaved and immutable?
   - Can you transform it to SoA instead?
   - Is the performance cost acceptable?

2. **Add as specialized feature, not core type:**
   ```cpp
   // Advanced namespace
   namespace advanced {
       template<typename T>
       class StrideView { ... };
   }
   ```

3. **Provide transformation utilities:**
   ```cpp
   // Encourage transformation over stride access
   template<typename T>
   Vector<T> DeInterleave(StrideView<T> view);
   ```

### Documentation Updates

Add to TypedContainer-Development-Guide.md:

**Section: "Why No Stride Support?"**
```markdown
## Design Decision: No Stride/Interleaved Access

TypedContainer follows pure Structure-of-Arrays (SoA) principles:
- Each type stored in contiguous memory
- All access through Span<T> (cache-friendly)
- No stride-based access (performance killer)

If you have interleaved data, transform it to SoA:
\`\`\`cpp
// Don't: Access interleaved data
struct Particle { float x, y, z; };
Vector<Particle> particles;  // AoS

// Do: Transform to SoA
TypedContainer container;
auto& xs = container.Create<float>();
auto& ys = container.Create<float>();
for (auto& p : particles) {
    xs.PushBack(p.x);
    ys.PushBack(p.y);
}
\`\`\`
```

---

## Conclusion

**Do NOT introduce `StrideSpan` because:**

1. ✅ **No demonstrated need** - zero stride usage in entire codebase
2. ✅ **Architectural mismatch** - contradicts SoA/DOP principles
3. ✅ **API pollution** - fragments simple, unified Span interface
4. ✅ **Performance regression** - stride access is inherently slow
5. ✅ **Complexity explosion** - 2x specializations in type converter
6. ✅ **Better alternatives exist** - SoA layout is superior in every way

**Keep current architecture:**
- TypedContainer stores separate `Vector<T>` per type (SoA)
- Return `Span<T>` views (contiguous, cache-friendly)
- Maintain unified container conversion system
- Align with DOP principles and existing patterns

**If stride is ever needed:** Add as opt-in advanced feature with clear transformation path to contiguous data.

---

**Next Steps:**
1. Remove `StrideSpan` from TypedContainer.h
2. Implement TypedContainer with SoA architecture (see Development Guide)
3. Add "No Stride" design rationale to documentation
4. Focus on layout transformation utilities instead
