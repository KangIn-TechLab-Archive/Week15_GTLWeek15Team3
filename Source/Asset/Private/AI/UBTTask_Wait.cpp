#include "Asset/AI/UBTTask_Wait.h"

#include <cmath>

namespace Asset {

    EBTNodeResult UBTTask_Wait::ExecuteTask(const FBTTaskContext& Context) const {
        return TickTask(Context, 0.0f, 0.0f);
    }

    EBTNodeResult UBTTask_Wait::TickTask(const FBTTaskContext&, float ElapsedSeconds, float) const {
        if (!std::isfinite(mWaitTime) || !std::isfinite(ElapsedSeconds)) {
            return EBTNodeResult::Failed;
        }

        return ElapsedSeconds >= mWaitTime ? EBTNodeResult::Succeeded : EBTNodeResult::InProgress;
    }

}
