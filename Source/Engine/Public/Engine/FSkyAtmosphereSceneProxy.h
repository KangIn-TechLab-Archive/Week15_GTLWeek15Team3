/**
 * @file
 * @brief 대기 패스가 사용하는 산란 설정 스냅샷을 선언합니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/Guid.h"
#include "Core/Literals/UnitLiterals.h"
#include "Core/Math/FVector.h"

namespace Engine {

    /** @brief 렌더러가 대기 산란을 계산할 때 읽는 월드 배치와 산란 파라미터입니다. */
    struct FSkyAtmosphereSceneProxy {
        Core::FGuid mId{}; ///< 씬에서 대기 프록시를 교체하거나 제거할 때 사용하는 GUID입니다.
        FVector mGroundPosition{}; ///< 구형 지면의 기준점에 해당하는 월드 위치입니다.
        bool mVisible{}; ///< 소유 액터의 가시성에 따른 대기 표시 여부입니다.
        Core::FLength mGroundRadius{}; ///< 구형 지면의 반지름입니다.
        Core::FLength mAtmosphereHeight{}; ///< 지면 위 대기층의 두께입니다.
        Core::FLength mRayleighScaleHeight{}; ///< 레일리 산란 밀도의 지수 감쇠 길이입니다.
        float mRayleighScatteringScale{}; ///< 기본 레일리 산란 계수에 곱할 배율입니다.
        Core::FLength mMieScaleHeight{}; ///< 미 산란 입자 밀도의 지수 감쇠 길이입니다.
        float mMieScatteringScale{}; ///< 기본 미 산란 계수에 곱할 배율입니다.
        float mMieAnisotropy{}; ///< 미 산란의 방향 분포를 제어하는 비등방성 계수입니다.
        float mOzoneAbsorptionScale{}; ///< 기본 오존 흡수 계수에 곱할 배율입니다.
    };

}
