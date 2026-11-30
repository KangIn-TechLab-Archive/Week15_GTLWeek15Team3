/**
 * @file
 * @brief 소유 범위에 따라 생성되는 엔진 서비스의 공용 생명 주기 인터페이스를 선언합니다.
 * @ingroup Engine
 */

#pragma once

#include "CoreUObject/UObject.h"
#include "USubsystem.generated.h"

namespace Engine {

    /** @brief 리플렉션으로 생성되고 컬렉션의 초기화와 종료에 참여하는 서비스의 기반 객체입니다. */
    UCLASS(Abstract)
    class USubsystem : public CoreUObject::UObject {
        GENERATED_BODY()

    public:
        /** @brief 컬렉션이 서브시스템 인스턴스를 모두 생성한 뒤 각 서비스의 초기화에 호출합니다. */
        virtual void Initialize();
        /** @brief 컬렉션이 서브시스템 인스턴스를 파괴하기 전에 서비스의 등록과 리소스를 정리하도록 호출합니다. */
        virtual void Deinitialize();
    };

}
