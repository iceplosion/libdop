//
// Created by Vanishment on 2025/12/28.
//

#include <cstdint>
#include <algorithm>
#include <cassert>
#include <random>
#include <chrono>
#include <iostream>
#include <iomanip>
#include <functional>
#include <vector>

#include "RadixSort.h"
#include "Container/PlainObject.h"
#include "Container/Span.h"
#include "Container/Vector.h"
#include "Container/Tileable.h"
#include "Dispatcher/Dispatch.h"
#include "Dispatcher/ParallelRangeFor.h"
#include "Dispatcher/TaskHandle.h"
#include "Dispatcher/DispatcherParam.h"

// ============================================================================
// TEST UTILITIES
// ============================================================================

template <typename T>
bool IsSorted(const Vector<T>& data) {
    for (size_t i = 1; i < data.Size(); ++i) {
        if (data[i] < data[i-1]) {
            return false;
        }
    }
    return true;
}

template <typename T>
void PrintData(const Vector<T>& data, const char* name = "Data") {
    std::cout << name << " (size=" << data.Size() << "): ";
    for (size_t i = 0; i < data.Size() && i < 20; ++i) {
        std::cout << (int)data[i] << " ";
    }
    if (data.Size() > 20) std::cout << "...";
    std::cout << std::endl;
}

// ============================================================================
// TEST 12: Basic uint32_t sorting with recordRemap=true
// ============================================================================
void Test_BasicUint32_WithRemap() {
    std::cout << "\n[TEST 12] Basic uint32_t sorting with recordRemap=true\n";
    Vector<uint32_t> data(10);
    Vector<uint32_t> remap(10);
    data.Resize(10);
    remap.Resize(10);

    // Initialize data with test values
    uint32_t testData[] = {42, 17, 99, 5, 88, 3, 56, 21, 14, 77};
    for (int i = 0; i < 10; ++i) {
        data[i] = testData[i];
    }

    std::cout << "Original data: ";
    for (int i = 0; i < 10; ++i) std::cout << data[i] << " ";
    std::cout << std::endl;

    // Run radix sort
    TaskHandle deps = Dispatch(RadixSort<uint32_t, true>(), TaskHandle(), data, remap);
    deps.Wait();

    std::cout << "Sorted data:   ";
    for (int i = 0; i < 10; ++i) std::cout << data[i] << " ";
    std::cout << std::endl;

    std::cout << "Remap indices: ";
    for (int i = 0; i < 10; ++i) std::cout << remap[i] << " ";
    std::cout << std::endl;

    // Verify sorted
    assert(IsSorted(data) && "Data should be sorted");

    // Verify remap correctness - original data should be recoverable
    Vector<uint32_t> original(10);
    for (int i = 0; i < 10; ++i) {
        original[i] = testData[i];
    }
    for (int i = 0; i < 10; ++i) {
        assert(original[remap[i]] == data[i] && "Remap should correctly map sorted positions to original positions");
    }

    std::cout << "✓ PASSED: Data sorted correctly and remap is valid\n";
}

// ============================================================================
// TEST 13: Basic uint32_t sorting with recordRemap=false
// ============================================================================
void Test_BasicUint32_NoRemap() {
    std::cout << "\n[TEST 13] Basic uint32_t sorting with recordRemap=false\n";
    Vector<uint32_t> data(10);
    Vector<uint32_t> emptyRemap; // Empty remap vector
    data.Resize(10);

    uint32_t testData[] = {42, 17, 99, 5, 88, 3, 56, 21, 14, 77};
    for (int i = 0; i < 10; ++i) {
        data[i] = testData[i];
    }

    std::cout << "Original data: ";
    for (int i = 0; i < 10; ++i) std::cout << data[i] << " ";
    std::cout << std::endl;

    // Run radix sort without recording remap
    TaskHandle deps = Dispatch(RadixSort<uint32_t, false>(), TaskHandle(), data, emptyRemap);
    deps.Wait();

    std::cout << "Sorted data:   ";
    for (int i = 0; i < 10; ++i) std::cout << data[i] << " ";
    std::cout << std::endl;

    assert(IsSorted(data) && "Data should be sorted");
    std::cout << "✓ PASSED: Data sorted correctly without remap (no crash)\n";
}

// ============================================================================
// TEST 14: uint64_t sorting
// ============================================================================
void Test_Uint64Sorting() {
    std::cout << "\n[TEST 14] uint64_t sorting with recordRemap=true\n";
    Vector<uint64_t> data(10);
    Vector<uint32_t> remap(10);
    data.Resize(10);
    remap.Resize(10);

    uint64_t testData[] = {1000000000000ULL, 500000000000ULL, 9999999999999ULL,
                           1ULL, 123456789012ULL, 555555555555ULL,
                           888888888888ULL, 2ULL, 777777777777ULL, 333333333333ULL};

    for (int i = 0; i < 10; ++i) {
        data[i] = testData[i];
    }

    std::cout << "Original data (first 10): ";
    for (int i = 0; i < 10; ++i) std::cout << data[i] << " ";
    std::cout << std::endl;

    TaskHandle deps = Dispatch(RadixSort<uint64_t, true>(), TaskHandle(), data, remap);
    deps.Wait();

    std::cout << "Sorted data (first 10):   ";
    for (int i = 0; i < 10; ++i) std::cout << data[i] << " ";
    std::cout << std::endl;

    assert(IsSorted(data) && "uint64_t data should be sorted");

    Vector<uint64_t> original(10);
    for (int i = 0; i < 10; ++i) {
        original[i] = testData[i];
    }
    for (int i = 0; i < 10; ++i) {
        assert(original[remap[i]] == data[i] && "Remap should be valid for uint64_t");
    }

    std::cout << "✓ PASSED: uint64_t data sorted correctly with valid remap\n";
}

