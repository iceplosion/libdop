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
#include <cstring>
#include <functional>

#include "Container/PlainObject.h"
#include "Container/Span.h"
#include "Container/Vector.h"
#include "Dispatcher/Dispatch.h"
#include "Dispatcher/ParallelRangeFor.h"
#include "Dispatcher/TaskHandle.h"
#include "Dispatcher/DispatcherParam.h"
#include "Dispatcher/Reduction.h"
#include "Dispatcher/Scan.h"
#include "Operator/IParallelRangeForOperator.h"
#include "Operator/ISimpleOperator.h"

template <typename TKey, bool recordRemap>
struct RadixSort : public IParallelRangeForOperator<RadixSort<TKey, recordRemap>> {
private:
    static constexpr uint32_t kBaseBit = 8;

    // key detector
    template<typename T>
    inline static uint64_t ExtractKey(const T &v, uint64_t bitOffset, uint64_t bitMask) {
        if constexpr (std::is_integral_v<T>) {
            return (static_cast<uint64_t>(v) >> bitOffset) & bitMask;
        } else {
            static_assert(std::is_trivially_copyable_v<T>, "Specialize ExtractKey for non-trivially-copyable types");
            uint64_t x = 0;
            std::size_t n = std::min(sizeof(x), sizeof(T));
            std::memcpy(&x, ((uint8_t*)&v) + bitOffset, n);
            return x & bitMask;
        }
    }
public:
    struct ClearBucketOperator : IParallelRangeForOperator<ClearBucketOperator> {
        TaskHandle operator()(Span<uint32_t> bucket, PlainObject<std::function<void()>>, int threadId, int taskId) {
            for (int i = 0; i < bucket.Size(); ++i) {
                bucket[i] = 0;
            }
            return TaskHandle();
        }
    };

    struct GatherOperator : IParallelRangeForOperator<GatherOperator> {
        TaskHandle operator()(Span<TKey> dataArray, Span<uint32_t> remapArray, Span<uint32_t> bucket,
            Span<TKey> globalDataArray,
            Span<std::tuple<int, int>> bucketToRangeRemap,
            PlainObject<int> pass,
            PlainObject<std::function<void()>>, int threadId, int taskId) {
            int rangeBegin = &dataArray[0] - &globalDataArray[0];
            bucketToRangeRemap[taskId] = std::make_tuple(rangeBegin, rangeBegin + dataArray.Size());
            uint32_t bitOffset = static_cast<uint32_t>(pass.value) * RadixSort::kBaseBit;
            uint32_t bitMask = (1 << RadixSort::kBaseBit) - 1;
            for (int i = 0; i < dataArray.Size(); ++i) {
                uint64_t key = ExtractKey(dataArray[i], bitOffset, bitMask);
                ++bucket[threadId * (1 << RadixSort::kBaseBit) + key];
            }
            return TaskHandle();
        }
    };

    struct BucketAdditionOperator : IParallelRangeForOperator<BucketAdditionOperator> {
        TaskHandle operator()(Span<uint32_t> dest, Span<uint32_t> source, int threadId, int taskId) {
            for (int index = 0; index < dest.Size(); ++index) {
                dest[index] += source[index];
            }
            return TaskHandle();
        }
    };

    struct BucketReductionOperator : ISimpleOperator<BucketReductionOperator> {
        struct Addition {
            uint32_t operator()(uint32_t a, uint32_t b) const {
                return a + b;
            }
        };

        TaskHandle operator()(Span<uint32_t> bucket, PlainObject<int> threadCount, PlainObject<std::function<void()>>) {
            TaskHandle deps = TaskHandle();
            for (int i = 1; i < threadCount.value; i <<= 1) {
                TaskHandle waveFrontDeps = TaskHandle();
                for (int threadId = 0; threadId < threadCount.value; threadId += i) {
                    if (threadId + i >= threadCount.value) {
                        continue;
                    }
                    waveFrontDeps = TaskHandle::Combine(
                        waveFrontDeps,
                        ParallelRangeFor(
                        BucketAdditionOperator(), deps,
                        TileableVector(bucket.Subspan(threadId * (1 << RadixSort::kBaseBit), (1 << RadixSort::kBaseBit))),
                        TileableVector(bucket.Subspan((threadId + i) * (1 << RadixSort::kBaseBit), (1 << RadixSort::kBaseBit))))
                    );
                }
                deps = waveFrontDeps;
            }
            return deps;
        }
    };

