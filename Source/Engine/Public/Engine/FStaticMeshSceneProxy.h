/**
 * @file
 * @brief 정적 메시 렌더링에 사용할 씬 프록시를 선언합니다.
 * @ingroup Engine
 */

#pragma once

#include "Engine/FPrimitiveSceneProxy.h"

namespace Engine {
    /** @brief 기반 프리미티브 프록시의 정적 메시 정점 경로를 사용하는 씬 스냅샷입니다. */
    class FStaticMeshSceneProxy : public Engine::FPrimitiveSceneProxy {
    };
}
