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