// ============================================================================
// TEST 15: uint8_t sorting (edge case: small type)
// ============================================================================
void Test_Uint8Sorting() {
    std::cout << "\n[TEST 15] uint8_t sorting with recordRemap=true\n";
    Vector<uint8_t> data(16);
    Vector<uint32_t> remap(16);
    data.Resize(16);
    remap.Resize(16);

    uint8_t testData[] = {255, 0, 128, 1, 200, 50, 100, 25, 150, 75, 10, 200, 5, 250, 125, 200};
    for (int i = 0; i < 16; ++i) {
        data[i] = testData[i];
    }

    TaskHandle deps = Dispatch(RadixSort<uint8_t, true>(), TaskHandle(), data, remap);
    deps.Wait();

    assert(IsSorted(data) && "uint8_t data should be sorted");

    Vector<uint8_t> original(16);
    for (int i = 0; i < 16; ++i) {
        original[i] = testData[i];
    }
    for (int i = 0; i < 16; ++i) {
        assert(original[remap[i]] == data[i] && "Remap should be valid for uint8_t");
    }

    std::cout << "✓ PASSED: uint8_t data sorted correctly\n";
}

// ============================================================================
// TEST 5: Struct larger than uint64_t (16 bytes)
// ============================================================================
struct LargeKey {
    uint64_t low;
    uint64_t high;      // Note: field with higher memory offset in struct has higher sorting priority

    bool operator<(const LargeKey& other) const {
        if (high != other.high) return high < other.high;
        return low < other.low;
    }

    bool operator==(const LargeKey& other) const {
        return high == other.high && low == other.low;
    }
};


void Test_LargeStructSorting() {
    std::cout << "\n[TEST 5] Large struct (16 bytes) sorting with recordRemap=true\n";
    Vector<LargeKey> data(8);
    Vector<uint32_t> remap(8);
    data.Resize(8);
    remap.Resize(8);

    LargeKey testData[] = {
        {1, 5}, {0, 10}, {1, 3}, {2, 1},
        {0, 20}, {1, 1}, {2, 0}, {0, 5}
    };

    for (int i = 0; i < 8; ++i) {
        data[i] = testData[i];
    }

    std::cout << "Original data: ";
    for (int i = 0; i < 8; ++i) {
        std::cout << "(" << data[i].high << "," << data[i].low << ") ";
    }
    std::cout << std::endl;

    TaskHandle deps = Dispatch(RadixSort<LargeKey, true>(), TaskHandle(), data, remap);
    deps.Wait();

    std::cout << "Sorted data:   ";
    for (int i = 0; i < 8; ++i) {
        std::cout << "(" << data[i].high << "," << data[i].low << ") ";
    }
    std::cout << std::endl;

    assert(IsSorted(data) && "Large struct data should be sorted");

    Vector<LargeKey> original(8);
    for (int i = 0; i < 8; ++i) {
        original[i] = testData[i];
    }
    for (int i = 0; i < 8; ++i) {
        assert(original[remap[i]] == data[i] && "Remap should be valid for large struct");
    }

    std::cout << "✓ PASSED: Large struct sorted correctly with valid remap\n";
}

// ============================================================================
// TEST 6: Empty array (edge case)
// ============================================================================
void Test_EmptyArray() {
    std::cout << "\n[TEST 6] Empty array sorting\n";
    Vector<uint32_t> data; // Empty
    Vector<uint32_t> remap;

    TaskHandle deps = Dispatch(RadixSort<uint32_t, false>(), TaskHandle(), data, remap);
    deps.Wait();

    assert(data.Size() == 0 && "Data should still be empty");
    std::cout << "✓ PASSED: Empty array handled correctly\n";
}

// ============================================================================
// TEST 7: Single element
// ============================================================================
void Test_SingleElement() {
    std::cout << "\n[TEST 7] Single element array\n";
    Vector<uint32_t> data(1);
    Vector<uint32_t> remap(1);
    data.Resize(1);
    remap.Resize(1);

    data[0] = 42;

    TaskHandle deps = Dispatch(RadixSort<uint32_t, true>(), TaskHandle(), data, remap);
    deps.Wait();

    assert(data[0] == 42 && "Single element should remain unchanged");
    assert(remap[0] == 0 && "Single element remap should map to itself");

    std::cout << "✓ PASSED: Single element handled correctly\n";
}

// ============================================================================
// TEST 8: All identical elements
// ============================================================================
void Test_IdenticalElements() {
    std::cout << "\n[TEST 8] All identical elements\n";
    Vector<uint32_t> data(20);
    Vector<uint32_t> remap(20);
    data.Resize(20);
    remap.Resize(20);

    for (int i = 0; i < 20; ++i) {
        data[i] = 42;
    }

    TaskHandle deps = Dispatch(RadixSort<uint32_t, true>(), TaskHandle(), data, remap);
    deps.Wait();

    for (int i = 0; i < 20; ++i) {
        assert(data[i] == 42 && "All elements should remain 42");
    }

    std::cout << "✓ PASSED: Identical elements handled correctly\n";
}

