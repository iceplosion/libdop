//
// Created by Vanishment on 2025/12/28.
//

#ifndef IPARALLELFOROPERATOR_H
#define IPARALLELFOROPERATOR_H
#include <utility>

template <typename TOperator>
struct IParallelRangeForOperator {
    template <typename ...TContainer>
    TaskHandle operator()(TContainer&&... containers, int threadId, int taskId) {
        return static_cast<TOperator*>(this)(std::forward<TContainer>(containers)..., threadId, taskId);
    }
};
#endif //IPARALLELFOROPERATOR_H
