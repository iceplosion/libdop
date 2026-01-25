//
// Created by Vanishment on 2025/12/23.
//

#ifndef RANGEFOR_H
#define RANGEFOR_H
#include "DispatcherDebugger.h"
#include "TaskHandle.h"
template <typename TOperator, typename ...TContainer>
TaskHandle RangeFor(TOperator op, TaskHandle deps, TContainer&... containers) {
    // TODO:
}
#endif //RANGEFOR_H