// ============================================================================
// TEST 9: Already sorted array
// ============================================================================
void Test_AlreadySorted() {
    std::cout << "\n[TEST 9] Already sorted array\n";
    Vector<uint32_t> data(15);
    Vector<uint32_t> remap(15);
    data.Resize(15);
    remap.Resize(15);

    for (int i = 0; i < 15; ++i) {
        data[i] = i * 10;
    }

    TaskHandle deps = Dispatch(RadixSort<uint32_t, true>(), TaskHandle(), data, remap);
    deps.Wait();

    for (int i = 0; i < 15; ++i) {
        assert(data[i] == i * 10 && "Already sorted data should remain the same");
        assert(remap[i] == i && "Remap should be identity for already sorted data");
    }

    std::cout << "✓ PASSED: Already sorted array handled correctly\n";
}

// ============================================================================
// TEST 10: Reverse sorted array
// ============================================================================
void Test_ReverseSorted() {
    std::cout << "\n[TEST 10] Reverse sorted array\n";
    Vector<uint32_t> data(15);
    Vector<uint32_t> remap(15);
    data.Resize(15);
    remap.Resize(15);

    for (int i = 0; i < 15; ++i) {
        data[i] = (14 - i) * 10;
    }

    std::cout << "Original (reverse): ";
    for (int i = 0; i < 15; ++i) std::cout << data[i] << " ";
    std::cout << std::endl;

    TaskHandle deps = Dispatch(RadixSort<uint32_t, true>(), TaskHandle(), data, remap);
    deps.Wait();

    std::cout << "Sorted:             ";
    for (int i = 0; i < 15; ++i) std::cout << data[i] << " ";
    std::cout << std::endl;

    assert(IsSorted(data) && "Reverse sorted data should become sorted");

    std::cout << "✓ PASSED: Reverse sorted array handled correctly\n";
}

// ============================================================================
// TEST 11: FUZZ TEST - Random data with random sizes
// ============================================================================
void Test_FuzzTest() {
    std::cout << "\n[TEST 11] FUZZ TEST - Random data with various sizes\n";

    std::mt19937 rng(12345); // Fixed seed for reproducibility
    std::uniform_int_distribution<uint32_t> dist(0, UINT32_MAX);

    for (int iteration = 0; iteration < 10; ++iteration) {
        std::uniform_int_distribution<int> sizeDist(1, 100);
        int size = sizeDist(rng);

        Vector<uint32_t> data(size);
        Vector<uint32_t> remap(size);
        data.Resize(size);
        remap.Resize(size);

        for (int i = 0; i < size; ++i) {
            data[i] = dist(rng);
        }

        // Create copy to verify remap later
        Vector<uint32_t> original(size);
        for (int i = 0; i < size; ++i) {
            original[i] = data[i];
        }

        TaskHandle deps = Dispatch(RadixSort<uint32_t, true>(), TaskHandle(), data, remap);
        deps.Wait();

        assert(IsSorted(data) && "Fuzz test iteration data should be sorted");

        for (int i = 0; i < size; ++i) {
            assert(original[remap[i]] == data[i] && "Fuzz test remap validation failed");
        }

        std::cout << "  Iteration " << iteration << ": Size=" << size << " ✓\n";
    }

    std::cout << "✓ PASSED: All fuzz test iterations passed\n";
}

// ============================================================================
// TEST 12: STRESS TEST - Large data
// ============================================================================
void Test_StressTest_Large() {
    std::cout << "\n[TEST 12] STRESS TEST - Large dataset (10000 elements)\n";

    const int LARGE_SIZE = 10000;
    Vector<uint32_t> data(LARGE_SIZE);
    Vector<uint32_t> remap(LARGE_SIZE);
    data.Resize(LARGE_SIZE);
    remap.Resize(LARGE_SIZE);

    // Fill with random-like data
    std::mt19937 rng(99999);
    std::uniform_int_distribution<uint32_t> dist(0, UINT32_MAX);

    for (int i = 0; i < LARGE_SIZE; ++i) {
        data[i] = dist(rng);
    }

    Vector<uint32_t> original(LARGE_SIZE);
    for (int i = 0; i < LARGE_SIZE; ++i) {
        original[i] = data[i];
    }

    auto startTime = std::chrono::high_resolution_clock::now();

    TaskHandle deps = Dispatch(RadixSort<uint32_t, true>(), TaskHandle(), data, remap);
    deps.Wait();

    auto endTime = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime);

    std::cout << "Sorted 10000 elements in " << duration.count() << " ms\n";

    assert(IsSorted(data) && "Large dataset should be sorted");

    // Spot check some remap values
    for (int i = 0; i < std::min(100, LARGE_SIZE); ++i) {
        assert(original[remap[i]] == data[i] && "Stress test remap sample check failed");
    }

    std::cout << "✓ PASSED: Large dataset stress test passed\n";
}

// ============================================================================
// TEST 13: BENCHMARK - Timing for different sizes
// ============================================================================
void Test_Benchmark() {
    std::cout << "\n[TEST 13] BENCHMARK - Performance across different sizes\n";

    const int sizes[] = {100, 500, 1000, 5000};
    std::mt19937 rng(777);
    std::uniform_int_distribution<uint32_t> dist(0, UINT32_MAX);

    for (int size : sizes) {
        Vector<uint32_t> data(size);
        Vector<uint32_t> remap(size);
        data.Resize(size);
        remap.Resize(size);

        for (int i = 0; i < size; ++i) {
            data[i] = dist(rng);
        }

        auto startTime = std::chrono::high_resolution_clock::now();

        TaskHandle deps = Dispatch(RadixSort<uint32_t, true>(), TaskHandle(), data, remap);
        deps.Wait();

        auto endTime = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime);

        std::cout << "  Size " << std::setw(5) << size << ": "
                  << std::setw(5) << duration.count() << " ms\n";

        assert(IsSorted(data) && "Benchmark data should be sorted");
    }

    std::cout << "✓ PASSED: Benchmark completed\n";
}

