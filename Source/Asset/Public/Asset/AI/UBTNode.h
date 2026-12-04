#pragma once

#include "CoreUObject/UObject.h"
#include "UBTNode.generated.h"

namespace Asset {

    /** @brief 행동 트리 노드 정의의 공통 기반 타입입니다. */
    UCLASS(Abstract)
    class UBTNode : public CoreUObject::UObject {
        GENERATED_BODY()
    };

}
