# RadixSort Test Suite Documentation

## Table of Contents
1. [Overview](#overview)
2. [Test Coverage](#test-coverage)
3. [Integration Tests](#integration-tests)
4. [Individual Operator Unit Tests](#individual-operator-unit-tests)
5. [Test Utilities](#test-utilities)

---

## Overview

The RadixSort test suite provides comprehensive validation of both the complete RadixSort operator and each individual sub-operator. The test suite is divided into two main categories:

1. **Integration Tests (TEST 1-14)**: End-to-end tests of the complete RadixSort operator
2. **Unit Tests (TEST 15-25)**: Individual operator tests with controlled inputs

**Total Test Count:** 25 test suites
- 14 RadixSort integration tests
- 11 Individual operator tests

---

## Test Coverage

### Integration Tests Summary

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

### Individual Operator Unit Tests Summary

| Test ID | Test Name | Operator Tested | Test Type |
|---------|-----------|-----------------|-----------|
| TEST 15 | `Test_ClearBucketOperator` | ClearBucketOperator | Unit test with multiple sizes |
| TEST 16 | `Test_GatherOperator` | GatherOperator | Unit test verifying bucket counts |
| TEST 17 | `Test_BucketAdditionOperator` | BucketAdditionOperator | Unit test with random addition |
| TEST 18 | `Test_BucketReductionOperator` | BucketReductionOperator | Unit test verifying multi-wave reduction |
| TEST 19 | `Test_BucketScanOperator` | BucketScanOperator | Unit test verifying exclusive prefix sum |
| TEST 20 | `Test_CopyBucketOperator` | CopyBucketOperator | Unit test with multiple sizes |
| TEST 21 | `Test_ComputeThreadOffsetOperator` | ComputeThreadOffsetOperator | Unit test verifying offset computation |
| TEST 22 | `Test_ScatterOperator` | ScatterOperator | Unit test verifying parallel scatter |
| TEST 23 | `Test_CopyBackOperator` | CopyBackOperator | Unit test with multiple sizes |
| TEST 24 | `Test_CopyBackRemapOperator` | CopyBackRemapOperator | Unit test with multiple sizes |
| TEST 25 | `Test_AllOperators_Fuzz` | Multiple operators | Fuzz test (5 iterations) |

---

## Integration Tests

### TEST 1: Test_BasicUint32_WithRemap
**Purpose:** Verify basic uint32_t sorting with remap index tracking.

**Input:**
```cpp
uint32_t testData[] = {42, 17, 99, 5, 88, 3, 56, 21, 14, 77};
```

**Expected Output:**
- Data sorted in ascending order: `{3, 5, 14, 17, 21, 42, 56, 77, 88, 99}`
- Remap array correctly maps sorted positions to original indices
- `original[remap[i]] == sorted[i]` for all i

**Verification:**
- `IsSorted(data)` returns true
- Remap correctness check passes

---

### TEST 2: Test_BasicUint32_NoRemap
**Purpose:** Verify basic uint32_t sorting without remap tracking (ensure no crash when remap is disabled).

**Input:**
- Same test data as TEST 1
- Empty remap array
- `recordRemap=false`

**Expected Output:**
- Data sorted in ascending order
- No remap array populated
- No crashes or assertions

**Verification:**
- `IsSorted(data)` returns true

---

### TEST 3: Test_Uint64Sorting
**Purpose:** Verify sorting of 64-bit integers (requires 8 passes).

**Input:**
```cpp
uint64_t testData[] = {1000000000000ULL, 500000000000ULL, 9999999999999ULL,
                       1ULL, 123456789012ULL, 555555555555ULL,
                       888888888888ULL, 2ULL, 777777777777ULL, 333333333333ULL};
```

**Expected Output:**
- Data sorted correctly despite large values
- Remap array correctly tracks original positions
- All 8 passes execute correctly

**Verification:**
- `IsSorted(data)` returns true
- Remap validation passes

---

### TEST 4: Test_Uint8Sorting
**Purpose:** Verify sorting of 8-bit integers (single pass, edge case for small types).

**Input:**
```cpp
uint8_t testData[] = {255, 0, 128, 1, 200, 50, 100, 25, 150, 75, 10, 200, 5, 250, 125, 200};
```

**Expected Output:**
- Data sorted in ascending order
- Only 1 pass required (sizeof(uint8_t) = 1)
- Duplicate values (200 appears 3 times) handled correctly

**Verification:**
- `IsSorted(data)` returns true
- Remap validation passes

---

### TEST 5: Test_LargeStructSorting
**Purpose:** Verify sorting of custom 16-byte struct (requires 16 passes).

**Struct Definition:**
```cpp
struct LargeKey {
    uint64_t high;
    uint64_t low;
    bool operator<(const LargeKey& other) const;
    bool operator==(const LargeKey& other) const;
};
```

**Input:**
```cpp
LargeKey testData[] = {
    {1, 5}, {0, 10}, {1, 3}, {2, 1},
    {0, 20}, {1, 1}, {2, 0}, {0, 5}
};
```

**Expected Output:**
- Data sorted by `high` first, then `low`
- 16 passes executed
- Remap tracking works for custom types

**Verification:**
- `IsSorted(data)` returns true
- Remap validation passes

---

### TEST 6: Test_EmptyArray
**Purpose:** Edge case - ensure empty arrays don't crash.

**Input:**
- Empty `Vector<uint32_t>`

**Expected Output:**
- No crash
- Array remains empty

**Verification:**
- `data.Size() == 0`

---

### TEST 7: Test_SingleElement
**Purpose:** Edge case - single element should remain unchanged.

**Input:**
- Array with single element: `{42}`

**Expected Output:**
- Element unchanged: `{42}`
- Remap maps to itself: `remap[0] == 0`

**Verification:**
- `data[0] == 42`
- `remap[0] == 0`

---

### TEST 8: Test_IdenticalElements
**Purpose:** Edge case - all elements identical.

**Input:**
- 20 elements, all with value 42

**Expected Output:**
- All elements remain 42
- No crashes or infinite loops

**Verification:**
- All elements equal 42

---

### TEST 9: Test_AlreadySorted
**Purpose:** Best case - data already in sorted order.

**Input:**
- Array: `{0, 10, 20, 30, ..., 140}`

**Expected Output:**
- Data remains unchanged
- Remap is identity mapping: `remap[i] == i`

**Verification:**
- Data unchanged
- Remap is identity

---

### TEST 10: Test_ReverseSorted
**Purpose:** Worst case - data in reverse sorted order.

**Input:**
- Array: `{140, 130, 120, ..., 10, 0}`

**Expected Output:**
- Data reversed to ascending order
- Remap correctly tracks original positions

**Verification:**
- `IsSorted(data)` returns true

---

### TEST 11: Test_FuzzTest
**Purpose:** Random testing with various sizes and values.

**Parameters:**
- 10 iterations
- Random sizes: 1-100 elements
- Random uint32_t values: 0 to UINT32_MAX

**Expected Output:**
- All iterations produce sorted data
- Remap validation passes for all iterations

**Verification:**
- `IsSorted(data)` for each iteration
- Remap validation for each iteration

---

### TEST 12: Test_StressTest_Large
**Purpose:** Performance test with large dataset.

**Parameters:**
- 10,000 elements
- Random uint32_t values

**Expected Output:**
- Data sorted correctly
- Execution time reported
- Spot-check remap correctness (first 100 elements)

**Verification:**
- `IsSorted(data)` returns true
- Sample remap checks pass

---

### TEST 13: Test_Benchmark
**Purpose:** Performance benchmark across different sizes.

**Sizes Tested:**
- 100, 500, 1000, 5000 elements

**Output:**
- Execution time for each size
- Performance scaling analysis

**Verification:**
- All sizes produce sorted output

---

### TEST 14: Test_MultipleInvocations
**Purpose:** Test multiple sequential invocations.

**Procedure:**
1. Sort with `recordRemap=false`
2. Sort again (on already sorted data) with `recordRemap=true`

**Expected Output:**
- Both invocations succeed
- Final result is sorted

**Verification:**
- `IsSorted(data)` after both passes

---

## Individual Operator Unit Tests

### TEST 15: Test_ClearBucketOperator
**Purpose:** Verify that ClearBucketOperator correctly zeroes all bucket values in parallel.

**Test Sizes:** 256, 512, 1024

**Procedure:**
1. Fill buckets with random non-zero values
2. Run ClearBucketOperator
3. Verify all values are 0

**Verification:**
- All bucket values equal 0

---

### TEST 16: Test_GatherOperator
**Purpose:** Verify that GatherOperator correctly counts elements per bucket per thread.

**Input:**
- 100 random uint32_t values (0-255)
- 4 threads
- 256 buckets

**Expected Output:**
- Bucket counts match manual counting
- Total count equals input size

**Verification:**
- `totalCount == dataSize`
- Per-bucket counts match manual histogram

---

### TEST 17: Test_BucketAdditionOperator
**Purpose:** Verify pairwise bucket addition for reduction.

**Test Sizes:** 256, 512

**Procedure:**
1. Create two arrays with random values
2. Run BucketAdditionOperator
3. Verify `dest[i] = original_dest[i] + source[i]`

**Verification:**
- Element-by-element comparison with expected results

---

### TEST 18: Test_BucketReductionOperator
**Purpose:** Verify multi-wave logarithmic reduction across threads.

**Input:**
- 256 buckets × threadCount
- Random values

**Expected Output:**
- Thread 0's buckets contain sum across all threads

**Verification:**
- Thread 0 buckets match manually computed sums

---

### TEST 19: Test_BucketScanOperator
**Purpose:** Verify exclusive prefix sum computation.

**Input:**
- 256 buckets with random counts

**Expected Output:**
- `bucket[i] = sum(bucket[0..i-1])`
- Exclusive scan (bucket[0] = 0)

**Verification:**
- Each element matches manually computed prefix sum

---

### TEST 20: Test_CopyBucketOperator
**Purpose:** Verify parallel copying preserves bucket counts.

**Test Sizes:** 256, 512, 1024

**Procedure:**
1. Fill source array with random values
2. Run CopyBucketOperator
3. Verify destination exactly matches source

**Verification:**
- Element-by-element equality check

---

### TEST 21: Test_ComputeThreadOffsetOperator
**Purpose:** Verify per-thread write offset computation for scatter.

**Input:**
- Global bucket offsets (from scan)
- Per-thread counts (from gather)

**Expected Output:**
- Per-thread decreasing offsets computed backward from global offsets

**Verification:**
- Offsets match expected backward computation:
  - `offset[tid] = globalOffset - sum(counts[0..tid-1])`

---

### TEST 22: Test_ScatterOperator
**Purpose:** Verify parallel scatter writes elements to sorted positions.

**Input:**
- 100 random elements distributed across threads
- Pre-computed offsets

**Expected Output:**
- All elements scattered to non-overlapping positions
- All output positions filled

**Verification:**
- All output positions filled
- All input values present in output

---

### TEST 23: Test_CopyBackOperator
**Purpose:** Verify copying sorted data back to original array.

**Test Sizes:** 50, 100, 200

**Procedure:**
1. Create sorted data in buffer
2. Run CopyBackOperator
3. Verify original array matches buffer

**Verification:**
- Element-by-element equality check

---

### TEST 24: Test_CopyBackRemapOperator
**Purpose:** Verify copying remap indices back to original array.

**Test Sizes:** 50, 100, 200

**Procedure:**
1. Create remap indices in buffer
2. Run CopyBackRemapOperator
3. Verify original remap array matches buffer

**Verification:**
- Element-by-element equality check

---

### TEST 25: Test_AllOperators_Fuzz
**Purpose:** Fuzz test multiple operators with random inputs.

**Operators Tested:**
- ClearBucketOperator
- BucketAdditionOperator
- CopyBucketOperator

**Parameters:**
- 5 iterations
- Random sizes: 10-100 elements per iteration

**Verification:**
- Each operator's invariants verified per iteration:
  - ClearBucket: All zeros
  - BucketAddition: Correct sum
  - CopyBucket: Exact match

---

## Test Utilities

### IsSorted
```cpp
template <typename T>
bool IsSorted(const Vector<T>& data);
```
**Purpose:** Verify that a vector is sorted in ascending order.

**Returns:** `true` if `data[i] <= data[i+1]` for all i, `false` otherwise.

---

### PrintData
```cpp
template <typename T>
void PrintData(const Vector<T>& data, const char* name = "Data");
```
**Purpose:** Debug utility to print vector contents.

**Output:**
- Prints first 20 elements
- Appends "..." if more elements exist

---

## Running the Tests

### Compilation
Ensure the following files are compiled together:
- `RadixSort.h` - Operator declarations
- `RadixSort.cpp` - Operator implementations
- `RadixSortTest.cpp` - Test suite

### Execution
Run the compiled test executable. All tests execute automatically in sequence.

### Expected Output
```
========================================
  RADIX SORT OPERATOR TEST SUITE
========================================

[TEST 1] Basic uint32_t sorting with recordRemap=true
...
✓ PASSED: Data sorted correctly and remap is valid

...

========================================
  INDIVIDUAL OPERATOR UNIT TESTS
========================================

[TEST 15] ClearBucketOperator - Unit Test
...
✓ PASSED: ClearBucketOperator works correctly

...

========================================
  ALL TESTS PASSED! ✓
  Total: 25 test suites
  - 14 RadixSort integration tests
  - 11 Individual operator tests
========================================
```

---

## Adding New Tests

### Test Naming Convention
- Integration tests: `Test_<Feature>_<Variant>`
- Unit tests: `Test_<OperatorName>`

### Test Structure
```cpp
void Test_NewFeature() {
    std::cout << "\n[TEST XX] Description\n";
    
    // 1. Setup
    Vector<Type> data(...);
    
    // 2. Execute
    TaskHandle deps = Dispatch(...);
    deps.Wait();
    
    // 3. Verify
    assert(condition && "Error message");
    
    std::cout << "✓ PASSED: Description\n";
}
```

### Adding to main()
Add your test function call in the appropriate section of `main()`.

---

## Troubleshooting

### Common Issues

**Issue:** "Remap array size mismatch"
- **Cause:** `remapArray.Size() != dataArray.Size()` when `recordRemap=true`
- **Solution:** Always allocate remap array to match data array size

**Issue:** "Data not sorted after test"
- **Cause:** Buffer swap issue (odd number of passes)
- **Solution:** Verify `numPasses % 2` logic in RadixSort operator

**Issue:** "Bucket count mismatch in GatherOperator test"
- **Cause:** Incorrect bucket indexing
- **Solution:** Verify `threadId * 256 + bucketId` calculation

---

## Performance Expectations

### Typical Execution Times (Reference Hardware)
- 100 elements: < 10 ms
- 1,000 elements: < 50 ms
- 10,000 elements: < 500 ms

*Note: Times vary based on hardware and thread count.*

---

## Revision History

| Date | Version | Author | Changes |
|------|---------|--------|---------|
| 2026-02-01 | 1.0 | Documentation Team | Initial test documentation |

---

## References
- See `RadixSort.md` for operator implementation details
- See `RadixSortTest.cpp` for test source code
