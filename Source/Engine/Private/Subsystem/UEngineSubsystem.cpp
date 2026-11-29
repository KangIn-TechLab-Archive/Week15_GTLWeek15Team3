#include "Engine/Subsystem/UEngineSubsystem.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/Engine.h"

namespace Engine {

    Engine::UEngine* UEngineSubsystem::GetEngine() const {
        return CoreUObject::Cast<Engine::UEngine>(GetOuter());
    }

}
