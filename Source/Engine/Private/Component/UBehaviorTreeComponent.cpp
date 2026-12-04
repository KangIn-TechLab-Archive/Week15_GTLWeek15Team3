#include "Engine/Component/UBehaviorTreeComponent.h"
#include "Asset/AI/UBehaviorTree.h"
#include "Asset/AI/UBTTaskNode.h"
#include "Asset/AI/UBTTask_RunStateTree.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/AActor.h"
#include "Engine/Component/UBlackboardComponent.h"

namespace Engine {

    void UBehaviorTreeComponent::SetDefaultBehaviorTreeAsset(Asset::UBehaviorTree* Tree) {
        mDefaultBehaviorTreeAsset = Tree;
    }

    void UBehaviorTreeComponent::StartLogic() {
        if (IsRunning()) {
            return;
        }

        auto* Tree{mTreeToStart.Get()};
        if (Tree == nullptr) {
            Tree = mDefaultBehaviorTreeAsset.Get();
        }
        if (Tree == nullptr || !InitializeTree(*Tree)) {
            return;
        }

        Engine::UBrainComponent::StartLogic();
        mRootTree = Tree;
    }

    bool UBehaviorTreeComponent::StartTree(Asset::UBehaviorTree& Tree, Engine::EBTExecutionMode Mode) {
        if (!InitializeTree(Tree)) {
            return false;
        }

        StopLogic();
        Engine::UBrainComponent::StartLogic();
        mRootTree = &Tree;
        mTreeToStart = &Tree;
        mExecutionMode = Mode;
        return true;
    }

    bool UBehaviorTreeComponent::InitializeTree(Asset::UBehaviorTree& Tree) {
        const Engine::AActor* Owner{GetOwner()};
        if (Owner == nullptr || Tree.GetRootNode() == nullptr) {
            return false;
        }

        if (const Asset::UBlackboardData* Data{Tree.GetBlackboardAsset()}) {
            auto* Blackboard{Owner->GetComponentByClass<Engine::UBlackboardComponent>()};
            if (Blackboard == nullptr) {
                return false;
            }
            Blackboard->InitializeBlackboard(*Data);
        }

        return true;
    }

    void UBehaviorTreeComponent::StopLogic() {
        if (!mExecutionStack.empty()) {
            const FCompositeExecution& Frame = mExecutionStack.back();
            const Asset::UBTCompositeNode* Composite = Frame.Node.Get();
            const Asset::UBTNode* Child = Composite != nullptr ? Composite->GetChildNode(Frame.ActiveChild) : nullptr;
            if (const Asset::UBTTaskNode* Task = CoreUObject::Cast<Asset::UBTTaskNode>(Child)) {
                Task->AbortTask(MakeTaskContext());
            }
        }
        mExecutionStack.clear();
        mTaskMemory.reset();
        mTaskElapsedSeconds = 0.0f;
        mPendingStateTreeEvents.clear();
        mStateTreeInstance.Stop();
        mRootTree = nullptr;
        Engine::UBrainComponent::StopLogic();
    }

