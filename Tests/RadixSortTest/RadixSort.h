//
// Created by Vanishment on 2025/12/28.
//
// Header-only implementation of parallel RadixSort operator
//

#ifndef SLICERELATIONSYSTEM_RADIXSORT_H
#define SLICERELATIONSYSTEM_RADIXSORT_H

#include <cstdint>
#include <cstring>
#include <functional>
#include <type_traits>
#include <algorithm>
#include <cassert>
#include <memory>

#include "Container/PlainObject.h"
#include "Container/Span.h"
#include "Container/Vector.h"
#include "Container/Tileable.h"
#include "Dispatcher/TaskHandle.h"
#include "Dispatcher/Dispatch.h"
#include "Dispatcher/ParallelRangeFor.h"
#include "Dispatcher/DispatcherParam.h"
#include "Dispatcher/Scan.h"
#include "Operator/IParallelRangeForOperator.h"
#include "Operator/ISimpleOperator.h"

template <typename TKey, bool recordRemap>
struct RadixSort : public IParallelRangeForOperator<RadixSort<TKey, recordRemap>> {
private:
    static constexpr uint32_t kBaseBit = 8;

    // Key detector - extract radix key from value
    template<typename T>
    inline static uint64_t ExtractKey(const T &v, uint64_t bitOffset, uint64_t bitMask) {
        if constexpr (std::is_integral_v<T>) {
            return (static_cast<uint64_t>(v) >> bitOffset) & bitMask;
        } else {
            static_assert(std::is_trivially_copyable_v<T>, "Specialize ExtractKey for non-trivially-copyable types");
            uint64_t x = 0;
            // Convert bit offset to byte offset
            uint64_t byteOffset = bitOffset / 8;
            std::size_t bytesToCopy = std::min(sizeof(x), sizeof(T) - byteOffset);
            if (byteOffset < sizeof(T)) {
                std::memcpy(&x, ((uint8_t*)&v) + byteOffset, bytesToCopy);
            }
            return x & bitMask;
        }
    }

public:
    // Clear bucket counts to zero
    struct ClearBucketOperator : IParallelRangeForOperator<ClearBucketOperator> {
        TaskHandle operator()(Span<uint32_t> bucket, PlainObject<std::function<void()>>, int threadId, int taskId) {
            for (int i = 0; i < bucket.Size(); ++i) {
                bucket[i] = 0;
            }
            return TaskHandle();
        }
    };

    // Count elements per bucket per thread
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

    // Add bucket counts (used by reduction)
    struct BucketAdditionOperator : IParallelRangeForOperator<BucketAdditionOperator> {
        TaskHandle operator()(Span<uint32_t> dest, Span<uint32_t> source, int threadId, int taskId) {
            for (int index = 0; index < dest.Size(); ++index) {
                dest[index] += source[index];
            }
            return TaskHandle();
        }
    };

    // Reduce per-thread buckets to global counts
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

    // Compute prefix sum (exclusive scan)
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

    // Copy bucket arrays
    struct CopyBucketOperator : IParallelRangeForOperator<CopyBucketOperator> {
        TaskHandle operator()(Span<uint32_t> dest, Span<uint32_t> source,
            PlainObject<std::function<void()>>, int threadId, int taskId) {
            for (int i = 0; i < dest.Size(); ++i) {
                dest[i] = source[i];
            }
            return TaskHandle();
        }
    };

    // Copy sorted data back to original array
    struct CopyBackOperator : IParallelRangeForOperator<CopyBackOperator> {
        TaskHandle operator()(Span<TKey> dest, Span<const TKey> source, PlainObject<std::function<void()>>, int threadId, int taskId) {
            for (int i = 0; i < dest.Size(); ++i) {
                dest[i] = source[i];
            }
            return TaskHandle();
        }
    };

    // Copy remap indices back
    struct CopyBackRemapOperator : IParallelRangeForOperator<CopyBackRemapOperator> {
        TaskHandle operator()(Span<uint32_t> dest, Span<const uint32_t> source, PlainObject<std::function<void()>>, int threadId, int taskId) {
            for (int i = 0; i < dest.Size(); ++i) {
                dest[i] = source[i];
            }
            return TaskHandle();
        }
    };

    // Compute per-thread write offsets for parallel scatter
    struct ComputeThreadOffsetOperator : IParallelRangeForOperator<ComputeThreadOffsetOperator> {
        TaskHandle operator()(Span<uint32_t> bucket,
            Span<uint32_t> scatterBucket, Span<uint32_t> globalBucket,
            PlainObject<int> threadCount, PlainObject<int> bucketCount, PlainObject<std::function<void()>>,
            int threadId, int taskId) {
            // For each bucket in our range (n buckets)
            for (int i = 0; i < bucket.Size(); ++i) {
                int bucketId = i + ((uint32_t*)&bucket[0] - (uint32_t*)&globalBucket[0]);
                // globalBucket contains prefix sum (end offsets) for each bucket over all thread local bucket
                uint32_t currentOffset = globalBucket[bucketId];
                // For each thread, compute its starting offset for this bucket
                for (int tid = threadCount.value - 1; tid >= 0; --tid) {
                    uint32_t count = scatterBucket[tid * (1 << RadixSort::kBaseBit) + bucketId];
                    scatterBucket[tid * (1 << RadixSort::kBaseBit) + bucketId] = currentOffset;
                    currentOffset -= count;
                }
            }
            return TaskHandle();
        }
    };

    // Distribute elements to sorted positions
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
            for (int i = rangeEnd - 1; i >= rangeBegin; --i) {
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

    // Main radix sort operator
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

        int sizeOfTKey = sizeof(TKey) << 3;     // in bits
        std::function<void()> keepAlive = [gatherBuckets, scatterBuckets, dataBuffer, remapBuffer, bucketToRangeRemap](){};

        for (int pass = 0; pass < sizeOfTKey; pass += kBaseBit) {
            // Step 1: Clear gather buckets
            deps = ParallelRangeFor(clearOp, deps, TileableVector(*gatherBuckets), keepAlive);

            // Step 2: Gather - count elements per thread per bucket (read from input)
            deps = ParallelRangeFor(gatherOp, deps, TileableVector(inputSpan),
                recordRemap ? TileableVector(inputRemapSpan) : TileableVector(Span<uint32_t>()),
                *gatherBuckets,
                inputSpan,
                *bucketToRangeRemap,
                pass / kBaseBit, keepAlive);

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
                TileableVector(Span<int>(nullptr, DispatcherParam::GetMaxThreadCount())),
                outputSpan, inputSpan, *bucketToRangeRemap,
                recordRemap ? inputRemapSpan : Span<uint32_t>(),
                recordRemap ? outputRemapSpan : Span<uint32_t>(),
                *scatterBuckets, pass / kBaseBit, keepAlive);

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

#endif //SLICERELATIONSYSTEM_RADIXSORT_H