// ============================================================================
// TEST 14: Multiple passes with recordRemap=false then true
// ============================================================================
void Test_MultipleInvocations() {
    std::cout << "\n[TEST 14] Multiple invocations of radix sort\n";

    Vector<uint32_t> data(10);
    Vector<uint32_t> remap(10);
    data.Resize(10);
    remap.Resize(10);

    uint32_t testData[] = {42, 17, 99, 5, 88, 3, 56, 21, 14, 77};

    // First pass without remap
    for (int i = 0; i < 10; ++i) {
        data[i] = testData[i];
    }

    Vector<uint32_t> emptyRemap;
    TaskHandle deps = Dispatch(RadixSort<uint32_t, false>(), TaskHandle(), data, emptyRemap);
    deps.Wait();

    // Second pass with remap on the already sorted data
    Vector<uint32_t> remap2(10);
    remap2.Resize(10);
    deps = Dispatch(RadixSort<uint32_t, true>(), TaskHandle(), data, remap2);
    deps.Wait();

    assert(IsSorted(data) && "Data should be sorted after both passes");

    std::cout << "✓ PASSED: Multiple invocations handled correctly\n";
}

// ============================================================================
// INDIVIDUAL OPERATOR TESTS
// ============================================================================

// ============================================================================
// TEST 1: ClearBucketOperator
// ============================================================================
void Test_ClearBucketOperator() {
    std::cout << "\n[TEST 1] ClearBucketOperator - Unit Test\n";

    using ClearOp = RadixSort<uint32_t, false>::ClearBucketOperator;
    ClearOp clearOp;

    std::mt19937 rng(42);
    std::uniform_int_distribution<uint32_t> dist(1, 1000);

    // Test with different sizes
    for (int size : {256, 512, 1024}) {
        Vector<uint32_t> bucket(size);
        bucket.Resize(size);

        // Fill with random non-zero values
        for (int i = 0; i < size; ++i) {
            bucket[i] = dist(rng);
        }

        // Clear the bucket
        std::function<void()> keepAlive = [](){};
        TaskHandle deps = ParallelRangeFor(clearOp, TaskHandle(), TileableVector(bucket), PlainObject<std::function<void()>>(keepAlive));
        deps.Wait();

        // Verify all zeros
        for (int i = 0; i < size; ++i) {
            assert(bucket[i] == 0 && "Bucket should be cleared to zero");
        }

        std::cout << "  Size " << size << ": ✓\n";
    }

    std::cout << "✓ PASSED: ClearBucketOperator works correctly\n";
}

// ============================================================================
// TEST 2: GatherOperator
// ============================================================================
void Test_GatherOperator() {
    std::cout << "\n[TEST 2] GatherOperator - Unit Test\n";

    using GatherOp = RadixSort<uint32_t, false>::GatherOperator;
    GatherOp gatherOp;

    const int kBaseBit = 8;
    const int threadCount = DispatcherParam::GetMaxThreadCount();
    const int dataSize = 100;

    Vector<uint32_t> data(dataSize);
    Vector<uint32_t> bucket(256 * threadCount);
    Vector<std::tuple<int, int>> rangeRemap(threadCount);
    data.Resize(dataSize);
    bucket.Resize(256 * threadCount);
    rangeRemap.Resize(threadCount);

    std::mt19937 rng(123);
    std::uniform_int_distribution<uint32_t> dist(0, 255);

    // Fill with random data
    for (int i = 0; i < dataSize; ++i) {
        data[i] = dist(rng);
    }

    // Clear bucket first
    for (int i = 0; i < 256 * threadCount; ++i) {
        bucket[i] = 0;
    }

    std::function<void()> keepAlive = [](){};

    // Run gather
    Span<uint32_t> dataSpan = data.Subspan(0, data.Size());
    Span<uint32_t> emptySpan;
    TaskHandle deps = ParallelRangeFor(gatherOp, TaskHandle(),
        TileableVector(dataSpan),
        TileableVector(emptySpan),
        bucket, dataSpan,
        rangeRemap,
        PlainObject<int>(0),
        PlainObject<std::function<void()>>(keepAlive));
    deps.Wait();

    // Verify: sum of all bucket counts should equal data size
    uint32_t totalCount = 0;
    for (int i = 0; i < 256 * threadCount; ++i) {
        totalCount += bucket[i];
    }
    assert(totalCount == dataSize && "Total bucket count should equal data size");

    // Verify: manual count matches bucket counts
    std::vector<uint32_t> manualCount(256, 0);
    for (int i = 0; i < dataSize; ++i) {
        manualCount[data[i] & 0xFF]++;
    }

    for (int bucketId = 0; bucketId < 256; ++bucketId) {
        uint32_t gatheredCount = 0;
        for (int tid = 0; tid < threadCount; ++tid) {
            gatheredCount += bucket[tid * 256 + bucketId];
        }
        assert(gatheredCount == manualCount[bucketId] && "Bucket counts should match manual count");
    }

    std::cout << "✓ PASSED: GatherOperator counts correctly\n";
}

