//
// Created by Vanishment on 2025/12/23.
//

#ifndef PARALLELRANGEFOR_H
#define PARALLELRANGEFOR_H
#include "DispatcherDebugger.h"
#include "TaskHandle.h"
#include "TypeConverter.h"
#include "Operator/IParallelRangeForOperator.h"
#include "Backend/Backend.h"

template <typename TOperator, typename... TContainer>
TaskHandle ParallelRangeFor(TOperator op, TaskHandle deps, const TContainer&... containers) {
    // Validate that TOperator derives from IParallelRangeForOperator<TOperator>
    static_assert(std::is_base_of_v<IParallelRangeForOperator<TOperator>, TOperator>,
                  "TOperator must derive from IParallelRangeForOperator<TOperator>");

    // Determine the number of parallel tasks (e.g., based on thread count or data size)
    // const int numThreads = GetGlobalBackend()->GetThreadCount();

    static_assert(sizeof...(TContainer) > 0, "ParallelRangeFor requires at least one container");

    // Find the size from the first TileableVector container (which determines the tiling)
    // The first argument MUST be TileableVector to indicate tiling behavior
    int totalSize = [&] (auto&& first, auto&&... args) {
        using FirstType = std::remove_reference_t<decltype(first)>;
        using FirstTypeNoCV = std::remove_cv_t<FirstType>;
        static_assert(is_tileable_vector<FirstTypeNoCV>::value,
                      "The first container must be a TileableVector to determine tiling size");
        return first.Get().Size();
    }(containers...);

    if (totalSize == 0) {
        return deps;
    }

    int threadCount = GetGlobalBackend()->GetThreadCount();
    int blockSize = (totalSize + threadCount - 1) / threadCount;
    int blockCount = (totalSize + blockSize - 1) / blockSize;
#if IMMEDIATE_COMPLETE_TASK
    for (int i = 0; i < blockCount; i++) {
        int offset = blockSize * i;
        int currentBlockSize = std::min(blockSize, totalSize - offset);
        op(ContainerTypeConverter<std::remove_reference_t<TContainer>>::Convert(
            containers, offset, currentBlockSize)... ,
            i % threadCount,
            i);
    }
    return deps;
#else
    auto task = GetGlobalBackend()->DispatchForEach([op, blockSize, totalSize,
        ...capturedContainers = std::forward<TContainer>(containers)](auto& i) mutable {
            // Convert containers to appropriate types and call operator
            int offset = blockSize * GetGlobalBackend()->GetCurrentThreadId();
            op(ContainerTypeConverter<std::remove_reference_t<TContainer>>::Convert(
                capturedContainers, offset,
                std::min(blockSize, totalSize - offset + blockSize))... ,
                GetGlobalBackend()->GetCurrentThreadId(),
                i
               );
        }, (totalSize + blockSize - 1) / blockSize, deps.backendTask);

    auto taskHandle = TaskHandle(task);
    return taskHandle;
#endif
}

#endif //PARALLELRANGEFOR_H
