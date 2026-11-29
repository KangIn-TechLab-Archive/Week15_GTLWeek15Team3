#pragma once

#include "CoreUObject/TObjectRef.h"
#include "Editor/Subsystem/UEditorSubsystem.h"
#include "UEditorActorSubsystem.generated.h"

namespace Engine {
    class AActor;
}

namespace Editor {

    class FEditorContext;

    UCLASS()
    class UEditorActorSubsystem final : public Editor::UEditorSubsystem {
        GENERATED_BODY()

    public:
        Core::TArray<CoreUObject::TObjectRef<Engine::AActor>> GetAllLevelActors() const;
        Core::TArray<CoreUObject::TObjectRef<Engine::AActor>> GetSelectedLevelActors() const;
        bool SetSelectedLevelActors(const Core::TArray<CoreUObject::TObjectRef<Engine::AActor>>& Actors);

        Engine::AActor* SpawnActorPreset(const Core::FString& Preset);
        Core::TArray<CoreUObject::TObjectRef<Engine::AActor>> DuplicateSelectedActors();
        bool DeleteSelectedActors();
        bool DeleteSelection();

    private:
        Editor::FEditorContext* GetContext() const;
    };

}
