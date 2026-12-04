#pragma once

#include "Asset/AI/UBTCompositeNode.h"
#include "Engine/AI/FStateTreeInstance.h"
#include "Engine/Component/UBrainComponent.h"

#include <memory>

#include "UBehaviorTreeComponent.generated.h"

namespace Asset {
    class UBehaviorTree;
    class UBTTaskNode;
    struct FBTTaskContext;
}

namespace Engine {

    enum class EBTExecutionMode : Uint8 {
        SingleRun,
        Looped
    };

    /** @brief 액터의 행동 트리 실행을 담당하는 컴포넌트입니다. */
    UCLASS()
    class UBehaviorTreeComponent : public Engine::UBrainComponent {
        GENERATED_BODY()

    public:
        void SetDefaultBehaviorTreeAsset(Asset::UBehaviorTree* Tree);
        void StartLogic() override;

        /** @brief 루트와 필요한 Blackboard를 확인하고 트리 실행 상태를 준비합니다. */
        bool StartTree(Asset::UBehaviorTree& Tree, Engine::EBTExecutionMode Mode = Engine::EBTExecutionMode::SingleRun);
        void Tick(float DeltaTime) override;
        void StopLogic() override;

        Asset::UBehaviorTree* GetRootTree() const;
        const FStateTreeInstance& GetStateTreeInstance() const { return mStateTreeInstance; }

        /** @brief 실행 중인 StateTree의 다음 Tick에 이벤트를 전달합니다. */
        bool SendStateTreeEvent(const Core::FName& Event);

    private:
        struct FCompositeExecution {
            CoreUObject::TObjectRef<Asset::UBTCompositeNode> Node{};
            Int32 ActiveChild{Asset::UBTCompositeNode::InvalidChildIndex};
        };

        bool InitializeTree(Asset::UBehaviorTree& Tree);
        Asset::FBTTaskContext MakeTaskContext();
        Asset::EBTNodeResult ExecuteTask(const Asset::UBTTaskNode& Task);
        Asset::EBTNodeResult TickTask(const Asset::UBTTaskNode& Task, float DeltaTime);

    private:
        CoreUObject::TObjectRef<Asset::UBehaviorTree> mDefaultBehaviorTreeAsset{};
        CoreUObject::TObjectRef<Asset::UBehaviorTree> mTreeToStart{};
        CoreUObject::TObjectRef<Asset::UBehaviorTree> mRootTree{};
        Engine::EBTExecutionMode mExecutionMode = Engine::EBTExecutionMode::SingleRun;

        Core::TArray<FCompositeExecution> mExecutionStack{};
        float mTaskElapsedSeconds{};
        std::shared_ptr<void> mTaskMemory;
        FStateTreeInstance mStateTreeInstance;
        Core::TArray<Core::FName> mPendingStateTreeEvents;
    };

}
