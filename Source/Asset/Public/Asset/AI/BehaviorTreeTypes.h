#pragma once

#include "Core/Types.h"

namespace Asset {

    /** @brief 행동 트리 노드 실행의 결과입니다. */
    enum class EBTNodeResult : Uint8 {
        Succeeded,
        Failed,
        InProgress
    };

}
