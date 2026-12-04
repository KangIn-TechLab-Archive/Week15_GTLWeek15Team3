#pragma once

#include "Asset/AI/BehaviorTreeTypes.h"
#include "Asset/AI/UBTNode.h"

#include <memory>

#include "UBTTaskNode.generated.h"

namespace Engine {
    class AActor;
    class UBlackboardComponent;
}

namespace Asset {

    struct FBTTaskContext {
        Engine::AActor* Owner;
        Engine::UBlackboardComponent* Blackboard;
        std::shared_ptr<void>& TaskMemory;
    };

    /** @brief 순찰처럼 실제 행동을 수행하는 Task 노드의 기반 타입입니다. */
    UCLASS(Abstract)
    class UBTTaskNode : public Asset::UBTNode {
        GENERATED_BODY()

    public:
        /** @brief Task를 처음 실행합니다. */
        virtual EBTNodeResult ExecuteTask(const FBTTaskContext&) const { return EBTNodeResult::Failed; }

        /** @brief 실행 중인 Task를 시작 후 누적 시간(초)으로 업데이트합니다. */
        virtual EBTNodeResult TickTask(const FBTTaskContext&, float ElapsedSeconds, float DeltaTime) const { return EBTNodeResult::Failed; }
        virtual void AbortTask(const FBTTaskContext&) const {}
    };

}
