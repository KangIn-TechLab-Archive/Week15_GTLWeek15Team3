#pragma once

#include "CoreUObject/UObject.h"
#include "USubsystem.generated.h"

namespace Engine {

    UCLASS(Abstract)
    class USubsystem : public CoreUObject::UObject {
        GENERATED_BODY()

    public:
        virtual void Initialize();
        virtual void Deinitialize();
    };

}
