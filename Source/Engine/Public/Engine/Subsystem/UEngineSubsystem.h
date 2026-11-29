#pragma once

#include "Engine/Subsystem/USubsystem.h"
#include "UEngineSubsystem.generated.h"

namespace Engine {

    class UEngine;

    UCLASS(Abstract)
    class UEngineSubsystem : public Engine::USubsystem {
        GENERATED_BODY()

    public:
        Engine::UEngine* GetEngine() const;
    };

}
