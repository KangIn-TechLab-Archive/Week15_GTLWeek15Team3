#include "Editor/Subsystem/UEditorActorSubsystem.h"
#include "Editor/EditorEngine.h"
#include "Editor/FEditorContext.h"

namespace Editor {

    Core::TArray<CoreUObject::TObjectRef<Engine::AActor>> UEditorActorSubsystem::GetAllLevelActors() const {
        const auto* Context{GetContext()};
        return Context != nullptr ? Context->GetActorRefs() : Core::TArray<CoreUObject::TObjectRef<Engine::AActor>>{};
    }

    Core::TArray<CoreUObject::TObjectRef<Engine::AActor>> UEditorActorSubsystem::GetSelectedLevelActors() const {
        const auto* Context{GetContext()};
        return Context != nullptr ? Context->GetSelectedActors() : Core::TArray<CoreUObject::TObjectRef<Engine::AActor>>{};
    }

    bool UEditorActorSubsystem::SetSelectedLevelActors(const Core::TArray<CoreUObject::TObjectRef<Engine::AActor>>& Actors) {
        auto* Context{GetContext()};
        return Context != nullptr && Context->SetSelectedActors(Actors);
    }

    Engine::AActor* UEditorActorSubsystem::SpawnActorPreset(const Core::FString& Preset) {
        auto* Context{GetContext()};
        return Context != nullptr ? Context->SpawnActorPreset(Preset) : nullptr;
    }

    Core::TArray<CoreUObject::TObjectRef<Engine::AActor>> UEditorActorSubsystem::DuplicateSelectedActors() {
        auto* Context{GetContext()};
        return Context != nullptr ? Context->DuplicateSelectedActors() : Core::TArray<CoreUObject::TObjectRef<Engine::AActor>>{};
    }

    bool UEditorActorSubsystem::DeleteSelection() {
        auto* Context{GetContext()};
        return Context != nullptr && Context->DestroySelection();
    }

    bool UEditorActorSubsystem::DeleteSelectedActors() {
        auto* Context{GetContext()};
        return Context != nullptr && Context->DestroySelectedActor();
    }

    Editor::FEditorContext* UEditorActorSubsystem::GetContext() const {
        auto* Engine{GetEditorEngine()};
        return Engine != nullptr ? Engine->GetEditorContext() : nullptr;
    }

}
