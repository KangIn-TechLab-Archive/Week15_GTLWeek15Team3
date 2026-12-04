#include "Engine/Component/UBrainComponent.h"
#include "Engine/AActor.h"
#include "Engine/Component/UBlackboardComponent.h"

namespace Engine {

    void UBrainComponent::StartLogic() {
        const Engine::AActor* Owner{GetOwner()};
        if (Owner == nullptr || mIsRunning) {
            return;
        }

        BlackboardComp = Owner->GetComponentByClass<Engine::UBlackboardComponent>();
        mIsRunning = true;
    }

    void UBrainComponent::StopLogic() {
        BlackboardComp = nullptr;
        mIsRunning = false;
    }

    bool UBrainComponent::IsRunning() const {
        return mIsRunning;
    }

    void UBrainComponent::EndPlay() {
        StopLogic();
        Engine::UActorComponent::EndPlay();
    }

    Engine::UBlackboardComponent* UBrainComponent::GetBlackboardComponent() const {
        return BlackboardComp.Get();
    }
}