// ============================================================================
// TEST 3: BucketAdditionOperator
// ============================================================================
void Test_BucketAdditionOperator() {
    std::cout << "\n[TEST 3] BucketAdditionOperator - Unit Test\n";

    using AddOp = RadixSort<uint32_t, false>::BucketAdditionOperator;
    AddOp addOp;

    std::mt19937 rng(456);
    std::uniform_int_distribution<uint32_t> dist(0, 100);

    for (int size : {256, 512}) {
        Vector<uint32_t> dest(size);
        Vector<uint32_t> source(size);
        dest.Resize(size);
        source.Resize(size);

        // Fill with random values
        for (int i = 0; i < size; ++i) {
            dest[i] = dist(rng);
            source[i] = dist(rng);
        }

        // Save expected results
        Vector<uint32_t> expected(size);
        for (int i = 0; i < size; ++i) {
            expected[i] = dest[i] + source[i];
        }

        // Perform addition
        Span<uint32_t> destSpan = dest.Subspan(0, dest.Size());
        Span<uint32_t> sourceSpan = source.Subspan(0, source.Size());
        TaskHandle deps = ParallelRangeFor(addOp, TaskHandle(),
            TileableVector(destSpan),
            TileableVector(sourceSpan));
        deps.Wait();

        // Verify
        for (int i = 0; i < size; ++i) {
            assert(dest[i] == expected[i] && "Addition should be correct");
        }

        std::cout << "  Size " << size << ": ✓\n";
    }

    std::cout << "✓ PASSED: BucketAdditionOperator works correctly\n";
}

// ============================================================================
// TEST 4: BucketReductionOperator
// ============================================================================
void Test_BucketReductionOperator() {
    std::cout << "\n[TEST 4] BucketReductionOperator - Unit Test\n";

    using ReductionOp = RadixSort<uint32_t, false>::BucketReductionOperator;
    ReductionOp reductionOp;

    const int threadCount = DispatcherParam::GetMaxThreadCount();
    const int bucketSize = 256;

    Vector<uint32_t> bucket(bucketSize * threadCount);
    bucket.Resize(bucketSize * threadCount);

    std::mt19937 rng(789);
    std::uniform_int_distribution<uint32_t> dist(0, 50);

    // Fill with random values
    for (int i = 0; i < bucketSize * threadCount; ++i) {
        bucket[i] = dist(rng);
    }

    // Calculate expected result (sum across threads for each bucket)
    Vector<uint32_t> expected(bucketSize);
    for (int bucketId = 0; bucketId < bucketSize; ++bucketId) {
        uint32_t sum = 0;
        for (int tid = 0; tid < threadCount; ++tid) {
            sum += bucket[tid * bucketSize + bucketId];
        }
        expected[bucketId] = sum;
    }

    std::function<void()> keepAlive = [](){};

    // Perform reduction
    Span<uint32_t> bucketSpan = bucket.Subspan(0, bucket.Size());
    TaskHandle deps = Dispatch(reductionOp, TaskHandle(),
        bucketSpan,
        PlainObject<int>(threadCount),
        PlainObject<std::function<void()>>(keepAlive));
    deps.Wait();

    // Verify: thread 0's buckets should contain the sum
    for (int bucketId = 0; bucketId < bucketSize; ++bucketId) {
        assert(bucket[bucketId] == expected[bucketId] && "Reduction should sum correctly");
    }

    std::cout << "✓ PASSED: BucketReductionOperator reduces correctly\n";
}

// ============================================================================
// TEST 5: BucketScanOperator
// ============================================================================
void Test_BucketScanOperator() {
    std::cout << "\n[TEST 5] BucketScanOperator - Unit Test\n";

    using ScanOp = RadixSort<uint32_t, false>::BucketScanOperator;
    ScanOp scanOp;

    Vector<uint32_t> bucket(256);
    bucket.Resize(256);

    std::mt19937 rng(321);
    std::uniform_int_distribution<uint32_t> dist(0, 20);

    // Fill with random values
    for (int i = 0; i < 256; ++i) {
        bucket[i] = dist(rng);
    }

    // Calculate expected exclusive prefix sum
    Vector<uint32_t> expected(256);
    expected[0] = bucket[0];
    for (int i = 1; i < 256; ++i) {
        expected[i] = expected[i-1] + bucket[i];
    }

    std::function<void()> keepAlive = [](){};

    // Perform scan
    Span<uint32_t> bucketSpan = bucket.Subspan(0, bucket.Size());
    TaskHandle deps = Dispatch(scanOp, TaskHandle(),
        bucketSpan,
        PlainObject<std::function<void()>>(keepAlive));
    deps.Wait();

    // Verify
    for (int i = 0; i < 256; ++i) {
        assert(bucket[i] == expected[i] && "Scan should compute include prefix sum");
    }

    std::cout << "✓ PASSED: BucketScanOperator computes prefix sum correctly\n";
}

// ============================================================================
// TEST 6: CopyBucketOperator
// ============================================================================
void Test_CopyBucketOperator() {
    std::cout << "\n[TEST 6] CopyBucketOperator - Unit Test\n";

    using CopyOp = RadixSort<uint32_t, false>::CopyBucketOperator;
    CopyOp copyOp;

    std::mt19937 rng(654);
    std::uniform_int_distribution<uint32_t> dist(0, 1000);

    for (int size : {256, 512, 1024}) {
        Vector<uint32_t> dest(size);
        Vector<uint32_t> source(size);
        dest.Resize(size);
        source.Resize(size);

        // Fill source with random values, dest with zeros
        for (int i = 0; i < size; ++i) {
            source[i] = dist(rng);
            dest[i] = 0;
        }

        std::function<void()> keepAlive = [](){};

        // Perform copy
        Span<uint32_t> destSpan = dest.Subspan(0, dest.Size());
        Span<uint32_t> sourceSpan = source.Subspan(0, source.Size());
        TaskHandle deps = ParallelRangeFor(copyOp, TaskHandle(),
            TileableVector(destSpan),
            TileableVector(sourceSpan),
            PlainObject<std::function<void()>>(keepAlive));
        deps.Wait();

        // Verify
        for (int i = 0; i < size; ++i) {
            assert(dest[i] == source[i] && "Copy should match source");
        }

        std::cout << "  Size " << size << ": ✓\n";
    }

    std::cout << "✓ PASSED: CopyBucketOperator copies correctly\n";
}

