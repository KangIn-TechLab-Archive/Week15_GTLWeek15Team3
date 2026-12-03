/**
 * @file
 * @brief 프리미티브에 연동된 물리 형상과 디버그 표시용 선을 수집하는 함수를 선언합니다.
 * @ingroup Engine
 */

#pragma once

struct FTransform;
struct FVector;

namespace PhysicsRuntime {
    class UBodySetup;
}

namespace Engine {
    class FPrimitiveDrawInterface;
    class UWorld;
}

namespace Engine::PhysicsBodyDrawing {
    void DrawBodySetup(Engine::FPrimitiveDrawInterface& Draw, const PhysicsRuntime::UBodySetup& Setup, const FTransform& Transform, const FVector& Color, bool DepthTest, float Thickness, float Opacity = 1.0f);
    void DrawWorldBodies(Engine::FPrimitiveDrawInterface& Draw, const Engine::UWorld& World, float Thickness);
}
