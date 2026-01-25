//
// Created by Vanishment on 2025/12/31.
//

#ifndef REDUCTION_H
#define REDUCTION_H
#include "DispatcherDebugger.h"
#include "RangeFor.h"
#include "TaskHandle.h"
#include "Container/PlainObject.h"
#include "Container/Span.h"
#include "Container/Tileable.h"
#include "Operator/IParallelRangeForOperator.h"
#include "Dispatcher/ParallelRangeFor.h"
#include "Backend/Backend.h"

template <typename T, typename TOp>
struct ReductionOperator : IParallelRangeForOperator<ReductionOperator<T, TOp>> {
    TaskHandle operator()(Span<T> data, Span<T> output, PlainObject<TOp> op, int n, int threadId) {
        T result = data[0];
        for (int i = 1; i < n; ++i) {
            result = op(result, data[i]);
        }
        output[threadId] = result;
        return TaskHandle();
    }
};

template <typename T, typename TOp>
TaskHandle Reduction(const Span<T> data, TOp op, TaskHandle deps) {
    // TODO:
    return RangeFor(ReductionOperator<T, TOp>{}, deps, data, op);
}

template <typename T, typename TOp>
TaskHandle ParallelReduction(const Span<T> data, Span<T> output, TOp op, TaskHandle deps) {
#ifdef IMMEDIATE_COMPLETE_TASK
    if (data.Size() > 0) {
        output[0] = data[0];
    }
    for (int i = 1; i < data.Size(); ++i) {
        output[0] = op(output[0], data[i]);
    }
    return TaskHandle();
#endif
    auto task = GetGlobalBackend()->Reduction(data, output, op, deps.backendTask);
    auto result = TaskHandle();
    result.backendTask = task;
    result.Wait();
    return result;
}

#endif //REDUCTION_H