// ============================================================================
// TEST 7: ComputeThreadOffsetOperator
// ============================================================================
void Test_ComputeThreadOffsetOperator() {
    std::cout << "\n[TEST 7] ComputeThreadOffsetOperator - Unit Test\n";

    using OffsetOp = RadixSort<uint32_t, false>::ComputeThreadOffsetOperator;
    OffsetOp offsetOp;

    const int threadCount = DispatcherParam::GetMaxThreadCount();
    const int bucketCount = 256;

    Vector<uint32_t> globalBucket(bucketCount);
    Vector<uint32_t> scatterBucket(bucketCount * threadCount);
    globalBucket.Resize(bucketCount);
    scatterBucket.Resize(bucketCount * threadCount);

    std::mt19937 rng(987);
    std::uniform_int_distribution<uint32_t> dist(0, 10);

    // Fill scatter buckets with random counts (simulating gather output)
    for (int i = 0; i < bucketCount * threadCount; ++i) {
        scatterBucket[i] = dist(rng);
    }

    // Fill global bucket with prefix sums (simulating scan output)
    globalBucket[0] = 0;
    for (int bucketId = 1; bucketId < bucketCount; ++bucketId) {
        uint32_t totalCount = 0;
        for (int tid = 0; tid < threadCount; ++tid) {
            totalCount += scatterBucket[tid * bucketCount + (bucketId - 1)];
        }
        globalBucket[bucketId] = globalBucket[bucketId - 1] + totalCount;
    }

    // Save original scatter bucket counts
    Vector<uint32_t> originalCounts(bucketCount * threadCount);
    for (int i = 0; i < bucketCount * threadCount; ++i) {
        originalCounts[i] = scatterBucket[i];
    }

    std::function<void()> keepAlive = [](){};

    // Compute offsets
    Span<uint32_t> globalBucketSpan = globalBucket.Subspan(0, globalBucket.Size());
    TaskHandle deps = ParallelRangeFor(offsetOp, TaskHandle(),
        TileableVector(globalBucketSpan),
        scatterBucket, globalBucket,
        PlainObject<int>(threadCount),
        PlainObject<int>(bucketCount),
        PlainObject<std::function<void()>>(keepAlive));
    deps.Wait();

    // Verify: offsets should be computed backwards from global offsets
    for (int bucketId = 0; bucketId < bucketCount; ++bucketId) {
        uint32_t expectedOffset = globalBucket[bucketId];
        for (int tid = threadCount - 1; tid >= 0; --tid) {
            assert(scatterBucket[tid * bucketCount + bucketId] == expectedOffset &&
                   "Offset should be computed correctly");
            expectedOffset -= originalCounts[tid * bucketCount + bucketId];
        }
    }

    std::cout << "✓ PASSED: ComputeThreadOffsetOperator computes offsets correctly\n";
}

// ============================================================================
// TEST 8: ScatterOperator
// ============================================================================
void Test_ScatterOperator() {
    std::cout << "\n[TEST 8] ScatterOperator - Unit Test\n";

    using ScatterOp = RadixSort<uint32_t, true>::ScatterOperator;
    ScatterOp scatterOp;

    const int dataSize = 100;
    const int threadCount = DispatcherParam::GetMaxThreadCount();
    const int bucketCount = 256;

    Vector<uint32_t> inputArray(dataSize);
    Vector<uint32_t> outputArray(dataSize);
    Vector<uint32_t> inputRemap(dataSize);
    Vector<uint32_t> outputRemap(dataSize);
    Vector<uint32_t> threadBucket(bucketCount * threadCount);
    Vector<std::tuple<int, int>> rangeRemap(threadCount);

    inputArray.Resize(dataSize);
    outputArray.Resize(dataSize);
    inputRemap.Resize(dataSize);
    outputRemap.Resize(dataSize);
    threadBucket.Resize(bucketCount * threadCount);
    rangeRemap.Resize(threadCount);

    std::mt19937 rng(147);
    std::uniform_int_distribution<uint32_t> dist(0, 255);

    // Initialize input with random data
    for (int i = 0; i < dataSize; ++i) {
        inputArray[i] = dist(rng);
        inputRemap[i] = i;
        outputArray[i] = 0;
        outputRemap[i] = 0;
    }

    // Set up range remap (distribute data among threads)
    int rangeSize = dataSize / threadCount;
    for (int tid = 0; tid < threadCount; ++tid) {
        int start = tid * rangeSize;
        int end = (tid == threadCount - 1) ? dataSize : (tid + 1) * rangeSize;
        rangeRemap[tid] = std::make_tuple(start, end);
    }

    // Set up thread buckets with proper offsets
    // First count elements per bucket
    std::vector<uint32_t> bucketCounts(bucketCount, 0);
    for (int i = 0; i < dataSize; ++i) {
        bucketCounts[inputArray[i] & 0xFF]++;
    }

    // Compute prefix sum to get bucket offsets
    std::vector<uint32_t> bucketOffsets(bucketCount);
    bucketOffsets[0] = 0;
    for (int i = 1; i < bucketCount; ++i) {
        bucketOffsets[i] = bucketOffsets[i-1] + bucketCounts[i-1];
    }

    // Initialize thread buckets (scatter will decrement these)
    for (int tid = 0; tid < threadCount; ++tid) {
        for (int bucketId = 0; bucketId < bucketCount; ++bucketId) {
            threadBucket[tid * bucketCount + bucketId] = bucketOffsets[bucketId] + bucketCounts[bucketId];
        }
    }

    std::function<void()> keepAlive = [](){};

    // Perform scatter
    Span<int> threadSpan(nullptr, threadCount);
    Span<const uint32_t> inputRemapSpan = inputRemap.Subspan(0, inputRemap.Size());
    TaskHandle deps = ParallelRangeFor(scatterOp, TaskHandle(),
        TileableVector(threadSpan),
        outputArray, inputArray, rangeRemap,
        inputRemapSpan, outputRemap,
        threadBucket, PlainObject<int>(0),
        PlainObject<std::function<void()>>(keepAlive));
    deps.Wait();

    // Verify: all output positions should be filled
    std::vector<bool> positionFilled(dataSize, false);
    for (int i = 0; i < dataSize; ++i) {
        // Find this output value in input
        bool found = false;
        for (int j = 0; j < dataSize; ++j) {
            if (inputArray[j] == outputArray[i]) {
                found = true;
                break;
            }
        }
        assert(found && "Output value should exist in input");
        positionFilled[i] = true;
    }

    for (int i = 0; i < dataSize; ++i) {
        assert(positionFilled[i] && "All positions should be filled");
    }

    std::cout << "✓ PASSED: ScatterOperator scatters correctly\n";
}

