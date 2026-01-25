//
// Created by Vanishment on 2026/01/02.
// TaskFlow Backend - Main Header
//

#ifndef TASKFLOWBACKEND_H
#define TASKFLOWBACKEND_H

#ifdef USE_TASKFLOW
#include "BackendTask.h"
#include "Container/Span.h"
#include "Backend/ComputeBackend.h"
#include "taskflow/taskflow.hpp"
#include "taskflow/algorithm/for_each.hpp"
#include "taskflow/algorithm/reduce.hpp"
#include "taskflow/algorithm/scan.hpp"

class TaskFlowBackend : public ComputeBackend<TaskFlowBackend> {
    friend class ComputeBackend<TaskFlowBackend>;
    inline static tf::Executor g_executor;
    inline static tf::Taskflow g_taskflow;

    template<typename Func>
    BackendTask DispatchImpl(Func&& func, BackendTask deps) {
        BackendTask newDeps;
        auto task = g_taskflow.emplace(std::forward<Func>(func));
        newDeps.tasks.push_back(task);
        if (!deps.tasks.empty()) {
            for (auto& depTask : deps.tasks) {
                depTask.precede(task);
            }
        }
        return newDeps;
    }

    template <typename Func>
    BackendTask DispatchForEachImpl(Func&& func, int n, BackendTask deps) {
        auto task = g_taskflow.for_each_index(0, n, 1, std::forward<Func>(func));
        BackendTask newDeps;
        newDeps.tasks.push_back(task);
        if (!deps.tasks.empty()) {
            for (auto& depTask : deps.tasks) {
                depTask.precede(task);
            }
        }
        return newDeps;
    }

    static tf::Taskflow& GetTaskflow() { return g_taskflow; }
    static tf::Executor& GetExecutor() { return g_executor; }

    int GetThreadCountImpl() const {
        return g_executor.num_workers();
    }

    int GetCurrentThreadIdImpl() {
        return g_executor.this_worker_id();
    }

    bool SupportReductionImpl() const {
        return true;
    }

    template<typename T, typename TOp>
    BackendTask ReductionImpl(const Span<T> data, Span<T> output, TOp op, BackendTask deps) {
        if (data.Size() == 0) {
            return deps;
        }
        tf::Task copyZeroTask = g_taskflow.emplace([data, output]() {
            if (data.Size() > 0) {
                output[0] = data[0];
            }
        });
        if (!deps.tasks.empty()) {
            for (auto& depTask : deps.tasks) {
                depTask.precede(copyZeroTask);
            }
        }
        if (data.Size() > 1) {
            tf::Task reduceTask = GetTaskflow().reduce_by_index(tf::IndexRange<size_t>(1, data.Size()), output[0], op, op);
            reduceTask.precede(copyZeroTask);
            auto result = BackendTask();
            result.tasks.push_back(reduceTask);
            return result;
        }
        else {
            auto result = BackendTask();
            result.tasks.push_back(copyZeroTask);
            return result;
        }

    }

    bool SupportScanImpl() const {
        return true;
    }

    template<typename T, typename TOp>
    BackendTask ScanImpl(const Span<T> data, Span<T> output, TOp op, BackendTask deps) {
        if (data.Size() == 0) {
            return deps;
        }
        tf::Task task = GetTaskflow().inclusive_scan(&data[0], &data[0] + data.Size(), &output[0], op);
        if (!deps.tasks.empty()) {
            for (auto& depTask : deps.tasks) {
                depTask.precede(task);
            }
        }
        auto result = BackendTask();
        result.tasks.push_back(task);
        return result;
    }

    void WaitImpl(BackendTask task) const {
        if (!task.tasks.empty()) {
            auto& executor = TaskFlowBackend::GetExecutor();
            auto& taskflow = TaskFlowBackend::GetTaskflow();
            executor.run(taskflow).wait();
            taskflow.clear();
        }
    }

    static TaskFlowBackend* GetBackendImpl() {
        static TaskFlowBackend backend;
        return &backend;
    }
};


#endif

#endif //TASKFLOWBACKEND_H

