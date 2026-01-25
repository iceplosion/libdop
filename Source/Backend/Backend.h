//
// Created by Vanishment on 2026/01/03.
// Backend - Global Backend Instance
//

#ifndef BACKEND_H
#define BACKEND_H

#include "ComputeBackend.h"

#ifdef USE_TASKFLOW
#include "TaskFlow/TaskFlowBackend.h"

// Global backend instance type alias
using GlobalBackend = TaskFlowBackend;

// Get global backend instance
inline GlobalBackend* GetGlobalBackend() {
    return TaskFlowBackend::GetBackend();
}

#else
// If no backend is defined, we could provide a default or error
#error "No backend implementation defined. Define USE_TASKFLOW or another backend."
#endif

#endif //BACKEND_H