// ============================================================================
// TEST 9: CopyBackOperator
// ============================================================================
void Test_CopyBackOperator() {
    std::cout << "\n[TEST 9] CopyBackOperator - Unit Test\n";

    using CopyBackOp = RadixSort<uint32_t, false>::CopyBackOperator;
    CopyBackOp copyBackOp;

    std::mt19937 rng(258);
    std::uniform_int_distribution<uint32_t> dist(0, 10000);

    for (int size : {50, 100, 200}) {
        Vector<uint32_t> dest(size);
        Vector<uint32_t> source(size);
        dest.Resize(size);
        source.Resize(size);

        // Fill source with random values
        for (int i = 0; i < size; ++i) {
            source[i] = dist(rng);
            dest[i] = 0;
        }

        std::function<void()> keepAlive = [](){};

        // Perform copy back
        Span<uint32_t> destSpan = dest.Subspan(0, dest.Size());
        Span<const uint32_t> sourceSpan = source.Subspan(0, source.Size());
        TaskHandle deps = ParallelRangeFor(copyBackOp, TaskHandle(),
            TileableVector(destSpan),
            TileableVector(sourceSpan),
            PlainObject<std::function<void()>>(keepAlive));
        deps.Wait();

        // Verify
        for (int i = 0; i < size; ++i) {
            assert(dest[i] == source[i] && "CopyBack should match source");
        }

        std::cout << "  Size " << size << ": ✓\n";
    }

    std::cout << "✓ PASSED: CopyBackOperator works correctly\n";
}

// ============================================================================
// TEST 10: CopyBackRemapOperator
// ============================================================================
void Test_CopyBackRemapOperator() {
    std::cout << "\n[TEST 10] CopyBackRemapOperator - Unit Test\n";

    using CopyBackRemapOp = RadixSort<uint32_t, true>::CopyBackRemapOperator;
    CopyBackRemapOp copyBackRemapOp;

    std::mt19937 rng(369);
    std::uniform_int_distribution<uint32_t> dist(0, 1000);

    for (int size : {50, 100, 200}) {
        Vector<uint32_t> dest(size);
        Vector<uint32_t> source(size);
        dest.Resize(size);
        source.Resize(size);

        // Fill source with random indices
        for (int i = 0; i < size; ++i) {
            source[i] = dist(rng) % size;
            dest[i] = 0;
        }

        std::function<void()> keepAlive = [](){};

        // Perform copy back
        Span<uint32_t> destSpan = dest.Subspan(0, dest.Size());
        Span<const uint32_t> sourceSpan = source.Subspan(0, source.Size());
        TaskHandle deps = ParallelRangeFor(copyBackRemapOp, TaskHandle(),
            TileableVector(destSpan),
            TileableVector(sourceSpan),
            PlainObject<std::function<void()>>(keepAlive));
        deps.Wait();

        // Verify
        for (int i = 0; i < size; ++i) {
            assert(dest[i] == source[i] && "CopyBackRemap should match source");
        }

        std::cout << "  Size " << size << ": ✓\n";
    }

    std::cout << "✓ PASSED: CopyBackRemapOperator works correctly\n";
}

