//
// Created by Vanishment on 2026/01/03.
// ComputeBackend - Base Template Class (CRTP)
//

#ifndef COMPUTEBACKEND_H
#define COMPUTEBACKEND_H

#include "Backend/TaskFlow/BackendTask.h"
#include "Container/Span.h"

// CRTP Base class for compute backends
template<typename Derived>
class ComputeBackend {
public:
    // Dispatch a single task
    template<typename Func>
    BackendTask Dispatch(Func&& func, BackendTask deps) {
        return static_cast<Derived*>(this)->DispatchImpl(std::forward<Func>(func), deps);
    }

    // Dispatch a parallel for-each task
    template <typename Func>
    BackendTask DispatchForEach(Func&& func, int n, BackendTask deps) {
        return static_cast<Derived*>(this)->DispatchForEachImpl(std::forward<Func>(func), n, deps);
    }

    // Get thread count
    [[nodiscard]] int GetThreadCount() const {
        return static_cast<const Derived*>(this)->GetThreadCountImpl();
    }

    // Get current thread ID
    int GetCurrentThreadId() {
        return static_cast<Derived*>(this)->GetCurrentThreadIdImpl();
    }

    // Check if backend supports reduction
    [[nodiscard]] bool SupportReduction() const {
        return static_cast<const Derived*>(this)->SupportReductionImpl();
    }

    // Perform reduction operation
    template<typename T, typename TOp>
    BackendTask Reduction(const Span<T> data, Span<T> output, TOp op, BackendTask deps) {
        return static_cast<Derived*>(this)->template ReductionImpl<T, TOp>(data, output, op, deps);
    }

    // Check if backend supports scan
    [[nodiscard]] bool SupportScan() const {
        return static_cast<const Derived*>(this)->SupportScanImpl();
    }

    // Perform scan operation
    template<typename T, typename TOp>
    BackendTask Scan(const Span<T> data, Span<T> output, TOp op, BackendTask deps) {
        return static_cast<Derived*>(this)->template ScanImpl<T, TOp>(data, output, op, deps);
    }

    void Wait(BackendTask task) const {
        static_cast<const Derived*>(this)->WaitImpl(task);
    }

    // Get the singleton instance of the backend
    static Derived* GetBackend() {
        return Derived::GetBackendImpl();
    }
};

#endif //COMPUTEBACKEND_H

