#pragma once

#include "Asset/AI/StateTreeTypes.h"
#include "CoreUObject/UObject.h"
#include "UStateTreeTask.generated.h"

namespace Engine {
    class AActor;
}

namespace Asset {

    /** @brief 상태에 진입할 때 실행하는 행동의 공통 타입입니다. */
    UCLASS(Abstract)
    class UStateTreeTask : public CoreUObject::UObject {
        GENERATED_BODY()

    public:
        virtual EStateTreeRunStatus EnterState(Engine::AActor& Owner) const = 0;
        virtual EStateTreeRunStatus Tick(Engine::AActor& Owner, float DeltaTime) const { return EStateTreeRunStatus::Running; }
        virtual void ExitState(Engine::AActor&) const {}
    };

}
