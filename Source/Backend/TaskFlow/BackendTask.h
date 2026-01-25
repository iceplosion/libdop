//
// Created by Vanishment on 2026/1/2.
//

#ifndef BACKENDTASK_H
#define BACKENDTASK_H
#include <algorithm>

#include "taskflow/core/task.hpp"

// TODO: extract a base class for BackendTask like ComputeBackend<Derived> type
struct BackendTask {
    std::vector<tf::Task> tasks;

    BackendTask() = default;
    BackendTask(tf::Task task) : tasks({task}) {}
    // TODO: copy a vector may cost performance, we'd better optimize it
    BackendTask(const BackendTask& other) : tasks(other.tasks) {}
    BackendTask(std::vector<tf::Task> tasks) : tasks(std::move(tasks)) {}
    BackendTask& operator=(const BackendTask& other) {
        tasks = other.tasks;
        return *this;
    }
    BackendTask& operator=(BackendTask&& other) {
        tasks = std::move(other.tasks);
        return *this;
    }
};
#endif //BACKENDTASK_H
