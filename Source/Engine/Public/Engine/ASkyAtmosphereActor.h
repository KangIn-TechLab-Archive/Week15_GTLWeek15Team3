/**
 * @file
 * @brief 대기 산란 설정을 장면에 배치할 수 있는 액터로 제공합니다.
 * @ingroup Engine
 */

#pragma once

#include "Engine/AActor.h"
#include "ASkyAtmosphereActor.generated.h"

namespace Engine {

    /** @brief 씬에 대기 산란을 등록하는 기본 컴포넌트를 가진 액터입니다. */
    UCLASS()
    class ASkyAtmosphereActor final : public Engine::AActor {
        GENERATED_BODY()

    public:
        /** @brief 대기 액터 인스턴스를 기본 상태로 생성합니다. */
        ASkyAtmosphereActor() = default;
        /** @brief 액터가 소유한 기본 대기 컴포넌트를 정리합니다. */
        ~ASkyAtmosphereActor() override = default;

    public:
        /**
         * @brief 액터에 대기 산란 컴포넌트를 추가합니다.
         * @return 기본 컴포넌트의 초기화에 성공하면 true입니다.
         */
        bool InitializeDefaultComponents() override;
    };

}
