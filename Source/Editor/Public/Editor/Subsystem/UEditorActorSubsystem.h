/**
 * @file
 * @brief 편집 월드의 액터 조회, 선택과 편집 작업을 제공하는 서브시스템을 선언합니다.
 * @ingroup Editor
 */

#pragma once

#include "CoreUObject/TObjectRef.h"
#include "Editor/Subsystem/UEditorSubsystem.h"
#include "UEditorActorSubsystem.generated.h"

namespace Engine {
    class AActor;
}

namespace Editor {

    class FEditorContext;

    /** @brief 현재 에디터 컨텍스트를 통해 레벨 액터의 선택, 생성, 복제와 삭제를 수행합니다. */
    UCLASS()
    class UEditorActorSubsystem final : public Editor::UEditorSubsystem {
        GENERATED_BODY()

    public:
        /**
         * @brief 현재 에디터 컨텍스트에서 조회할 수 있는 레벨 액터를 수집합니다.
         * @return 액터의 비소유 참조 목록입니다. 컨텍스트가 없으면 빈 목록입니다.
         */
        Core::TArray<CoreUObject::TObjectRef<Engine::AActor>> GetAllLevelActors() const;
        /**
         * @brief 현재 선택에 포함된 레벨 액터를 조회합니다.
         * @return 선택된 액터의 비소유 참조 목록입니다. 컨텍스트가 없으면 빈 목록입니다.
         */
        Core::TArray<CoreUObject::TObjectRef<Engine::AActor>> GetSelectedLevelActors() const;
        /**
         * @brief 에디터의 액터 선택을 전달받은 목록으로 교체합니다.
         * @param[in] Actors 선택할 레벨 액터의 비소유 참조 목록입니다.
         * @return 에디터 컨텍스트에서 선택 교체 요청을 적용했으면 true입니다.
         */
        bool SetSelectedLevelActors(const Core::TArray<CoreUObject::TObjectRef<Engine::AActor>>& Actors);

        /**
         * @brief 지정한 프리셋으로 편집 월드에 액터를 생성합니다.
         * @param[in] Preset 액터 생성 프리셋의 식별 이름입니다.
         * @return 월드가 소유하는 새 액터의 비소유 주소입니다. 생성에 실패하면 nullptr입니다.
         */
        Engine::AActor* SpawnActorPreset(const Core::FString& Preset);
        /**
         * @brief 현재 선택된 액터의 복제를 요청합니다.
         * @return 복제한 액터의 비소유 참조 목록입니다. 복제할 수 없으면 빈 목록입니다.
         */
        Core::TArray<CoreUObject::TObjectRef<Engine::AActor>> DuplicateSelectedActors();
        /**
         * @brief 선택된 레벨 액터의 삭제를 요청합니다.
         * @return 액터 삭제가 처리되었으면 true입니다.
         */
        bool DeleteSelectedActors();
        /**
         * @brief 현재 선택에 따라 컴포넌트 또는 액터 삭제를 요청합니다.
         * @return 선택 삭제가 처리되었으면 true입니다.
         */
        bool DeleteSelection();

    private:
        /**
         * @brief 소유한 에디터 엔진에서 현재 편집 컨텍스트를 조회합니다.
         * @return 편집 컨텍스트의 비소유 주소입니다. 조회할 수 없으면 nullptr입니다.
         */
        Editor::FEditorContext* GetContext() const;
    };

}
