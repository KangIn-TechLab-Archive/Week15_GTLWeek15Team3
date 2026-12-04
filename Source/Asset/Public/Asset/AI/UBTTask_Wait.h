#pragma once

#include "Asset/AI/UBTTaskNode.h"
#include "UBTTask_Wait.generated.h"

namespace Asset {

    /** @brief 설정된 시간이 지날 때까지 실행 중인 상태를 반환합니다. */
    UCLASS()
    class UBTTask_Wait : public Asset::UBTTaskNode {
        GENERATED_BODY()

    public:
        void SetWaitTime(float Seconds) { mWaitTime = Seconds; }

        EBTNodeResult ExecuteTask(const FBTTaskContext& Context) const override;
        EBTNodeResult TickTask(const FBTTaskContext& Context, float ElapsedSeconds, float DeltaTime) const override;

    private:
        float mWaitTime{5.0f};
    };

}