    struct BucketScanOperator : ISimpleOperator<BucketScanOperator> {
        struct Addition {
            uint32_t operator()(uint32_t a, uint32_t b) const {
                return a + b;
            }
        };
        TaskHandle operator()(Span<uint32_t> bucket, PlainObject<std::function<void()>>) {
            return ParallelScan(bucket.Subspan(0, (1 << RadixSort::kBaseBit)), bucket.Subspan(0, (1 << RadixSort::kBaseBit)), Addition(), TaskHandle());
        }
    };

    // Copy bucket counts from gather to scatter bucket array
    struct CopyBucketOperator : IParallelRangeForOperator<CopyBucketOperator> {
        TaskHandle operator()(Span<uint32_t> dest, Span<uint32_t> source,
            PlainObject<std::function<void()>>, int threadId, int taskId) {
            for (int i = 0; i < dest.Size(); ++i) {
                dest[i] = source[i];
            }
            return TaskHandle();
        }
    };

    // Copy data back from buffer to original array
    struct CopyBackOperator : IParallelRangeForOperator<CopyBackOperator> {
        TaskHandle operator()(Span<TKey> dest, Span<const TKey> source, PlainObject<std::function<void()>>, int threadId, int taskId) {
            for (int i = 0; i < dest.Size(); ++i) {
                dest[i] = source[i];
            }
            return TaskHandle();
        }
    };

    // Copy remap data back from buffer to original array
    struct CopyBackRemapOperator : IParallelRangeForOperator<CopyBackRemapOperator> {
        TaskHandle operator()(Span<uint32_t> dest, Span<const uint32_t> source, PlainObject<std::function<void()>>, int threadId, int taskId) {
            for (int i = 0; i < dest.Size(); ++i) {
                dest[i] = source[i];
            }
            return TaskHandle();
        }
    };

    // Compute per-thread bucket offsets for parallel scatter
    // This processes a range of buckets, and for each bucket, computes the starting
    // write offset for each thread
    struct ComputeThreadOffsetOperator : IParallelRangeForOperator<ComputeThreadOffsetOperator> {
        TaskHandle operator()(Span<uint32_t> bucket,
            Span<uint32_t> scatterBucket, Span<uint32_t> globalBucket,
            PlainObject<int> threadCount, PlainObject<int> bucketCount, PlainObject<std::function<void()>>,
            int threadId, int taskId) {
            // For each bucket in our range (n buckets)
            for (int i = 0; i < bucket.Size(); ++i) {
                int bucketId = i + ((uint32_t*)&bucket[0] - (uint32_t*)&globalBucket[0]);
                uint32_t currentOffset = globalBucket[bucketId];
                // For each thread, compute its starting offset for this bucket
                for (int tid = 0; tid < threadCount.value; ++tid) {
                    uint32_t count = scatterBucket[tid * (1 << RadixSort::kBaseBit) + bucketId];
                    scatterBucket[tid * (1 << RadixSort::kBaseBit) + bucketId] = currentOffset;
                    currentOffset -= count;
                }
            }
            return TaskHandle();
        }
    };

