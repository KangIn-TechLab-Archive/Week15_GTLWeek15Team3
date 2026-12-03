/**
 * @file
 * @brief 엔진 인스턴스의 생명 주기를 따르는 서브시스템 기반 타입을 선언합니다.
 * @ingroup Engine
 */

#pragma once

#include "Engine/Subsystem/USubsystem.h"
#include "UEngineSubsystem.generated.h"

namespace Engine {

    class UEngine;

    /** @brief 엔진이 생성하고 소유하는 서브시스템의 공통 기반 객체입니다. */
    UCLASS(Abstract)
    class UEngineSubsystem : public Engine::USubsystem {
        GENERATED_BODY()

    public:
        /**
         * @brief Outer를 이 서브시스템이 속한 엔진으로 해석합니다.
         * @return 엔진의 비소유 주소입니다. Outer가 엔진이 아니면 nullptr입니다.
         */
        Engine::UEngine* GetEngine() const;
    };

}
