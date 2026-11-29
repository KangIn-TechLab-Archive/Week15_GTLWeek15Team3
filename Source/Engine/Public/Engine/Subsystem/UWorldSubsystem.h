#pragma once

#include "Engine/Subsystem/USubsystem.h"
#include "UWorldSubsystem.generated.h"

namespace Engine {

    class UWorld;

    UCLASS(Abstract)
    class UWorldSubsystem : public Engine::USubsystem {
        GENERATED_BODY()

    public:
        Engine::UWorld* GetWorld() const;
    };

}