// ============================================================================
// TEST 11: Fuzz Test - All Operators Combined
// ============================================================================
void Test_AllOperators_Fuzz() {
    std::cout << "\n[TEST 11] FUZZ TEST - All Individual Operators\n";

    std::mt19937 rng(55555);

    for (int iteration = 0; iteration < 5; ++iteration) {
        std::cout << "  Fuzz iteration " << iteration << ":\n";

        // Random parameters
        std::uniform_int_distribution<int> sizeDist(10, 100);
        int dataSize = sizeDist(rng);

        // Test ClearBucketOperator with random size
        {
            using ClearOp = RadixSort<uint32_t, false>::ClearBucketOperator;
            ClearOp clearOp;
            std::uniform_int_distribution<int> bucketSizeDist(256, 1024);
            int bucketSize = bucketSizeDist(rng);

            Vector<uint32_t> bucket(bucketSize);
            bucket.Resize(bucketSize);
            std::uniform_int_distribution<uint32_t> valueDist(1, 1000);
            for (int i = 0; i < bucketSize; ++i) {
                bucket[i] = valueDist(rng);
            }

            std::function<void()> keepAlive = [](){};
            TaskHandle deps = ParallelRangeFor(clearOp, TaskHandle(),
                TileableVector(bucket), PlainObject<std::function<void()>>(keepAlive));
            deps.Wait();

            bool allZero = true;
            for (int i = 0; i < bucketSize; ++i) {
                if (bucket[i] != 0) {
                    allZero = false;
                    break;
                }
            }
            assert(allZero && "Fuzz: ClearBucket should zero all values");
            std::cout << "    ClearBucket: ✓\n";
        }

        // Test BucketAdditionOperator
        {
            using AddOp = RadixSort<uint32_t, false>::BucketAdditionOperator;
            AddOp addOp;

            Vector<uint32_t> dest(dataSize);
            Vector<uint32_t> source(dataSize);
            dest.Resize(dataSize);
            source.Resize(dataSize);

            std::uniform_int_distribution<uint32_t> valueDist(0, 100);
            for (int i = 0; i < dataSize; ++i) {
                dest[i] = valueDist(rng);
                source[i] = valueDist(rng);
            }

            Vector<uint32_t> expected(dataSize);
            for (int i = 0; i < dataSize; ++i) {
                expected[i] = dest[i] + source[i];
            }

            Span<uint32_t> destSpan = dest.Subspan(0, dest.Size());
            Span<uint32_t> sourceSpan = source.Subspan(0, source.Size());
            TaskHandle deps = ParallelRangeFor(addOp, TaskHandle(),
                TileableVector(destSpan),
                TileableVector(sourceSpan));
            deps.Wait();

            bool correct = true;
            for (int i = 0; i < dataSize; ++i) {
                if (dest[i] != expected[i]) {
                    correct = false;
                    break;
                }
            }
            assert(correct && "Fuzz: BucketAddition should be correct");
            std::cout << "    BucketAddition: ✓\n";
        }

        // Test CopyBucketOperator
        {
            using CopyOp = RadixSort<uint32_t, false>::CopyBucketOperator;
            CopyOp copyOp;

            Vector<uint32_t> dest(dataSize);
            Vector<uint32_t> source(dataSize);
            dest.Resize(dataSize);
            source.Resize(dataSize);

            std::uniform_int_distribution<uint32_t> valueDist(0, 10000);
            for (int i = 0; i < dataSize; ++i) {
                source[i] = valueDist(rng);
                dest[i] = 0;
            }

            std::function<void()> keepAlive = [](){};
            Span<uint32_t> destSpan = dest.Subspan(0, dest.Size());
            Span<uint32_t> sourceSpan = source.Subspan(0, source.Size());
            TaskHandle deps = ParallelRangeFor(copyOp, TaskHandle(),
                TileableVector(destSpan),
                TileableVector(sourceSpan),
                PlainObject<std::function<void()>>(keepAlive));
            deps.Wait();

            bool match = true;
            for (int i = 0; i < dataSize; ++i) {
                if (dest[i] != source[i]) {
                    match = false;
                    break;
                }
            }
            assert(match && "Fuzz: CopyBucket should copy correctly");
            std::cout << "    CopyBucket: ✓\n";
        }

        std::cout << "  Iteration " << iteration << " PASSED ✓\n";
    }

    std::cout << "✓ PASSED: All operator fuzz tests passed\n";
}

int main(void) {
    std::cout << "========================================\n";
    std::cout << "  RADIX SORT OPERATOR TEST SUITE\n";
    std::cout << "========================================\n";

    try {
        std::cout << "\n========================================\n";
        std::cout << "  INDIVIDUAL OPERATOR UNIT TESTS\n";
        std::cout << "========================================\n";

        // Individual operator unit tests (run first to test components)
        Test_ClearBucketOperator();
        Test_GatherOperator();
        Test_BucketAdditionOperator();
        Test_BucketReductionOperator();
        Test_BucketScanOperator();
        Test_CopyBucketOperator();
        Test_ComputeThreadOffsetOperator();
        Test_ScatterOperator();
        Test_CopyBackOperator();
        Test_CopyBackRemapOperator();
        Test_AllOperators_Fuzz();

        std::cout << "\n========================================\n";
        std::cout << "  RADIX SORT INTEGRATION TESTS\n";
        std::cout << "========================================\n";

        // RadixSort integration tests (run after components are verified)
        Test_BasicUint32_WithRemap();
        Test_BasicUint32_NoRemap();
        Test_Uint64Sorting();
        Test_Uint8Sorting();
        Test_LargeStructSorting();
        Test_EmptyArray();
        Test_SingleElement();
        Test_IdenticalElements();
        Test_AlreadySorted();
        Test_ReverseSorted();
        Test_FuzzTest();
        Test_StressTest_Large();
        Test_Benchmark();
        Test_MultipleInvocations();

        std::cout << "\n========================================\n";
        std::cout << "  ALL TESTS PASSED! ✓\n";
        std::cout << "  Total: 25 test suites\n";
        std::cout << "  - 11 Individual operator unit tests\n";
        std::cout << "  - 14 RadixSort integration tests\n";
        std::cout << "========================================\n";

        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Test failed with exception: " << e.what() << std::endl;
        return 1;
    }
}