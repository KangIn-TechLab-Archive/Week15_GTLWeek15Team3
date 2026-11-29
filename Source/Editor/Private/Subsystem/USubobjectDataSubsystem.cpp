#include "Editor/Subsystem/USubobjectDataSubsystem.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Editor/FEditorContext.h"
#include "Engine/AActor.h"
#include "Engine/Component/USceneComponent.h"
#include "Engine/Landscape/ALandscapeStreamingProxy.h"
#include "Engine/Landscape/ULandscapeComponent.h"

namespace Editor {

    USubobjectDataSubsystem::FComponentTree USubobjectDataSubsystem::GatherActorComponents(const Engine::AActor& Actor) {
        FComponentTree Tree{};
        Tree.mRoot = Actor.GetRootComponent();
        const bool IsStreamingProxy{Actor.IsA<Engine::ALandscapeStreamingProxy>()};
        const auto ShowsComponent{[Root = Tree.mRoot, IsStreamingProxy](const Engine::UActorComponent* Component) {
            return Component == Root || !IsStreamingProxy || !Component->IsA<Engine::ULandscapeComponent>();
        }};

        for (const auto& Component : Actor.GetComponents()) {
            if (!ShowsComponent(Component.get())) {
                continue;
            }

            ++Tree.mComponentCount;
            const auto* Scene{CoreUObject::Cast<Engine::USceneComponent>(Component.get())};
            const Engine::USceneComponent* Parent{};

            if (Scene != nullptr && Scene != Tree.mRoot) {
                Parent = Scene->GetAttachParent();

                while (Parent != nullptr && !ShowsComponent(Parent)) {
                    Parent = Parent->GetAttachParent();
                }

                Parent = Parent != nullptr ? Parent : Tree.mRoot;
            }

            if (Scene != Tree.mRoot || Tree.mRoot == nullptr) {
                Tree.mChildren[Parent].push_back(Component.get());
            }
        }

        return Tree;
    }

    Engine::UActorComponent* USubobjectDataSubsystem::AddComponent(Editor::FEditorContext& Context, const CoreUObject::UClass* Class) {
        return Context.GetEngine() == GetEngine() ? Context.AddComponent(Class) : nullptr;
    }

    bool USubobjectDataSubsystem::AttachComponent(Editor::FEditorContext& Context, Engine::USceneComponent* Component, Engine::USceneComponent* Parent) {
        return Context.GetEngine() == GetEngine() && Context.AttachComponent(Component, Parent);
    }

    bool USubobjectDataSubsystem::MakeNewSceneRoot(Editor::FEditorContext& Context, Engine::USceneComponent* Component) {
        return Context.GetEngine() == GetEngine() && Context.PromoteRootComponent(Component);
    }

}
