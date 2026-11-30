/**
 * @file
 * @brief 지형 컴포넌트 내부의 직렬화 가능한 섹션 좌표를 선언합니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "FLandscapeSection.generated.h"

namespace Engine {

    /** @brief 타일 안에서 섹션이 차지하는 격자 위치입니다. */
    USTRUCT()
    struct FLandscapeSection {
        GENERATED_BODY()

    public:
        /** @brief 원점 좌표의 섹션을 생성합니다. */
        FLandscapeSection() = default;
        /**
         * @brief 지정한 타일 내부 좌표로 섹션을 생성합니다.
         * @param[in] X 타일 안의 X 섹션 인덱스입니다.
         * @param[in] Y 타일 안의 Y 섹션 인덱스입니다.
         */
        FLandscapeSection(Uint32 X, Uint32 Y);

    public:
        /**
         * @brief 섹션의 로컬 X축 위치를 조회합니다.
         * @return 타일 안의 X 섹션 인덱스입니다.
         */
        Uint32 GetX() const;
        /**
         * @brief 섹션의 로컬 Y축 위치를 조회합니다.
         * @return 타일 안의 Y 섹션 인덱스입니다.
         */
        Uint32 GetY() const;

    private:
        UPROPERTY(Serialize)
        Uint32 mX{}; ///< 타일 내부의 X 섹션 인덱스입니다.

        UPROPERTY(Serialize)
        Uint32 mY{}; ///< 타일 내부의 Y 섹션 인덱스입니다.
    };

}
