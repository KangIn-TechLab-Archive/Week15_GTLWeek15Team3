#pragma once

#include "Engine/Subsystem/USubsystem.h"
#include "UEditorSubsystem.generated.h"

namespace Editor {

    class UEditorEngine;

    UCLASS(Abstract)
    class UEditorSubsystem : public Engine::USubsystem {
        GENERATED_BODY()

    public:
        Editor::UEditorEngine* GetEditorEngine() const;
    };

}
