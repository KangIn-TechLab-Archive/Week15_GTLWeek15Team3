/**
 * @file
 * @brief 에디터 엔진의 생명 주기를 따르는 서브시스템 기반 타입을 선언합니다.
 * @ingroup Editor
 */

#pragma once

#include "Engine/Subsystem/USubsystem.h"
#include "UEditorSubsystem.generated.h"

namespace Editor {

    class UEditorEngine;

    /** @brief 에디터 엔진에서만 생성하는 서브시스템의 공통 기반 객체입니다. */
    UCLASS(Abstract)
    class UEditorSubsystem : public Engine::USubsystem {
        GENERATED_BODY()

    public:
        /**
         * @brief Outer를 이 서브시스템이 속한 에디터 엔진으로 해석합니다.
         * @return 에디터 엔진의 비소유 주소입니다. Outer가 에디터 엔진이 아니면 nullptr입니다.
         */
        Editor::UEditorEngine* GetEditorEngine() const;
    };

}
