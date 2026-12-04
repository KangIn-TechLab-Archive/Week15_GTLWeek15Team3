#include "Engine/AI/FStateTreeInstance.h"
#include "Asset/AI/UStateTree.h"
#include "Asset/AI/UStateTreeTask.h"
#include "Engine/AActor.h"

namespace {

    Core::TArray<Core::FName> BuildStatePath(const Asset::UStateTree& Tree, Core::FName State) {
        Core::TArray<Core::FName> Path;

        for (; !State.IsNone(); State = Tree.GetParentState(State)) {
            Path.push_back(State);
        }

        return Path;
    }

}

namespace Engine {

    bool FStateTreeInstance::Start(const Asset::UStateTree& Tree, Engine::AActor* Owner) {
        const Core::FName InitialState = Tree.ResolveInitialState();

        if (InitialState.IsNone()) {
            return false;
        }

        Stop();
        mTree = &Tree;
        mOwner = Owner;
        mRunStatus = Asset::EStateTreeRunStatus::Running;
        ChangeState(Tree, InitialState);
        return true;
    }

    void FStateTreeInstance::Stop() {
        if (const Asset::UStateTree* Tree = mTree.Get()) {
            ChangeState(*Tree, Core::FName());
        }

        mTree = nullptr;
        mOwner = nullptr;
        mActiveState = Core::FName();
        mCompletedState = Core::FName();
        mRunningStates.clear();
    }

    Asset::EStateTreeRunStatus FStateTreeInstance::Tick(float DeltaTime) {
        const Asset::UStateTree* Tree = mTree.Get();

        if (Tree == nullptr) {
            return Asset::EStateTreeRunStatus::Failed;
        }
        if (mRunStatus != Asset::EStateTreeRunStatus::Running) {
            return mRunStatus;
        }

        if (mCompletedState.IsNone() && !mRunningStates.empty()) {
            if (Engine::AActor* Owner = mOwner.Get()) {
                TickRunningTasks(*Tree, *Owner, DeltaTime);
            }
        }

        if (mCompletedState.IsNone()) {
            return mRunStatus;
        }

        Core::FName Target;
        const bool bHasTransition = Tree->FindCompletionTransition(mCompletedState, mCompletionResult, Target);
        mCompletedState = Core::FName();

        if (bHasTransition) {
            if (Target.IsNone()) {
                mRunStatus = mCompletionResult;
                ChangeState(*Tree, Core::FName());
            } else {
                ChangeState(*Tree, Tree->ResolveEntryState(Target));
            }
        }

        return mRunStatus;
    }

    void FStateTreeInstance::TickRunningTasks(const Asset::UStateTree& Tree, Engine::AActor& Owner, float DeltaTime) {
        // 가장 안쪽 상태부터 Tick하고, 완료 결과가 나오면 이번 프레임의 전환에 사용합니다.
        for (Index_t Index = mRunningStates.size(); Index > 0; --Index) {
            const Core::FName State = mRunningStates[Index - 1];
            const Asset::UStateTreeTask* Task = Tree.GetEnterTask(State);

            if (Task == nullptr) {
                mRunningStates.erase(mRunningStates.begin() + (Index - 1));
                continue;
            }

            const Asset::EStateTreeRunStatus Result = Task->Tick(Owner, DeltaTime);

            if (Result != Asset::EStateTreeRunStatus::Running) {
                mRunningStates.erase(mRunningStates.begin() + (Index - 1));
                mCompletedState = State;
                mCompletionResult = Result;
                return;
            }
        }
    }

    bool FStateTreeInstance::SendEvent(const Core::FName& Event) {
        const Asset::UStateTree* Tree = mTree.Get();

        if (Tree == nullptr || mRunStatus != Asset::EStateTreeRunStatus::Running) {
            return false;
        }

        const Core::FName Target = Tree->FindTransitionTarget(mActiveState, Event);

        if (Target.IsNone()) {
            return false;
        }

        ChangeState(*Tree, Tree->ResolveEntryState(Target));
        return true;
    }

    void FStateTreeInstance::ChangeState(const Asset::UStateTree& Tree, const Core::FName& Target) {
        const Core::FName PreviousState = mActiveState;
        mActiveState = Target;
        mCompletedState = Core::FName();
        Engine::AActor* Owner = mOwner.Get();

        if (Owner == nullptr) {
            return;
        }

        Core::TArray<Core::FName> PreviousPath = BuildStatePath(Tree, PreviousState);
        Core::TArray<Core::FName> EnteringPath = BuildStatePath(Tree, mActiveState);

        // 계속 활성 상태인 공통 조상에서는 이탈과 진입을 모두 건너뜁니다.
        while (!PreviousPath.empty() && !EnteringPath.empty() && PreviousPath.back() == EnteringPath.back()) {
            PreviousPath.pop_back();
            EnteringPath.pop_back();
        }

        for (const Core::FName& State : PreviousPath) {
            std::erase(mRunningStates, State);
            if (const Asset::UStateTreeTask* Task = Tree.GetEnterTask(State)) {
                Task->ExitState(*Owner);
            }
        }

        for (Core::TArray<Core::FName>::const_reverse_iterator State = EnteringPath.crbegin(); State != EnteringPath.crend(); ++State) {
            if (const Asset::UStateTreeTask* Task = Tree.GetEnterTask(*State)) {
                const Asset::EStateTreeRunStatus Result = Task->EnterState(*Owner);

                if (Result == Asset::EStateTreeRunStatus::Running) {
                    mRunningStates.push_back(*State);
                } else {
                    mCompletedState = *State;
                    mCompletionResult = Result;
                }
            }
        }
    }

}
