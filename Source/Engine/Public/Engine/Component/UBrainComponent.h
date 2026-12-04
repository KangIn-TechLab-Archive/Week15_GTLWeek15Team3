#pragma once

#include "CoreUObject/TObjectRef.h"
#include "Engine/Component/UActorComponent.h"
#include "UBrainComponent.generated.h"

namespace Engine {

    class UBlackboardComponent;

    /** @brief 액터의 AI 실행을 담당하는 컴포넌트입니다. */
    UCLASS()
    class UBrainComponent : public Engine::UActorComponent {
        GENERATED_BODY()

    public:
        virtual void StartLogic();
        virtual void StopLogic();
        virtual bool IsRunning() const;
        void EndPlay() override;
        Engine::UBlackboardComponent* GetBlackboardComponent() const;

    private:
        bool mIsRunning = false;
        CoreUObject::TObjectRef<Engine::UBlackboardComponent> BlackboardComp{};
    };
}
