/**
 * @file
 * @brief 액터 컴포넌트 계층 조회와 편집 작업을 제공하는 엔진 서브시스템을 선언합니다.
 * @ingroup Editor
 */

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

    /** @brief 디테일 패널용 컴포넌트 계층을 수집하고 같은 엔진 컨텍스트의 컴포넌트 편집을 중계합니다. */
    UCLASS()
    class USubobjectDataSubsystem final : public Engine::UEngineSubsystem {
        GENERATED_BODY()

    public:
        /** @brief 에디터에 표시할 루트와 부모별 컴포넌트 목록을 담습니다. */
        struct FComponentTree {
            Engine::USceneComponent* mRoot{}; ///< 액터의 씬 루트를 가리키는 비소유 주소입니다.
            Core::TMap<const Engine::USceneComponent*, Core::TArray<Engine::UActorComponent*>> mChildren{}; ///< 표시할 부모별 비소유 컴포넌트 목록입니다. nullptr 키는 최상위 항목에 사용합니다.
            Index_t mComponentCount{}; ///< 루트를 포함해 표시할 컴포넌트 수입니다.
        };

    public:
        /**
         * @brief 씬 루트, 인스턴스 컴포넌트와 노출된 컴포넌트의 표시용 계층을 구성합니다.
         * @param[in] Actor 컴포넌트 계층을 조회할 액터입니다.
         * @return 액터가 소유하는 컴포넌트들의 비소유 계층 정보입니다.
         */
        static FComponentTree GatherActorComponents(const Engine::AActor& Actor);

        /**
         * @brief 대상 컨텍스트에서 선택된 액터에 컴포넌트를 추가합니다.
         * @param[in,out] Context 현재 선택과 편집 상태를 보관하는 컨텍스트입니다.
         * @param[in] Class 추가할 컴포넌트의 리플렉션 클래스입니다.
         * @return 추가한 컴포넌트의 비소유 주소입니다. 엔진이 일치하지 않거나 추가에 실패하면 nullptr입니다.
         */
        Engine::UActorComponent* AddComponent(Editor::FEditorContext& Context, const CoreUObject::UClass* Class);
        /**
         * @brief 컨텍스트에서 씬 컴포넌트의 부착 부모를 변경합니다.
         * @param[in,out] Context 컴포넌트 편집을 수행하는 컨텍스트입니다.
         * @param[in,out] Component 부착할 씬 컴포넌트입니다.
         * @param[in] Parent 부착 대상 씬 컴포넌트입니다.
         * @return 같은 엔진의 컨텍스트에서 부착에 성공하면 true입니다.
         */
        bool AttachComponent(Editor::FEditorContext& Context, Engine::USceneComponent* Component, Engine::USceneComponent* Parent);
        /**
         * @brief 컨텍스트에서 씬 컴포넌트를 액터의 새 루트로 승격합니다.
         * @param[in,out] Context 컴포넌트 편집을 수행하는 컨텍스트입니다.
         * @param[in,out] Component 루트로 지정할 씬 컴포넌트입니다.
         * @return 같은 엔진의 컨텍스트에서 루트 교체에 성공하면 true입니다.
         */
        bool MakeNewSceneRoot(Editor::FEditorContext& Context, Engine::USceneComponent* Component);
    };

}
