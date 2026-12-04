#pragma once

#include "Asset/AI/StateTreeTypes.h"
#include "Core/FName.h"
#include "Core/Types.h"
#include "CoreUObject/TObjectRef.h"

namespace Asset {
    class UStateTree;
}

namespace Engine {

    class AActor;

    /** @brief 한 번의 StateTree 실행에서 현재 활성 상태를 보관합니다. */
    class FStateTreeInstance {
    public:
        /** @brief 초기 상태가 지정된 트리를 시작합니다. */
        bool Start(const Asset::UStateTree& Tree, Engine::AActor* Owner = nullptr);
        void Stop();
        Asset::EStateTreeRunStatus Tick(float DeltaTime);

        /** @brief 이벤트에 해당하는 전환을 적용합니다. */
        bool SendEvent(const Core::FName& Event);

        const Core::FName& GetActiveState() const { return mActiveState; }

    private:
        void ChangeState(const Asset::UStateTree& Tree, const Core::FName& Target);
        void TickRunningTasks(const Asset::UStateTree& Tree, Engine::AActor& Owner, float DeltaTime);

        CoreUObject::TObjectRef<const Asset::UStateTree> mTree;
        CoreUObject::TObjectRef<Engine::AActor> mOwner;
        Core::FName mActiveState;
        Core::TArray<Core::FName> mRunningStates;
        Core::FName mCompletedState;
        Asset::EStateTreeRunStatus mCompletionResult = Asset::EStateTreeRunStatus::Running;
        Asset::EStateTreeRunStatus mRunStatus = Asset::EStateTreeRunStatus::Running;
    };

}
