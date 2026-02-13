# ParallelRangeForOperator Development Guide

**Version:** 1.0  
**Date:** February 7, 2026  
**Target Audience:** Developers implementing custom parallel operators for libdop

---

## Table of Contents

1. [Overview](#overview)
2. [Architecture & Concepts](#architecture--concepts)
3. [Quick Start](#quick-start)
4. [Operator Interface Specification](#operator-interface-specification)
5. [Container Type System](#container-type-system)
6. [Implementation Guidelines](#implementation-guidelines)
7. [Advanced Patterns](#advanced-patterns)
8. [Performance Optimization](#performance-optimization)
9. [Common Pitfalls](#common-pitfalls)
10. [Reference Examples](#reference-examples)

---

## Overview

### What is a ParallelRangeForOperator?

A `ParallelRangeForOperator` is a specialized operator that processes data in parallel using automatic work tiling. It implements the **CRTP (Curiously Recurring Template Pattern)** by inheriting from `IParallelRangeForOperator<YourOperator>`.

**Key Characteristics:**
- **Data-Parallel**: Processes independent chunks of data across multiple threads
- **Thread-Aware**: Receives thread ID for thread-local state management
- **Zero-Copy**: Works with span-based views for efficient memory access
- **Composable**: Can be chained with other operators through `TaskHandle` dependencies

### When to Use ParallelRangeForOperator

✅ **Use when:**
- Processing large datasets where elements can be computed independently
- Operations are embarrassingly parallel (no inter-thread dependencies)
- You need thread-local state (accumulation, temporary buffers)
- Performance benefits from multi-core execution

❌ **Avoid when:**
- Dataset is very small (overhead exceeds benefits)
- Operations have complex dependencies between elements
- Sequential processing is required by the algorithm

---

## Architecture & Concepts

### The ParallelRangeFor Pipeline

```
┌─────────────────────────────────────────────────────────────────┐
│                   ParallelRangeFor Dispatcher                   │
└───────────────────────────┬─────────────────────────────────────┘
                            │
        ┌───────────────────┼───────────────────┐
        ▼                   ▼                   ▼
   ┌─────────┐         ┌─────────┐         ┌─────────┐
   │ Thread 0│         │ Thread 1│         │ Thread N│
   │  Block  │         │  Block  │         │  Block  │
   └────┬────┘         └────┬────┘         └────┬────┘
        │                   │                   │
        │    Container Type Conversion          │
        │    (Vector → Span with offset)        │
        │                   │                   │
        ▼                   ▼                   ▼
   ┌─────────────────────────────────────────────────┐
   │    Your Operator Implementation                 │
   │    operator()(containers..., threadId, taskId)  │
   └─────────────────────────────────────────────────┘
```

### Key Concepts

#### 1. Work Tiling
Data is automatically divided into blocks based on thread count:
```cpp
int totalSize = /* size from first TileableVector */;
int threadCount = GetGlobalBackend()->GetThreadCount();
int blockSize = (totalSize + threadCount - 1) / threadCount;
```

#### 2. Container Type Conversion
Containers are automatically converted for zero-copy access:
- `Vector<T>` → `Span<T>` (with offset and block size)
- `TileableVector<T>` → `Span<T>` (determines tiling size)
- Other types → `PlainObject<T>` (copied value)

#### 3. Thread Identification
- `threadId`: Logical thread ID (0 to threadCount-1) - use for thread-local storage
- `taskId`: Block/task ID - may differ from threadId in some execution modes

---

## Quick Start

### Minimal Example

```cpp
#include "Operator/IParallelRangeForOperator.h"
#include "Dispatcher/ParallelRangeFor.h"
#include "Container/Vector.h"
#include "Container/Tileable.h"
#include "Container/Span.h"
#include "Dispatcher/TaskHandle.h"

// Step 1: Define your operator
struct MultiplyByTwo : IParallelRangeForOperator<MultiplyByTwo> {
    TaskHandle operator()(Span<int> data, int threadId, int taskId) {
        // Step 2: Process your data block
        for (int i = 0; i < data.Size(); ++i) {
            data[i] *= 2;
        }
        return TaskHandle();  // Step 3: Return task handle
    }
};

// Step 4: Use with ParallelRangeFor
void example() {
    Vector<int> numbers(10000);
    // ... initialize data ...
    
    auto task = ParallelRangeFor(
        MultiplyByTwo{},           // Your operator instance
        TaskHandle(),              // Dependencies (none here)
        TileableVector(numbers)    // First container MUST be TileableVector
    );
    
    task.Wait();  // Wait for completion
}
```

---

## Operator Interface Specification

### Required Signature

```cpp
template <typename TOperator>
struct IParallelRangeForOperator {
    template <typename ...TContainer>
    TaskHandle operator()(TContainer&&... containers, int threadId, int taskId);
};
```

### Parameter Details

#### Container Parameters (`TContainer&&... containers`)
- **Type**: Perfect-forwarded container references
- **Conversion**: Automatically converted by `ContainerTypeConverter`
- **First Container**: MUST be `TileableVector<T>` to determine work size
- **Order**: Must match the order passed to `ParallelRangeFor`

**Converted Types:**
| Input Type | Converted To | Notes |
|------------|--------------|-------|
| `TileableVector<T>` | `Span<T>` | Block view with offset and size |
| `Vector<T>` | `Span<T>` | Block view with offset and size |
| `Span<T>` | `Span<T>` | Block view with offset and size |
| Other types | `PlainObject<T>` | Copied by value |

#### threadId (int)
- **Range**: `0` to `threadCount - 1`
- **Purpose**: Logical thread identifier
- **Use Cases**:
  - Accessing thread-local storage arrays: `threadLocalData[threadId]`
  - Avoiding race conditions in per-thread accumulation
  - Debugging and profiling

#### taskId (int)
- **Range**: `0` to `blockCount - 1`
- **Purpose**: Unique task/block identifier
- **Use Cases**:
  - Tracking work block identity
  - Mapping blocks to data ranges
  - Debugging task distribution

**Note:** In some execution modes, `taskId` may differ from `threadId` (e.g., when blockCount > threadCount).

#### Return Value (TaskHandle)
- **Type**: `TaskHandle`
- **Purpose**: Represents completion status and enables chaining
- **Default**: Return `TaskHandle()` for immediate completion
- **Advanced**: Return a valid `TaskHandle` for asynchronous nested operations

---

## Container Type System

### TileableVector - The Tiling Controller

`TileableVector` is a smart wrapper that:
1. Determines the total work size
2. Manages data ownership automatically
3. Provides `Span<T>` views to operators

```cpp
// Lvalue reference - non-owning (stores pointer)
Vector<int> myData(1000);
TileableVector<int> tileable(myData);

// Rvalue reference - takes ownership (moves data)
TileableVector<int> owned(std::move(myData));

// Span-based construction
Span<int> span = myData.Subspan(0, 100);
TileableVector<int> fromSpan(span);
```

**Key Rule:** The **first** container argument to `ParallelRangeFor` MUST be `TileableVector` to determine work distribution.

### Working with Multiple Containers

```cpp
struct ProcessPairs : IParallelRangeForOperator<ProcessPairs> {
    TaskHandle operator()(
        Span<int> input,           // From TileableVector<int>
        Span<float> output,        // From TileableVector<float>
        PlainObject<float> scale,  // Plain value passed by copy
        int threadId, int taskId
    ) {
        for (int i = 0; i < input.Size(); ++i) {
            output[i] = input[i] * scale.value;
        }
        return TaskHandle();
    }
};

// Usage
Vector<int> input(1000);
Vector<float> output(1000);
float scaleFactor = 2.5f;

auto task = ParallelRangeFor(
    ProcessPairs{},
    TaskHandle(),
    TileableVector(input),   // First container - determines size
    TileableVector(output),  // Additional tiled container
    scaleFactor              // Plain value
);
```

### Span Operations

```cpp
// Size query
int size = data.Size();  // Number of elements in this block

// Element access
data[i] = value;         // Direct indexed access
const T& elem = data[i]; // Read access

// Subspan creation
Span<T> subrange = data.Subspan(offset, length);
```

---

## Implementation Guidelines

### Step-by-Step Implementation

#### 1. Define Your Operator Class
```cpp
struct MyOperator : IParallelRangeForOperator<MyOperator> {
    // CRTP inheritance - use your class name as template parameter
};
```

#### 2. Implement operator() with Correct Signature
```cpp
TaskHandle operator()(
    Span<T> data,      // Your data containers (converted from TileableVector)
    int threadId,      // Thread identifier
    int taskId         // Task identifier
) {
    // Implementation here
}
```

#### 3. Process Your Block
```cpp
for (int i = 0; i < data.Size(); ++i) {
    // Process element data[i]
    // Note: i is local to this block, not global index
}
```

#### 4. Handle Thread-Local State
```cpp
struct ThreadAwareOperator : IParallelRangeForOperator<ThreadAwareOperator> {
    TaskHandle operator()(
        Span<int> data,
        Span<int> perThreadResults,  // Size = threadCount
        int threadId, int taskId
    ) {
        int localSum = 0;
        for (int i = 0; i < data.Size(); ++i) {
            localSum += data[i];
        }
        perThreadResults[threadId] = localSum;  // Store in thread's slot
        return TaskHandle();
    }
};
```

#### 5. Return TaskHandle
```cpp
return TaskHandle();  // For synchronous completion
```

### Code Organization

```cpp
// MyOperator.h
#pragma once
#include "Operator/IParallelRangeForOperator.h"
#include "Container/Span.h"
#include "Dispatcher/TaskHandle.h"

struct MyOperator : IParallelRangeForOperator<MyOperator> {
    // Member variables for configuration (if needed)
    float scaleFactor;
    
    // Constructor
    MyOperator(float scale) : scaleFactor(scale) {}
    
    // Operator implementation
    TaskHandle operator()(Span<float> data, int threadId, int taskId) {
        for (int i = 0; i < data.Size(); ++i) {
            data[i] *= scaleFactor;
        }
        return TaskHandle();
    }
};
```

---

## Advanced Patterns

### Pattern 1: Thread-Local Accumulation

**Use Case:** Computing per-thread partial results (e.g., reduction, histogram)

```cpp
struct ParallelSum : IParallelRangeForOperator<ParallelSum> {
    TaskHandle operator()(
        Span<int> data,
        Span<int> perThreadSums,  // Size = threadCount
        int threadId, int taskId
    ) {
        int localSum = 0;
        for (int i = 0; i < data.Size(); ++i) {
            localSum += data[i];
        }
        // Store result in thread's slot - no synchronization needed
        perThreadSums[threadId] = localSum;
        return TaskHandle();
    }
};

// Usage
Vector<int> data(100000);
Vector<int> results(GetGlobalBackend()->GetThreadCount());
auto task = ParallelRangeFor(
    ParallelSum{},
    TaskHandle(),
    TileableVector(data),
    TileableVector(results)
);
task.Wait();
// Combine results[0..threadCount-1] for final sum
```

### Pattern 2: Multi-Container Processing

**Use Case:** Element-wise operations across multiple arrays

```cpp
struct VectorAdd : IParallelRangeForOperator<VectorAdd> {
    TaskHandle operator()(
        Span<const float> a,  // Input 1 (const)
        Span<const float> b,  // Input 2 (const)
        Span<float> result,   // Output (mutable)
        int threadId, int taskId
    ) {
        for (int i = 0; i < a.Size(); ++i) {
            result[i] = a[i] + b[i];
        }
        return TaskHandle();
    }
};

// Usage - all vectors must have same size
Vector<float> a(1000), b(1000), result(1000);
auto task = ParallelRangeFor(
    VectorAdd{},
    TaskHandle(),
    TileableVector(a),
    TileableVector(b),
    TileableVector(result)
);
```

### Pattern 3: Parameterized Operators

**Use Case:** Configurable operations with runtime parameters

```cpp
struct ThresholdFilter : IParallelRangeForOperator<ThresholdFilter> {
    float threshold;
    
    ThresholdFilter(float t) : threshold(t) {}
    
    TaskHandle operator()(
        Span<float> data,
        Span<bool> mask,
        int threadId, int taskId
    ) {
        for (int i = 0; i < data.Size(); ++i) {
            mask[i] = (data[i] > threshold);
        }
        return TaskHandle();
    }
};

// Usage
auto task = ParallelRangeFor(
    ThresholdFilter(0.5f),  // Parameterized operator
    TaskHandle(),
    TileableVector(values),
    TileableVector(outputMask)
);
```

### Pattern 4: Nested Operations (Operator Composition)

**Use Case:** Complex pipelines within a single operator

```cpp
struct ComplexPipeline : IParallelRangeForOperator<ComplexPipeline> {
    TaskHandle operator()(
        Span<int> data,
        int threadId, int taskId
    ) {
        // Step 1: Transform
        for (int i = 0; i < data.Size(); ++i) {
            data[i] = data[i] * 2;
        }
        
        // Step 2: Filter
        int writePos = 0;
        for (int i = 0; i < data.Size(); ++i) {
            if (data[i] > 10) {
                data[writePos++] = data[i];
            }
        }
        
        return TaskHandle();
    }
};
```

### Pattern 5: Block-Aware Processing

**Use Case:** When you need to know the global offset of your block

```cpp
struct ComputeGlobalIndices : IParallelRangeForOperator<ComputeGlobalIndices> {
    TaskHandle operator()(
        Span<int> data,
        Span<int> globalIndices,
        Span<int> fullData,  // Full dataset to compute offset
        int threadId, int taskId
    ) {
        // Compute global offset by pointer arithmetic
        int globalOffset = &data[0] - &fullData[0];
        
        for (int i = 0; i < data.Size(); ++i) {
            globalIndices[i] = globalOffset + i;
        }
        return TaskHandle();
    }
};
```

---

## Performance Optimization

### 1. Minimize Synchronization

❌ **Avoid:**
```cpp
std::mutex mtx;
TaskHandle operator()(Span<int> data, Span<int> sharedCounter, ...) {
    for (int i = 0; i < data.Size(); ++i) {
        std::lock_guard<std::mutex> lock(mtx);  // Contention!
        sharedCounter[0] += data[i];
    }
}
```

✅ **Prefer:**
```cpp
TaskHandle operator()(Span<int> data, Span<int> perThreadSum, int threadId, ...) {
    int localSum = 0;
    for (int i = 0; i < data.Size(); ++i) {
        localSum += data[i];  // No locks
    }
    perThreadSum[threadId] = localSum;  // Single write per thread
}
```

### 2. Memory Access Patterns

✅ **Good - Sequential Access:**
```cpp
for (int i = 0; i < data.Size(); ++i) {
    result[i] = data[i] * 2;  // Cache-friendly
}
```

❌ **Poor - Random Access:**
```cpp
for (int i = 0; i < data.Size(); ++i) {
    int randomIndex = hash(i) % data.Size();
    result[i] = data[randomIndex];  // Cache misses
}
```

### 3. Data Locality

**Tip:** Keep working set size reasonable for L1/L2 cache
```cpp
constexpr int CHUNK_SIZE = 64;  // Tune for your cache size
for (int chunk = 0; chunk < data.Size(); chunk += CHUNK_SIZE) {
    int end = std::min(chunk + CHUNK_SIZE, data.Size());
    // Process chunk [chunk..end) to improve cache reuse
}
```

### 4. Avoid False Sharing

❌ **Danger - False Sharing:**
```cpp
struct Counter {
    int count;  // Only 4 bytes
};
std::array<Counter, 8> perThreadCounters;  // Adjacent in memory!
```

✅ **Safe - Cache Line Padding:**
```cpp
struct alignas(64) Counter {  // Cache line size
    int count;
    char padding[60];
};
std::array<Counter, 8> perThreadCounters;  // No false sharing
```

### 5. Block Size Tuning

The default block size is `(totalSize + threadCount - 1) / threadCount`.

For specialized cases, consider work stealing or custom partitioning in your operator.

---

## Common Pitfalls

### 1. ❌ Forgetting TileableVector for First Container
```cpp
// WRONG
auto task = ParallelRangeFor(
    MyOp{},
    TaskHandle(),
    myVector  // Missing TileableVector wrapper!
);

// CORRECT
auto task = ParallelRangeFor(
    MyOp{},
    TaskHandle(),
    TileableVector(myVector)
);
```

### 2. ❌ Using Global Index Instead of Block-Local
```cpp
// WRONG
TaskHandle operator()(Span<int> data, int threadId, int taskId) {
    for (int globalIdx = 0; globalIdx < 10000; ++globalIdx) {  // Wrong!
        data[globalIdx] = ...;  // Out of bounds!
    }
}

// CORRECT
TaskHandle operator()(Span<int> data, int threadId, int taskId) {
    for (int i = 0; i < data.Size(); ++i) {  // Use block size
        data[i] = ...;
    }
}
```

### 3. ❌ Race Conditions in Shared State
```cpp
// WRONG
int sharedCounter = 0;
TaskHandle operator()(Span<int> data, int threadId, int taskId) {
    for (int i = 0; i < data.Size(); ++i) {
        sharedCounter++;  // RACE CONDITION!
    }
}

// CORRECT
TaskHandle operator()(Span<int> data, Span<int> counters, int threadId, ...) {
    int local = 0;
    for (int i = 0; i < data.Size(); ++i) {
        local++;
    }
    counters[threadId] = local;  // Thread-local storage
}
```

### 4. ❌ Mismatched Container Sizes
```cpp
// WRONG - sizes don't match!
Vector<int> input(1000);
Vector<int> output(500);  // Different size!
ParallelRangeFor(MyOp{}, TaskHandle(), 
    TileableVector(input), TileableVector(output));

// CORRECT - same size
Vector<int> input(1000);
Vector<int> output(1000);
ParallelRangeFor(MyOp{}, TaskHandle(),
    TileableVector(input), TileableVector(output));
```

### 5. ❌ Not Handling Empty Containers
```cpp
// ParallelRangeFor handles empty containers automatically
// but your operator should be defensive:
TaskHandle operator()(Span<int> data, int threadId, int taskId) {
    if (data.Size() == 0) return TaskHandle();  // Early exit
    // ... process data ...
}
```

---

## Reference Examples

### Example 1: Simple Element-Wise Transform

```cpp
struct Square : IParallelRangeForOperator<Square> {
    TaskHandle operator()(Span<int> data, int threadId, int taskId) {
        for (int i = 0; i < data.Size(); ++i) {
            data[i] = data[i] * data[i];
        }
        return TaskHandle();
    }
};
```

### Example 2: Histogram Computation

```cpp
struct Histogram : IParallelRangeForOperator<Histogram> {
    TaskHandle operator()(
        Span<const int> data,
        Span<uint32_t> buckets,        // Size = threadCount * bucketCount
        PlainObject<int> bucketCount,
        int threadId, int taskId
    ) {
        int offset = threadId * bucketCount.value;
        for (int i = 0; i < data.Size(); ++i) {
            int bucket = data[i] % bucketCount.value;
            buckets[offset + bucket]++;
        }
        return TaskHandle();
    }
};
```

### Example 3: From RadixSort (Real-World Example)

```cpp
struct GatherOperator : IParallelRangeForOperator<GatherOperator> {
    TaskHandle operator()(
        Span<uint32_t> dataArray,
        Span<uint32_t> remapArray,
        Span<uint32_t> bucket,
        Span<uint32_t> globalDataArray,
        Span<std::tuple<int, int>> bucketToRangeRemap,
        PlainObject<int> pass,
        PlainObject<std::function<void()>>,
        int threadId, int taskId
    ) {
        // Compute range mapping
        int rangeBegin = &dataArray[0] - &globalDataArray[0];
        bucketToRangeRemap[taskId] = std::make_tuple(
            rangeBegin, 
            rangeBegin + dataArray.Size()
        );
        
        // Count keys per bucket
        uint32_t bitOffset = static_cast<uint32_t>(pass.value) * 8;
        uint32_t bitMask = (1 << 8) - 1;
        for (int i = 0; i < dataArray.Size(); ++i) {
            uint64_t key = (dataArray[i] >> bitOffset) & bitMask;
            ++bucket[threadId * 256 + key];
        }
        return TaskHandle();
    }
};
```

### Example 4: Thread-Local Buffer Pattern

```cpp
struct ProcessWithLocalBuffer : IParallelRangeForOperator<ProcessWithLocalBuffer> {
    TaskHandle operator()(
        Span<float> input,
        Span<float> output,
        int threadId, int taskId
    ) {
        // Allocate thread-local temporary buffer
        std::vector<float> localBuffer(input.Size());
        
        // Stage 1: Transform into local buffer
        for (int i = 0; i < input.Size(); ++i) {
            localBuffer[i] = std::sqrt(input[i]);
        }
        
        // Stage 2: Filter and write to output
        int writePos = 0;
        for (int i = 0; i < localBuffer.size(); ++i) {
            if (localBuffer[i] > 1.0f) {
                output[writePos++] = localBuffer[i];
            }
        }
        
        return TaskHandle();
    }
};
```

---

## Debugging Tips

### 1. Enable Debug Mode
```cpp
#define IMMEDIATE_COMPLETE_TASK 1
```
This forces synchronous execution, making debugging easier.

### 2. Add Logging
```cpp
TaskHandle operator()(Span<int> data, int threadId, int taskId) {
    printf("[Thread %d, Task %d] Processing %d elements\n", 
           threadId, taskId, data.Size());
    // ... implementation ...
}
```

### 3. Validate Block Sizes
```cpp
TaskHandle operator()(Span<int> data, int threadId, int taskId) {
    assert(data.Size() > 0 && "Empty block!");
    assert(data.Size() <= expectedBlockSize && "Block too large!");
    // ... implementation ...
}
```

### 4. Check Thread Safety
Use thread sanitizers:
```bash
cmake -DCMAKE_CXX_FLAGS="-fsanitize=thread" ..
```

---

## Testing Your Operator

### Unit Test Template

```cpp
#include <cassert>
#include "Backend/Backend.h"

void TestMyOperator() {
    // Setup
    Vector<int> input(1000);
    for (int i = 0; i < 1000; ++i) {
        input.PushBack(i);
    }
    
    // Execute
    auto task = ParallelRangeFor(
        MyOperator{},
        TaskHandle(),
        TileableVector(input)
    );
    task.Wait();
    
    // Verify
    for (int i = 0; i < 1000; ++i) {
        assert(input[i] == expected_value);
    }
    
    printf("TestMyOperator: PASSED\n");
}
```

### Performance Benchmarking

```cpp
#include <chrono>

void BenchmarkMyOperator() {
    Vector<int> data(10'000'000);
    // ... initialize ...
    
    auto start = std::chrono::high_resolution_clock::now();
    
    auto task = ParallelRangeFor(
        MyOperator{},
        TaskHandle(),
        TileableVector(data)
    );
    task.Wait();
    
    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
    
    printf("Processed %zu elements in %lld ms\n", 
           data.Size(), duration.count());
}
```

---

## Further Reading

- **libdop README.md**: Complete library overview and architecture
- **Source/Operator/IParallelRangeForOperator.h**: Interface definition
- **Source/Dispatcher/ParallelRangeFor.h**: Dispatcher implementation
- **Tests/RadixSortTest/RadixSort.h**: Complex real-world example
- **Source/Dispatcher/Reduction.h**: Reduction operator patterns

---

## Changelog

- **v1.0** (2026-02-07): Initial release

---

## License

This document is part of the libdop project. See project LICENSE for details.
