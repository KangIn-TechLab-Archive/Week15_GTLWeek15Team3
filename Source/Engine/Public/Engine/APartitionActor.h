/**
 * @file
 * @brief 영역으로 나뉜 장면 데이터를 표현하는 액터의 공통 기반 타입을 선언합니다.
 * @ingroup Engine
 */

#pragma once

#include "Engine/AActor.h"
#include "APartitionActor.generated.h"

namespace Engine {

    /** @brief 스트리밍 프록시처럼 월드 일부를 표현하는 액터의 추상 기반입니다. */
    UCLASS(Abstract)
    class APartitionActor : public Engine::AActor {
        GENERATED_BODY()
    };

}