    struct ScatterOperator : IParallelRangeForOperator<ScatterOperator> {
        TaskHandle operator()(Span<int> thread, Span<TKey> outputArray,
            Span<TKey> inputArray,
            Span<std::tuple<int, int>> bucketToRangeRemap,
            Span<const uint32_t> inputRemap, Span<uint32_t> outputRemap,
            Span<uint32_t> threadBucket, PlainObject<int> pass,
            PlainObject<std::function<void()>>,
            int threadId, int taskId) {
            uint64_t bitOffset = static_cast<uint64_t>(pass.value) * RadixSort::kBaseBit;
            uint64_t bitMask = (1 << RadixSort::kBaseBit) - 1;
            auto [rangeBegin, rangeEnd] = bucketToRangeRemap[taskId];
            int bucketOffset = taskId * (1 << RadixSort::kBaseBit);
            // Each thread reads from its input range and writes to non-overlapping output positions
            for (int i = rangeBegin; i < rangeEnd; ++i) {
                uint64_t key = ExtractKey(inputArray[i], bitOffset, bitMask);
                uint32_t destIndex = --threadBucket[bucketOffset + key];
                outputArray[destIndex] = inputArray[i];
                if (recordRemap) {
                    outputRemap[destIndex] = inputRemap[i];
                }
            }
            return TaskHandle();
        }
    };

