//
// Created by Vanishment on 2025/12/31.
//

#ifndef SCAN_H
#define SCAN_H
#include "DispatcherDebugger.h"
#include "RangeFor.h"
#include "TaskHandle.h"
#include "Container/PlainObject.h"
#include "Container/Span.h"
#include "Backend/Backend.h"

template <typename T, typename TOp>
TaskHandle Scan(const Span<T> data, Span<T> output, TOp op, TaskHandle deps) {
    if (data.size() == 0) {
        return deps;
    }
#ifdef IMMEDIATE_COMPLETE_TASK
    assert(data.Size() == output.Size());
    for (int i = 0; i < data.Size(); ++i) {
        output[i] = data[i];
        if (i) {
            output[i] = op(data[i - 1], output[i]);
        }
    }
    return {};
#endif
    deps = RangeFor([](Span<T> data, Span<T> output, PlainObject<TOp> op) -> TaskHandle {
        output[0] = data[0];
        for (size_t i = 1; i < data.size(); ++i) {
            output[i] = op(output[i - 1], data[i]);
        }
        return TaskHandle();
    }, deps, data, output, op);
    return deps;
}

template <typename T, typename TOp>
TaskHandle ParallelScan(const Span<T> data, Span<T> output, TOp op, TaskHandle deps) {
#ifdef IMMEDIATE_COMPLETE_TASK
    assert(data.Size() == output.Size());
    for (int i = 0; i < data.Size(); ++i) {
        output[i] = data[i];
        if (i) {
            output[i] = op(data[i - 1], output[i]);
        }
    }
    return {};
#endif
    TaskHandle newDeps = TaskHandle();
    newDeps.backendTask = std::move(GetGlobalBackend()->Scan(data, output, op, deps.backendTask));
    return newDeps;
}

#endif //SCAN_H
