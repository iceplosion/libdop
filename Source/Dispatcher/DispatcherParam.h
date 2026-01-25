//
// Created by Vanishment on 2025/12/29.
//

#ifndef DISPATCHERPARAM_H
#define DISPATCHERPARAM_H
#include "DispatcherDebugger.h"
#include "Backend/Backend.h"

struct DispatcherParam {
public:
    static int MaxThreadCount;      // TODO: initialize it at application run
    static int GetMaxThreadCount() {
        return GetGlobalBackend()->GetThreadCount();
    }
};
#endif //DISPATCHERPARAM_H
