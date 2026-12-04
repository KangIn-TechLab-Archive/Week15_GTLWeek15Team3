#pragma once

#include "Asset/AI/UBTTaskNode.h"
#include "Core/FName.h"
#include <functional>
#include <utility>
#include "UBTTask_MoveTo.generated.h"

namespace Engine {

    UCLASS()
    class UBTTask_MoveTo : public Asset::UBTTaskNode {
        GENERATED_BODY()

    public:
        void SetGoalKey(const Core::FName& Key) { mGoalKey = Key; }
        void SetPlayerApproachDistance(float Distance) { mPlayerApproachDistance = Distance; }
        void SetPlayerApproachDistanceProvider(std::function<float(float, bool)> Provider) { mPlayerApproachDistanceProvider = std::move(Provider); }
        Asset::EBTNodeResult ExecuteTask(const Asset::FBTTaskContext& Context) const override;
        Asset::EBTNodeResult TickTask(const Asset::FBTTaskContext& Context, float ElapsedSeconds, float DeltaTime) const override;
        void AbortTask(const Asset::FBTTaskContext& Context) const override;

    private:
        Core::FName mGoalKey{"TargetLocation"};
        float mPlayerApproachDistance = 0.0f;
        std::function<float(float, bool)> mPlayerApproachDistanceProvider;
    };

}
