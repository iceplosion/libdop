# RadixSort Operator Developer Documentation

## Table of Contents
1. [Overview](#overview)
2. [Operator Definitions](#operator-definitions)
3. [Dependency Analysis](#dependency-analysis)
   - [Definition Dependencies](#definition-dependencies)
   - [Task Schedule Dependencies](#task-schedule-dependencies)
4. [Algorithm Flow](#algorithm-flow)
5. [Key Data Structures](#key-data-structures)
6. [Testing Suite](#testing-suite)

---

## Overview

The RadixSort implementation is a parallel, multi-pass sorting algorithm that uses a task-based execution model. It is implemented as a **header-only library** in `RadixSort.h`.

**Features:**
- Generic key types (integral types and trivially copyable structs)
- Optional index remapping (`recordRemap` template parameter)
- Parallel execution with thread-safe bucket operations
- Ping-pong buffer strategy for multi-pass sorting
- Header-only implementation for easy integration

**Key Characteristics:**
- **Base Bit:** 8-bit radix (256 buckets per pass)
- **Passes:** `ceil(sizeof(TKey) / 8)` passes
- **Parallelism:** Thread-per-task with dependency tracking via `TaskHandle`
- **Integration:** Simply `#include "RadixSort.h"` - no separate compilation needed

---

## Operator Definitions

### Internal Operators (Nested in RadixSort)

| Operator | Purpose | Base Class | Parallelism |
|----------|---------|------------|-------------|
| `ClearBucketOperator` | Initialize bucket counts to zero | `IParallelRangeForOperator` | Parallel |
| `GatherOperator` | Count elements per bucket per thread | `IParallelRangeForOperator` | Parallel |
| `BucketAdditionOperator` | Add bucket counts (used by reduction) | `IParallelRangeForOperator` | Parallel |
| `BucketReductionOperator` | Reduce per-thread buckets to global counts | `ISimpleOperator` | Multi-wave parallel |
| `BucketScanOperator` | Compute prefix sum (exclusive scan) | `ISimpleOperator` | Parallel scan |
| `CopyBucketOperator` | Copy bucket arrays | `IParallelRangeForOperator` | Parallel |
| `ComputeThreadOffsetOperator` | Compute per-thread write offsets | `IParallelRangeForOperator` | Parallel |
| `ScatterOperator` | Distribute elements to sorted positions | `IParallelRangeForOperator` | Parallel |
| `CopyBackOperator` | Copy sorted data back to original array | `IParallelRangeForOperator` | Parallel |
| `CopyBackRemapOperator` | Copy remap indices back | `IParallelRangeForOperator` | Parallel |

### Helper Structs

- **`BucketReductionOperator::Addition`**: Functor for bucket addition
- **`BucketScanOperator::Addition`**: Functor for prefix sum operation

---

## Dependency Analysis

### Definition Dependencies

This diagram shows how operators depend on each other through containment and usage relationships. An operator depends on another if it contains or uses that operator in its implementation.

```mermaid
graph TD
    RS[RadixSort]
    
    CBO[ClearBucketOperator]
    GO[GatherOperator]
    BAO[BucketAdditionOperator]
    BRO[BucketReductionOperator]
    BSO[BucketScanOperator]
    CPBO[CopyBucketOperator]
    CTO[ComputeThreadOffsetOperator]
    SO[ScatterOperator]
    CBKO[CopyBackOperator]
    CBRMO[CopyBackRemapOperator]
    
    RS --> CBO
    RS --> GO
    RS --> BAO
    RS --> BRO
    RS --> BSO
    RS --> CPBO
    RS --> CTO
    RS --> SO
    RS --> CBKO
    RS --> CBRMO
    
    BRO --> BAO
    
    style RS fill:#4a90e2,color:#fff,stroke:#2d5a8a,stroke-width:3px
    style CBO fill:#99ccff,stroke:#0066cc
    style GO fill:#99ccff,stroke:#0066cc
    style BAO fill:#ffb3b3,stroke:#cc0000
    style BRO fill:#cc99ff,stroke:#6600cc
    style BSO fill:#cc99ff,stroke:#6600cc
    style CPBO fill:#99ccff,stroke:#0066cc
    style CTO fill:#99ccff,stroke:#0066cc
    style SO fill:#99ccff,stroke:#0066cc
    style CBKO fill:#99ccff,stroke:#0066cc
    style CBRMO fill:#99ccff,stroke:#0066cc
```

**Legend:**
- **Arrows (→):** Dependency (one operator depends on another through containment or usage)
- **Blue nodes:** Standard parallel operators
- **Purple nodes:** Complex operators (reduction, scan)
- **Red nodes:** Helper operators used by other operators

---

### Task Schedule Dependencies

This diagram shows the execution order and data flow dependencies during runtime. Each pass through the sorting algorithm follows this sequence:

```mermaid
graph TD
    START([Start RadixSort Pass N])
    
    %% Step 1: Clear
    CLEAR[1. ClearBucketOperator<br/>Clear gather buckets]
    
    %% Step 2: Gather
    GATHER[2. GatherOperator<br/>Count elements per thread per bucket<br/>+ Record bucket-to-range mapping]
    
    %% Step 3: Copy
    COPY_BUCKET[3. CopyBucketOperator<br/>Copy gather buckets → scatter buckets<br/>preserve counts]
    
    %% Step 4: Reduction
    REDUCTION[4. BucketReductionOperator<br/>Sum bucket counts across threads<br/>uses BucketAdditionOperator]
    
    %% Step 5: Scan
    SCAN[5. BucketScanOperator<br/>Exclusive prefix sum<br/>compute global offsets]
    
    %% Step 6: Compute Offsets
    COMPUTE_OFFSET[6. ComputeThreadOffsetOperator<br/>Compute per-thread write offsets<br/>in scatter buckets]
    
    %% Step 7: Scatter
    SCATTER[7. ScatterOperator<br/>Parallel scatter elements<br/>to sorted positions]
    
    %% Check for next pass
    CHECK_PASS{More passes<br/>needed?}
    
    %% Ping-pong swap
    SWAP[Swap input/output buffers<br/>inputSpan ⟷ outputSpan]
    
    %% Final copy back
    CHECK_ODD{Odd number<br/>of passes?}
    COPY_BACK[8. CopyBackOperator<br/>Copy data buffer → original array]
    COPY_REMAP[9. CopyBackRemapOperator<br/>Copy remap buffer → original array<br/>if recordRemap=true]
    
    END([End RadixSort])
    
    %% Dependencies
    START --> CLEAR
    CLEAR -->|deps| GATHER
    GATHER -->|deps| COPY_BUCKET
    COPY_BUCKET -->|deps| REDUCTION
    REDUCTION -->|deps| SCAN
    SCAN -->|deps| COMPUTE_OFFSET
    COMPUTE_OFFSET -->|deps| SCATTER
    SCATTER -->|deps| CHECK_PASS
    
    CHECK_PASS -->|Yes| SWAP
    SWAP --> CLEAR
    
    CHECK_PASS -->|No| CHECK_ODD
    CHECK_ODD -->|Yes| COPY_BACK
    CHECK_ODD -->|No| END
    
    COPY_BACK -->|deps| COPY_REMAP
    COPY_REMAP --> END
    
    %% Styling
    style START fill:#e1f5ff
    style END fill:#e1f5ff
    style CLEAR fill:#fff4e1
    style GATHER fill:#ffe1e1
    style COPY_BUCKET fill:#fff4e1
    style REDUCTION fill:#f5e1ff
    style SCAN fill:#f5e1ff
    style COMPUTE_OFFSET fill:#e1ffe1
    style SCATTER fill:#ffe1e1
    style CHECK_PASS fill:#ffd4d4
    style CHECK_ODD fill:#ffd4d4
    style SWAP fill:#d4e4ff
    style COPY_BACK fill:#fff4e1
    style COPY_REMAP fill:#fff4e1
```

---

## Algorithm Flow

### High-Level Algorithm

1. **Initialize:** Set up buffers, buckets, and remap arrays
2. **Multi-pass loop:** For each 8-bit chunk of the key:
   - **Phase 1 - Gather:** Count elements per bucket per thread
   - **Phase 2 - Reduce:** Aggregate counts to get global bucket sizes
   - **Phase 3 - Scan:** Convert counts to offsets (prefix sum)
   - **Phase 4 - Compute Offsets:** Determine per-thread write positions
   - **Phase 5 - Scatter:** Write elements to sorted positions
   - **Phase 6 - Swap buffers** for next pass
3. **Finalize:** If odd passes, copy result back to original array

### Key Extraction

```cpp
template<typename T>
inline static uint64_t ExtractKey(const T &v, uint64_t bitOffset, uint64_t bitMask)
```

- **For integral types:** Bitwise shift and mask
- **For structs:** Memory copy of relevant bytes

---

## Key Data Structures

### Buffers

| Buffer | Purpose | Size |
|--------|---------|------|
| `dataBuffer` | Ping-pong buffer for data | `dataArray.Size()` |
| `remapBuffer` | Ping-pong buffer for remap indices | `remapArray.Size()` (if `recordRemap=true`) |
| `gatherBuckets` | Per-thread bucket counts | `256 × threadCount` |
| `scatterBuckets` | Per-thread write offsets | `256 × threadCount` |
| `bucketToRangeRemap` | Maps task to data range | `threadCount` |

### Bucket Layout

```
gatherBuckets / scatterBuckets:
[Thread 0: bucket 0-255][Thread 1: bucket 0-255]...[Thread N: bucket 0-255]
```

Each thread maintains separate bucket counts to avoid synchronization during gather.

---

## Task Dependency Rules

### Rule 1: Sequential Phase Execution
Each phase must complete before the next begins within a pass:
```
Clear → Gather → Copy → Reduce → Scan → ComputeOffset → Scatter
```

### Rule 2: Pass-to-Pass Dependency
Pass N+1 depends on the completion of Pass N's scatter phase.

### Rule 3: Buffer Swap
After each scatter, buffers are swapped:
```cpp
std::swap(inputSpan, outputSpan);
```

### Rule 4: Final Copy-Back Condition
If `numPasses` is odd, result is in buffer → must copy back to original.

---

## Parallel Execution Model

### ClearBucketOperator
- **Parallelism:** Tiles over `gatherBuckets`
- **Work:** Zero initialization
- **Thread-safety:** Non-overlapping tile ranges

### GatherOperator
- **Parallelism:** Tiles over input data
- **Work:** Read data, extract key, increment bucket count
- **Thread-safety:** Each thread writes to its own bucket slice

### BucketReductionOperator
- **Parallelism:** Multi-wave parallel reduction (log₂N waves)
- **Work:** Pairwise bucket addition
- **Thread-safety:** Wave synchronization via TaskHandle

### BucketScanOperator
- **Parallelism:** Parallel prefix sum algorithm
- **Work:** Exclusive scan over 256 buckets
- **Thread-safety:** Scan algorithm handles synchronization

### ComputeThreadOffsetOperator
- **Parallelism:** Tiles over buckets (256 buckets)
- **Work:** For each bucket, compute per-thread write offset
- **Thread-safety:** Non-overlapping bucket ranges

### ScatterOperator
- **Parallelism:** Tiles over data ranges (per-thread input ranges)
- **Work:** Read from input range, write to computed offset, decrement offset
- **Thread-safety:** Write positions are pre-computed to be non-overlapping

---

## Testing Suite

### Test Coverage

| Test ID | Test Name | Purpose |
|---------|-----------|---------|
| TEST 1 | `Test_BasicUint32_WithRemap` | Basic functionality with remap tracking |
| TEST 2 | `Test_BasicUint32_NoRemap` | Basic functionality without remap |
| TEST 3 | `Test_Uint64Sorting` | Large integer type (8 bytes, 8 passes) |
| TEST 4 | `Test_Uint8Sorting` | Small integer type (1 byte, 1 pass) |
| TEST 5 | `Test_LargeStructSorting` | 16-byte struct (16 passes) |
| TEST 6 | `Test_EmptyArray` | Edge case: empty input |
| TEST 7 | `Test_SingleElement` | Edge case: single element |
| TEST 8 | `Test_IdenticalElements` | Edge case: all duplicates |
| TEST 9 | `Test_AlreadySorted` | Best case: pre-sorted |
| TEST 10 | `Test_ReverseSorted` | Worst case: reverse sorted |
| TEST 11 | `Test_FuzzTest` | Random data, random sizes (10 iterations) |
| TEST 12 | `Test_StressTest_Large` | Performance test: 10,000 elements |
| TEST 13 | `Test_Benchmark` | Benchmark: 100, 500, 1000, 5000 elements |
| TEST 14 | `Test_MultipleInvocations` | Sequential invocations |

### Individual Operator Unit Tests

| Test ID | Test Name | Operator Tested | Test Type |
|---------|-----------|-----------------|-----------|
| TEST 15 | `Test_ClearBucketOperator` | ClearBucketOperator | Unit test with multiple sizes (256, 512, 1024) |
| TEST 16 | `Test_GatherOperator` | GatherOperator | Unit test verifying bucket counts match manual counts |
| TEST 17 | `Test_BucketAdditionOperator` | BucketAdditionOperator | Unit test with random addition verification |
| TEST 18 | `Test_BucketReductionOperator` | BucketReductionOperator | Unit test verifying multi-wave reduction |
| TEST 19 | `Test_BucketScanOperator` | BucketScanOperator | Unit test verifying exclusive prefix sum |
| TEST 20 | `Test_CopyBucketOperator` | CopyBucketOperator | Unit test with multiple sizes |
| TEST 21 | `Test_ComputeThreadOffsetOperator` | ComputeThreadOffsetOperator | Unit test verifying offset computation |
| TEST 22 | `Test_ScatterOperator` | ScatterOperator | Unit test verifying parallel scatter |
| TEST 23 | `Test_CopyBackOperator` | CopyBackOperator | Unit test with multiple sizes |
| TEST 24 | `Test_CopyBackRemapOperator` | CopyBackRemapOperator | Unit test with multiple sizes |
| TEST 25 | `Test_AllOperators_Fuzz` | Multiple operators | Fuzz test (5 iterations per operator) |

### Test Details

#### TEST 15: ClearBucketOperator
**Purpose:** Verify that ClearBucketOperator correctly zeroes all bucket values in parallel.
**Input:** Buckets filled with random non-zero values (sizes: 256, 512, 1024)
**Expected Output:** All bucket values set to 0
**Verification:** Direct comparison of all values against 0

#### TEST 16: GatherOperator
**Purpose:** Verify that GatherOperator correctly counts elements per bucket per thread.
**Input:** 100 random uint32_t values (0-255), 4 threads, 256 buckets
**Expected Output:** Bucket counts match manual counting
**Verification:** 
- Total count equals input size
- Per-bucket counts match manual histogram

#### TEST 17: BucketAdditionOperator
**Purpose:** Verify pairwise bucket addition for reduction.
**Input:** Two arrays with random values (sizes: 256, 512)
**Expected Output:** dest[i] = original_dest[i] + source[i]
**Verification:** Element-by-element comparison with expected results

#### TEST 18: BucketReductionOperator
**Purpose:** Verify multi-wave logarithmic reduction across threads.
**Input:** 256 buckets × threadCount with random values
**Expected Output:** Thread 0's buckets contain sum across all threads
**Verification:** Thread 0 buckets match manually computed sums

#### TEST 19: BucketScanOperator
**Purpose:** Verify exclusive prefix sum computation.
**Input:** 256 buckets with random counts
**Expected Output:** bucket[i] = sum(bucket[0..i-1])
**Verification:** Each element matches manually computed prefix sum

#### TEST 20: CopyBucketOperator
**Purpose:** Verify parallel copying preserves bucket counts.
**Input:** Source array with random values (sizes: 256, 512, 1024)
**Expected Output:** Destination exactly matches source
**Verification:** Element-by-element equality check

#### TEST 21: ComputeThreadOffsetOperator
**Purpose:** Verify per-thread write offset computation for scatter.
**Input:** Global bucket offsets and per-thread counts
**Expected Output:** Per-thread decreasing offsets computed backward from global offsets
**Verification:** Offsets match expected backward computation

#### TEST 22: ScatterOperator
**Purpose:** Verify parallel scatter writes elements to sorted positions.
**Input:** 100 random elements distributed across threads
**Expected Output:** All elements scattered to non-overlapping positions
**Verification:** All output positions filled, all values present

#### TEST 23: CopyBackOperator
**Purpose:** Verify copying sorted data back to original array.
**Input:** Sorted data in buffer (sizes: 50, 100, 200)
**Expected Output:** Original array matches sorted buffer
**Verification:** Element-by-element equality check

#### TEST 24: CopyBackRemapOperator
**Purpose:** Verify copying remap indices back to original array.
**Input:** Remap indices in buffer (sizes: 50, 100, 200)
**Expected Output:** Original remap array matches buffer
**Verification:** Element-by-element equality check

#### TEST 25: AllOperators_Fuzz
**Purpose:** Fuzz test multiple operators with random inputs.
**Operators Tested:** ClearBucket, BucketAddition, CopyBucket
**Iterations:** 5 iterations with random sizes (10-100 elements)
**Verification:** Each operator's invariants verified per iteration

### Test Utilities

```cpp
template <typename T>
bool IsSorted(const Vector<T>& data);  // Verify sorted order

template <typename T>
void PrintData(const Vector<T>& data, const char* name = "Data");  // Debug output
```

---

## Performance Considerations

### Time Complexity
- **Per pass:** O(n + 256k) where n = data size, k = thread count
- **Total:** O((sizeof(TKey) / 8) × (n + 256k))

### Space Complexity
- **Buffers:** O(n) for data + O(n) for remap (if enabled)
- **Buckets:** O(256k)
- **Total:** O(2n + 512k)

### Optimization Strategies
1. **Parallel bucket clearing** reduces initialization overhead
2. **Logarithmic reduction** minimizes synchronization (log₂k waves)
3. **Ping-pong buffers** eliminate redundant copies
4. **Pre-computed offsets** enable lock-free scatter

---

## Common Pitfalls

### 1. Buffer Swap Tracking
**Problem:** After odd number of passes, result is in buffer, not original array.
**Solution:** Final copy-back when `numPasses % 2 == 1`

### 2. Remap Array Size
**Problem:** `remapArray.Size() != dataArray.Size()` causes assertion failure.
**Solution:** Always validate sizes when `recordRemap=true`.

### 3. ExtractKey for Custom Types
**Problem:** Non-trivially-copyable types cause compilation error.
**Solution:** Specialize `ExtractKey` for custom types.

### 4. Bucket Index Calculation
**Problem:** Incorrect bucket indexing causes data corruption.
**Formula:** `bucketIndex = threadId × 256 + keyValue`

---

## Future Enhancements

1. **Adaptive radix:** Use smaller radix for small key ranges
2. **Hybrid sort:** Switch to quicksort for small partitions
3. **GPU acceleration:** Port scatter/gather to GPU kernels
4. **Stability option:** Add stable sort variant
5. **In-place sorting:** Eliminate buffer allocation for small arrays

---

## References

- **Test Documentation:** [RadixSortTest.md](RadixSortTest.md) - Comprehensive test suite documentation
- **Radix Sort Algorithm:** Donald Knuth, *The Art of Computer Programming, Volume 3*
- **Parallel Patterns:** Tim Mattson et al., *Patterns for Parallel Programming*
- **Task Graphs:** TBB (Threading Building Blocks) documentation

---

## Revision History

| Date | Version | Author | Changes |
|------|---------|--------|---------|
| 2026-02-01 | 2.0 | Documentation Team | Separated test documentation to RadixSortTest.md |
| 2026-01-31 | 1.0 | Documentation Team | Initial developer documentation |

---

## Contact

For questions or contributions, please refer to the project's main README or contact the development team.
