//
// Created by Vanishment on 2025/12/29.
//

#ifndef ISIMPLEOPERATOR_H
#define ISIMPLEOPERATOR_H
#include <utility>

#include "Dispatcher/TaskHandle.h"

template <typename TOperator>
struct ISimpleOperator {
    template <typename ...TContainer>
    TaskHandle operator()(TContainer&&... container, int n) {
        return static_cast<TOperator*>(this)->operator()(std::forward<TContainer>(container)..., n);
    }
};
#endif //ISIMPLEOPERATOR_H
