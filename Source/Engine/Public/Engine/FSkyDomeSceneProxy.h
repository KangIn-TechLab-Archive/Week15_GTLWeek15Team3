/**
 * @file
 * @brief 스카이돔 패스에 전달할 파노라마 텍스처와 표시 설정을 선언합니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/Guid.h"
#include "Core/Math/FQuat.h"
#include "CoreUObject/TObjectRef.h"

namespace Asset {
    class UTexture2D;
}

namespace Engine {

    /** @brief 스카이돔 패스가 읽는 파노라마 참조와 월드 방향입니다. */
    struct FSkyDomeSceneProxy {
        Core::FGuid mId{}; ///< 씬에서 스카이돔 프록시를 교체하거나 제거할 때 사용하는 GUID입니다.
        FQuat mRotation{}; ///< 파노라마 배향에 적용할 스카이돔의 월드 회전입니다.
        CoreUObject::TObjectRef<Asset::UTexture2D> mPanorama{}; ///< 에셋 관리자가 소유하는 파노라마 텍스처의 비소유 참조입니다.
        bool mVisible{}; ///< 소유 액터의 가시성에 따른 스카이돔 표시 여부입니다.
    };

}
