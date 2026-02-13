//
// Created by Vanishment on 2025/12/24.
//

#ifndef TASKHANDLE_H
#define TASKHANDLE_H
#include "DispatcherDebugger.h"
#include "Backend/TaskFlow/BackendTask.h"
#include "Backend/Backend.h"
#ifdef USE_TASKFLOW
#include "Backend/TaskFlow/TaskFlowBackend.h"
#endif

struct TaskHandle {
    BackendTask backendTask;

    void Wait() {
        GetGlobalBackend()->Wait(backendTask);
    }

    /// <spec>
    /// Return true if task is not running and waiting in queue.
    /// </spec>
    bool IsPending() {
        // TODO:
    }

    /// <spec>
    /// Mark task is canceled so that it will not operate by backend.
    /// Since this method is only work for a task which is not running yet,
    /// it will return false if the task is already running.
    /// </spec>
    bool Cancel() {
        // TODO:
    }

    static TaskHandle Combine(TaskHandle a, TaskHandle b) {
        TaskHandle result;
        result.backendTask.tasks.insert(
            result.backendTask.tasks.end(),
            a.backendTask.tasks.begin(),
            a.backendTask.tasks.end()
        );
        result.backendTask.tasks.insert(
            result.backendTask.tasks.end(),
            b.backendTask.tasks.begin(),
            b.backendTask.tasks.end()
        );
        return result;
    }
};

#endif //TASKHANDLE_H