    TaskHandle operator()(Span<TKey> dataArray, Span<uint32_t> remapArray) {
        if (recordRemap) {
            if (remapArray.Size() != dataArray.Size()) {
                assert(false);
            }
            for (int i = 0; i < remapArray.Size(); ++i) {
                remapArray[i] = i;
            }
        }
        TaskHandle deps;
        ClearBucketOperator clearOp;
        GatherOperator gatherOp;
        BucketReductionOperator reductionOp;
        BucketScanOperator scanOp;
        CopyBucketOperator copyBucketOp;
        CopyBackOperator copyBackOp;
        CopyBackRemapOperator copyBackRemapOp;
        ComputeThreadOffsetOperator computeOffsetOp;
        ScatterOperator scatterOp;

        std::shared_ptr<Vector<TKey>> dataBuffer = std::make_shared<Vector<TKey>>(dataArray.Size());
        dataBuffer->Resize(dataArray.Size());
        std::shared_ptr<Vector<uint32_t>> remapBuffer;
        if (recordRemap) {
            remapBuffer = std::make_shared<Vector<uint32_t>>(remapArray.Size());
            remapBuffer->Resize(remapArray.Size());
        }

        std::shared_ptr<Vector<std::tuple<int, int>>> bucketToRangeRemap = std::make_shared<Vector<std::tuple<int, int>>>(DispatcherParam::GetMaxThreadCount());
        bucketToRangeRemap->Resize(DispatcherParam::GetMaxThreadCount());
        // Create double buffers for ping-pong scatter
        // Bucket arrays: need two sets for gather counts and scatter offsets
        std::shared_ptr<Vector<uint32_t>> gatherBuckets = std::make_shared<Vector<uint32_t>>((1 << kBaseBit) * DispatcherParam::GetMaxThreadCount());
        std::shared_ptr<Vector<uint32_t>> scatterBuckets = std::make_shared<Vector<uint32_t>>((1 << kBaseBit) * DispatcherParam::GetMaxThreadCount());
        gatherBuckets->Resize((1 << kBaseBit) * DispatcherParam::GetMaxThreadCount());
        scatterBuckets->Resize((1 << kBaseBit) * DispatcherParam::GetMaxThreadCount());

        // Pointers for ping-pong data
        Span<TKey> inputSpan = dataArray;
        Span<TKey> outputSpan = dataBuffer->Subspan(0, dataBuffer->Size());
        Span<uint32_t> inputRemapSpan = remapArray;
        Span<uint32_t> outputRemapSpan = recordRemap ? remapBuffer->Subspan(0, remapBuffer->Size()) : Span<uint32_t>();

        int sizeOfTKey = sizeof(TKey);
        std::function<void()> keepAlive = [gatherBuckets, scatterBuckets, dataBuffer, remapBuffer, bucketToRangeRemap](){};

        for (int pass = 0; pass < sizeOfTKey; pass += kBaseBit) {
            // Step 1: Clear gather buckets
            deps = ParallelRangeFor(clearOp, deps, TileableVector(*gatherBuckets), keepAlive);

            // Step 2: Gather - count elements per thread per bucket (read from input)
            deps = ParallelRangeFor(gatherOp, deps, TileableVector(inputSpan),
                recordRemap ? TileableVector(inputRemapSpan) : TileableVector(Span<uint32_t>()),        // TODO: for disabled recordRemap condition, tileableVector subSpan assert failed.
                *gatherBuckets,
                inputSpan,
                *bucketToRangeRemap,
                pass, keepAlive);

            // Step 3: Copy gather buckets to scatter buckets (preserve counts)
            deps = ParallelRangeFor(copyBucketOp, deps, TileableVector(*scatterBuckets),
                TileableVector(*gatherBuckets), keepAlive);

            // Step 4: Reduction - sum bucket counts across threads in gatherBuckets
            deps = Dispatch(reductionOp, deps, *gatherBuckets, DispatcherParam::GetMaxThreadCount(), keepAlive);

            // Step 5: Scan - convert to global bucket offsets (exclusive prefix sum) in gatherBuckets
            deps = Dispatch(scanOp, deps, *gatherBuckets, keepAlive);

            // Step 6: Compute per-thread offsets in scatterBuckets using counts and global offsets
            // We iterate over the 256 buckets, and for each bucket compute offsets for all threads
            deps = ParallelRangeFor(computeOffsetOp, deps, TileableVector(gatherBuckets->Subspan(0, (1 << kBaseBit))),
                *scatterBuckets, *gatherBuckets, DispatcherParam::GetMaxThreadCount(),
                1 << kBaseBit, keepAlive);

            // Step 7: Scatter - parallel write to output (non-overlapping ranges)
            deps = ParallelRangeFor(scatterOp,
                deps,
                TileableVector(Span<int>(nullptr, DispatcherParam::GetMaxThreadCount())),        // use for dispatch
                outputSpan, inputSpan, *bucketToRangeRemap,
                recordRemap ? inputRemapSpan : Span<uint32_t>(),
                recordRemap ? outputRemapSpan : Span<uint32_t>(),
                *scatterBuckets, pass, keepAlive);

            // Ping-pong buffers for next pass
            std::swap(inputSpan, outputSpan);
            if (recordRemap) {
                std::swap(inputRemapSpan, outputRemapSpan);
            }
        }

        // If odd number of passes, result is in buffer - copy back to original array
        int numPasses = (sizeOfTKey + kBaseBit - 1) / kBaseBit;
        if (numPasses % 2 == 1) {
            // inputSpan now points to buffer (after the swap), outputSpan points to original
            deps = ParallelRangeFor(copyBackOp, deps, TileableVector(outputSpan),
                TileableVector(inputSpan), keepAlive);
            if (recordRemap) {
                deps = ParallelRangeFor(copyBackRemapOp, deps, TileableVector(outputRemapSpan),
                    TileableVector(inputRemapSpan), keepAlive);
            }
        }

        return deps;
    }
};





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
// TEST 1: Basic uint32_t sorting with recordRemap=true
// ============================================================================
void Test_BasicUint32_WithRemap() {
    std::cout << "\n[TEST 1] Basic uint32_t sorting with recordRemap=true\n";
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
// TEST 2: Basic uint32_t sorting with recordRemap=false
// ============================================================================
void Test_BasicUint32_NoRemap() {
    std::cout << "\n[TEST 2] Basic uint32_t sorting with recordRemap=false\n";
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
// TEST 3: uint64_t sorting
// ============================================================================
void Test_Uint64Sorting() {
    std::cout << "\n[TEST 3] uint64_t sorting with recordRemap=true\n";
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
// TEST 4: uint8_t sorting (edge case: small type)
// ============================================================================
void Test_Uint8Sorting() {
    std::cout << "\n[TEST 4] uint8_t sorting with recordRemap=true\n";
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
    uint64_t high;
    uint64_t low;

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
    deps = Dispatch(RadixSort<uint32_t, true>(), TaskHandle(), data, remap2);
    deps.Wait();

    assert(IsSorted(data) && "Data should be sorted after both passes");

    std::cout << "✓ PASSED: Multiple invocations handled correctly\n";
}

int main(void) {
    std::cout << "========================================\n";
    std::cout << "  RADIX SORT OPERATOR TEST SUITE\n";
    std::cout << "========================================\n";

    try {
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
        std::cout << "========================================\n";

        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Test failed with exception: " << e.what() << std::endl;
        return 1;
    }
}