#include "Asset/AI/UBTTask_Wait.h"

#include <cmath>

namespace Asset {

    EBTNodeResult UBTTask_Wait::ExecuteTask() const {
        return TickTask(0.0f);
    }

    EBTNodeResult UBTTask_Wait::TickTask(float ElapsedSeconds) const {
        if (!std::isfinite(mWaitTime) || !std::isfinite(ElapsedSeconds)) {
            return EBTNodeResult::Failed;
        }

        return ElapsedSeconds >= mWaitTime ? EBTNodeResult::Succeeded : EBTNodeResult::InProgress;
    }

}
