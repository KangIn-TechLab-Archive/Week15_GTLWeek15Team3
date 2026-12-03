/**
 * @file
 * @brief 레벨 편집기에서 새 지형의 배치 및 격자 해상도를 지정하는 설정을 선언합니다.
 * @ingroup Editor
 */

#pragma once

#include "Core/Math/FVector.h"
#include "Engine/Landscape/ALandscape.h"

namespace Editor {

    /** @brief 지형 생성 요청에 필요한 월드 배치, 타일 구성과 선택적 높이맵 경로입니다. */
    struct FLandscapeCreateSettings {
        FVector mLocation{}; ///< 지형을 생성할 월드 중심 위치입니다.
        Int32 mComponentCountX{8}; ///< 전체 지형의 X축 타일 수입니다.
        Int32 mComponentCountY{8}; ///< 전체 지형의 Y축 타일 수입니다.
        Int32 mProxySizeInComponents{2}; ///< 스트리밍 프록시 영역 한 변의 타일 수입니다.
        Engine::ELandscapeSectionsPerComponent mSectionsPerComponent{Engine::ELandscapeSectionsPerComponent::One}; ///< 컴포넌트 내부의 1×1 또는 2×2 섹션 배치입니다.
        Int32 mQuadsPerSection{63}; ///< 섹션 한 변의 쿼드 수입니다.
        Core::FString mHeightmapPath{}; ///< 높이맵 텍스처 경로입니다. 비어 있으면 평평한 지형을 생성합니다.
        bool mFlipHeightmapY{}; ///< 전체 지형 기준으로 높이맵의 Y축을 뒤집습니다.
        bool mSetCollisionTessFlag{true}; ///< PhysX 충돌 쿼드의 대각선 방향을 지정합니다.
    };
}
