#pragma once

#include "Asset/AI/UBTTaskNode.h"
#include "UBTTask_Strafe.generated.h"

namespace Engine {

    UCLASS()
    class UBTTask_Strafe : public Asset::UBTTaskNode {
        GENERATED_BODY()

    public:
        Asset::EBTNodeResult ExecuteTask(const Asset::FBTTaskContext& Context) const override;
        Asset::EBTNodeResult TickTask(const Asset::FBTTaskContext& Context, float ElapsedSeconds, float DeltaTime) const override;
        void AbortTask(const Asset::FBTTaskContext& Context) const override;
    };

}
