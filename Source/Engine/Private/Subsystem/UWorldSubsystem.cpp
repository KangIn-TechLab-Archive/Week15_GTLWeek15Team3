#include "Engine/Subsystem/UWorldSubsystem.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/UWorld.h"

namespace Engine {

    Engine::UWorld* UWorldSubsystem::GetWorld() const {
        return CoreUObject::Cast<Engine::UWorld>(GetOuter());
    }

}
