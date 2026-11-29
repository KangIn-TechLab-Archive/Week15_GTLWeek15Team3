#pragma once

#include "Engine/Subsystem/UEngineSubsystem.h"
#include "USubobjectDataSubsystem.generated.h"

namespace Engine {
    class AActor;
    class UActorComponent;
    class USceneComponent;
}

namespace Editor {

    class FEditorContext;

    UCLASS()
    class USubobjectDataSubsystem final : public Engine::UEngineSubsystem {
        GENERATED_BODY()

    public:
        struct FComponentTree {
            Engine::USceneComponent* mRoot{};
            Core::TMap<const Engine::USceneComponent*, Core::TArray<Engine::UActorComponent*>> mChildren{};
            Index_t mComponentCount{};
        };

    public:
        static FComponentTree GatherActorComponents(const Engine::AActor& Actor);

        Engine::UActorComponent* AddComponent(Editor::FEditorContext& Context, const CoreUObject::UClass* Class);
        bool AttachComponent(Editor::FEditorContext& Context, Engine::USceneComponent* Component, Engine::USceneComponent* Parent);
        bool MakeNewSceneRoot(Editor::FEditorContext& Context, Engine::USceneComponent* Component);
    };

}
