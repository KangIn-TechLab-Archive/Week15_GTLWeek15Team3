#include "Editor/Subsystem/USubobjectDataSubsystem.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/FArrayOps.h"
#include "CoreUObject/Reflection/UClass.h"
#include "Editor/FEditorContext.h"
#include "Engine/AActor.h"
#include "Engine/Component/USceneComponent.h"

#include <unordered_set>

namespace Editor {

    /** @brief 리플렉션에서 디테일 패널에 노출할 컴포넌트를 수집하는 내부 함수입니다. */
    namespace {

        /**
         * @brief 액터의 편집 가능 또는 읽기 전용 리플렉션 프로퍼티에서 소유 컴포넌트 참조를 수집합니다.
         * @param[in] Actor 노출된 컴포넌트 참조를 검사할 액터입니다.
         * @return 프로퍼티와 배열 프로퍼티에서 찾은 비소유 컴포넌트 주소 집합입니다.
         */
        std::unordered_set<const Engine::UActorComponent*> FindExposedComponents(const Engine::AActor& Actor) {
            std::unordered_set<const Engine::UActorComponent*> Components{};
            const auto CollectReference{[&](const CoreUObject::FProperty& Property, const void* Container) {
                const auto Value{Property.ReadValue(Container)};
                const auto* Reference{std::get_if<CoreUObject::FObjectReference>(&Value)};
                const auto* Component{Reference != nullptr ? CoreUObject::Cast<Engine::UActorComponent>(Reference->Resolve()) : nullptr};

                if (Component != nullptr && Component->GetOwner() == &Actor) {
                    Components.insert(Component);
                }
            }};

            for (const auto* Property : Actor.GetClass()->GetAllProperties()) {
                if (Property->HasFlag(Core::EPropertyFlags::Transient) || (!Property->HasFlag(Core::EPropertyFlags::Edit) && !Property->HasFlag(Core::EPropertyFlags::ReadOnly))) {
                    continue;
                }

                if (Property->GetType() == CoreUObject::EPropertyType::ObjectReference) {
                    CollectReference(*Property, &Actor);
                } else if (const auto* ArrayOps{Property->GetArrayOps()}; ArrayOps != nullptr && ArrayOps->mElement->GetType() == CoreUObject::EPropertyType::ObjectReference) {
                    const auto Value{Property->ReadValue(&Actor)};
                    const auto* Data{std::get_if<const void*>(&Value)};

                    if (Data != nullptr && *Data != nullptr) {
                        const Uint32 Count{ArrayOps->mSize(*Data)};

                        for (Index_t Index{}; Index < Count; ++Index) {
                            CollectReference(*ArrayOps->mElement, ArrayOps->mAt(const_cast<void*>(*Data), Index));
                        }
                    }
                }
            }

            return Components;
        }

    }

    USubobjectDataSubsystem::FComponentTree USubobjectDataSubsystem::GatherActorComponents(const Engine::AActor& Actor) {
        FComponentTree Tree{};
        Tree.mRoot = Actor.GetRootComponent();
        const auto ExposedComponents{FindExposedComponents(Actor)};
        const auto ShowsComponent{[Root = Tree.mRoot, &ExposedComponents](const Engine::UActorComponent* Component) {
            return Component == Root || Component->GetCreationMethod() == Engine::EComponentCreationMethod::Instance || ExposedComponents.contains(Component);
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
