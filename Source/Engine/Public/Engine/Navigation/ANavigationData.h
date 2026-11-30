#pragma once

#include "Engine/AActor.h"
#include "ANavigationData.generated.h"

namespace Engine {

    UCLASS(Abstract)
    class ANavigationData : public Engine::AActor {
        GENERATED_BODY()

    private:
        void OnWorldChanged(Engine::UWorld* PreviousWorld) override;
    };

}
