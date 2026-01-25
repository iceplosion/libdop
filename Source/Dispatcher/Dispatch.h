//
// Created by Vanishment on 2025/12/31.
//

#ifndef DISPATCH_H
#define DISPATCH_H
#include "DispatcherDebugger.h"
#include "TaskHandle.h"
#include "TypeConverter.h"
#include "Backend/Backend.h"

template <typename TOperator, typename... TContainer>
TaskHandle Dispatch(TOperator op, TaskHandle deps, TContainer&&... containers) {
#ifdef IMMEDIATE_COMPLETE_TASK
    op(ContainerTypeConverter<TContainer>::Convert(
        std::forward<TContainer>(containers), 0,
        LengthEvaluator<std::remove_cv_t<std::remove_reference_t<TContainer>>>::LengthOf(containers))...);
    return deps;
#endif
    auto task = GetGlobalBackend()->Dispatch([op,
        ...capturedContainers = std::forward<TContainer>(containers)]() mutable {
            op(ContainerTypeConverter<TContainer>::Convert(
                std::forward<TContainer>(capturedContainers), 0,
                LengthEvaluator<std::remove_cv_t<std::remove_reference_t<TContainer>>>::LengthOf(capturedContainers))...);
        }, deps.backendTask);
    auto taskHandle = TaskHandle(task);
    return taskHandle;
}

#endif //DISPATCH_H
