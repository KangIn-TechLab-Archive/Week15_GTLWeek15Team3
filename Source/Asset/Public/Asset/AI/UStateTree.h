#pragma once

#include "Asset/AI/StateTreeTypes.h"
#include "Core/FName.h"
#include "Core/Types.h"
#include "CoreUObject/TObjectRef.h"
#include "CoreUObject/UObject.h"
#include "UStateTree.generated.h"

namespace Asset {

    class UStateTreeTask;

    /** @brief 계층형 상태 머신의 정의 타입입니다. */
    UCLASS()
    class UStateTree : public CoreUObject::UObject {
        GENERATED_BODY()

    public:
        /** @brief 부모 이름을 비워 두면 최상위 상태로 등록합니다. */
        bool AddState(const Core::FName& Name, const Core::FName& Parent = Core::FName());

        /** @brief 등록된 부모가 없으면 빈 이름을 반환합니다. */
        Core::FName GetParentState(const Core::FName& Name) const;

        bool SetEnterTask(const Core::FName& State, const Asset::UStateTreeTask* Task);
        const Asset::UStateTreeTask* GetEnterTask(const Core::FName& State) const;

        /** @brief 등록된 최상위 상태를 트리의 시작점으로 지정합니다. */
        bool SetInitialState(const Core::FName& Name);

        /** @brief 등록된 직속 자식을 부모의 기본 진입 상태로 지정합니다. */
        bool SetInitialChild(const Core::FName& Parent, const Core::FName& Child);

        /** @brief 시작점의 기본 자식을 따라 내려가 최종 진입 상태를 반환합니다. */
        Core::FName ResolveInitialState() const;

        /** @brief 지정한 상태에서 기본 자식을 따라 최종 진입 상태를 반환합니다. */
        Core::FName ResolveEntryState(const Core::FName& Name) const;

        /** @brief 출발 상태에 이벤트별 전환을 하나씩 등록합니다. */
        bool AddTransition(const Core::FName& From, const Core::FName& Event, const Core::FName& To);

        /** @brief 현재 상태부터 조상 순으로 찾으며, 전환이 없으면 빈 이름을 반환합니다. */
        Core::FName FindTransitionTarget(const Core::FName& From, const Core::FName& Event) const;

        /** @brief 목적지가 비어 있으면 해당 결과로 StateTree 전체를 완료합니다. */
        bool AddCompletionTransition(const Core::FName& From, EStateTreeRunStatus Result, const Core::FName& To = Core::FName());
        bool FindCompletionTransition(const Core::FName& From, EStateTreeRunStatus Result, Core::FName& OutTarget) const;

    private:
        struct FStateTreeState {
            Core::FName Name;
            Core::FName Parent;
            Core::FName InitialChild;
            CoreUObject::TObjectRef<const Asset::UStateTreeTask> EnterTask;
        };

        struct FStateTreeTransition {
            Core::FName From;
            Core::FName Event;
            Core::FName To;
        };

        struct FStateTreeCompletionTransition {
            Core::FName From;
            EStateTreeRunStatus Result;
            Core::FName To;
        };

        const FStateTreeState* FindState(const Core::FName& Name) const;
        Core::FName FindLocalTransitionTarget(const Core::FName& From, const Core::FName& Event) const;

        Core::TArray<FStateTreeState> mStates;
        Core::TArray<FStateTreeTransition> mTransitions;
        Core::TArray<FStateTreeCompletionTransition> mCompletionTransitions;
        Core::FName mInitialState;
    };

}