    void UBehaviorTreeComponent::Tick(float DeltaTime) {
        if (!IsRunning()) {
            return;
        }

        const Asset::UBehaviorTree* Tree = GetRootTree();
        Asset::UBTCompositeNode* Root = Tree != nullptr ? Tree->GetRootNode() : nullptr;

        if (Root == nullptr) {
            StopLogic();
            return;
        }

        Asset::EBTNodeResult Result = Asset::EBTNodeResult::Succeeded;

        if (mExecutionStack.empty()) {
            // 첫 Tick에는 루트부터 탐색을 시작합니다.
            mExecutionStack.push_back({Root});
        } else {
            // 이전 Tick에서 InProgress를 반환한 Task는 스택 맨 위에서 이어서 실행합니다.
            const FCompositeExecution& Frame = mExecutionStack.back();
            const Asset::UBTCompositeNode* Composite = Frame.Node.Get();
            Asset::UBTNode* Child = Composite != nullptr ? Composite->GetChildNode(Frame.ActiveChild) : nullptr;
            const Asset::UBTTaskNode* Task = CoreUObject::Cast<Asset::UBTTaskNode>(Child);

            Result = Asset::EBTNodeResult::Failed;
            if (Task != nullptr) {
                // Task에는 이번 프레임 시간 대신 이 Task를 시작한 뒤의 누적 시간을 넘깁니다.
                mTaskElapsedSeconds += DeltaTime;
                Result = TickTask(*Task, DeltaTime);
            }
        }

        // 완료된 자식의 결과로 다음 자식을 고릅니다. 실행 중인 Task를 만나면 다음 Tick까지 기다립니다.
        while (!mExecutionStack.empty() && Result != Asset::EBTNodeResult::InProgress) {
            FCompositeExecution& Frame = mExecutionStack.back();
            const Asset::UBTCompositeNode* Composite = Frame.Node.Get();

            if (Composite == nullptr) {
                mExecutionStack.pop_back();
                Result = Asset::EBTNodeResult::Failed;
                continue;
            }

            const Int32 NextChild = Composite->GetNextChildHandler(Frame.ActiveChild, Result);

            if (NextChild < 0) {
                if (Frame.ActiveChild < 0) {
                    Result = Composite->GetEmptyResult();
                }

                // 현재 Composite가 끝났으므로 부모로 돌아가 같은 Result를 전달합니다.
                mExecutionStack.pop_back();
                continue;
            }

            Frame.ActiveChild = NextChild;
            Asset::UBTNode* Child = Composite->GetChildNode(NextChild);

            if (Asset::UBTCompositeNode* ChildComposite = CoreUObject::Cast<Asset::UBTCompositeNode>(Child)) {
                // 부모의 자식 위치를 보관한 채 중첩 Composite의 첫 자식부터 탐색합니다.
                mExecutionStack.push_back({ChildComposite});
                Result = Asset::EBTNodeResult::Succeeded;
                continue;
            }

            // 새 Task는 시작 함수를 한 번 호출하고 경과 시간은 0부터 계산합니다.
            mTaskElapsedSeconds = 0.0f;
            mTaskMemory.reset();
            const Asset::UBTTaskNode* Task = CoreUObject::Cast<Asset::UBTTaskNode>(Child);
            Result = Task != nullptr ? ExecuteTask(*Task) : Asset::EBTNodeResult::Failed;
        }

        if (mExecutionStack.empty()) {
            // 루트까지 완료되면 이번 트리 실행을 종료합니다.
            if (mExecutionMode == Engine::EBTExecutionMode::SingleRun) {
                StopLogic();
            } else {
                mTaskMemory.reset();
                mTaskElapsedSeconds = 0.0f;
            }
        }
    }

    Asset::FBTTaskContext UBehaviorTreeComponent::MakeTaskContext() {
        return {GetOwner(), GetBlackboardComponent(), mTaskMemory};
    }

    Asset::EBTNodeResult UBehaviorTreeComponent::ExecuteTask(const Asset::UBTTaskNode& Task) {
        const Asset::UBTTask_RunStateTree* StateTreeTask = CoreUObject::Cast<Asset::UBTTask_RunStateTree>(&Task);

        if (StateTreeTask == nullptr) {
            return Task.ExecuteTask(MakeTaskContext());
        }

        const Asset::UStateTree* Tree = StateTreeTask->GetStateTree();
        return Tree != nullptr && mStateTreeInstance.Start(*Tree, GetOwner()) ? Asset::EBTNodeResult::InProgress : Asset::EBTNodeResult::Failed;
    }

    Asset::EBTNodeResult UBehaviorTreeComponent::TickTask(const Asset::UBTTaskNode& Task, float DeltaTime) {
        if (!Task.IsA<Asset::UBTTask_RunStateTree>()) {
            return Task.TickTask(MakeTaskContext(), mTaskElapsedSeconds, DeltaTime);
        }

        Core::TArray<Core::FName> Events;
        Events.swap(mPendingStateTreeEvents);

        for (const Core::FName& Event : Events) {
            mStateTreeInstance.SendEvent(Event);
        }

        switch (mStateTreeInstance.Tick(DeltaTime)) {
        case Asset::EStateTreeRunStatus::Succeeded:
            return Asset::EBTNodeResult::Succeeded;
        case Asset::EStateTreeRunStatus::Failed:
            return Asset::EBTNodeResult::Failed;
        case Asset::EStateTreeRunStatus::Running:
            return Asset::EBTNodeResult::InProgress;
        }

        return Asset::EBTNodeResult::Failed;
    }

    bool UBehaviorTreeComponent::SendStateTreeEvent(const Core::FName& Event) {
        if (Event.IsNone() || mStateTreeInstance.GetActiveState().IsNone()) {
            return false;
        }

        mPendingStateTreeEvents.push_back(Event);
        return true;
    }

    Asset::UBehaviorTree* UBehaviorTreeComponent::GetRootTree() const {
        return mRootTree.Get();
    }

}
