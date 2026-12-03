/**
 * @file
 * @brief 지형 높이의 16비트 인코딩과 텍스처 페이지 안의 타일 샘플 범위를 선언합니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/Math/FBox.h"
#include "CoreUObject/TObjectRef.h"

namespace Asset {
    class UTexture2D;
}

namespace Engine {

    inline constexpr Index_t LandscapeHeightmapBytesPerTexel{4}; ///< 높이 2바이트와 법선 XY 2바이트를 담는 텍셀 크기입니다.

    /** @brief 높이 범위를 부호 없는 16비트 정수에 대응시킵니다. */
    struct FLandscapeHeightEncoding {
        /**
         * @brief 높이를 유효 범위로 제한한 뒤 16비트 정수로 양자화합니다.
         * @param[in] Height 인코딩할 높이입니다.
         * @return 0~65535 사이의 정수입니다. 높이 범위가 한 값이면 0입니다.
         */
        std::uint16_t Encode(float Height) const;
        /**
         * @brief 양자화된 높이를 최소·최대 사이의 높이로 복원합니다.
         * @param[in] PackedHeight 저장된 16비트 높이입니다.
         * @return 선형 보간으로 복원한 높이입니다.
         */
        float Decode(std::uint16_t PackedHeight) const;

        float mMinimum{}; ///< 정수 0에 대응하는 최소 높이입니다.
        float mMaximum{}; ///< 정수 65535에 대응하는 최대 높이입니다.
    };

    /** @brief 공유 높이맵 텍스처에서 지형 타일이 차지하는 정사각형 샘플 영역입니다. */
    struct FLandscapeHeightmapRegion {
        /**
         * @brief 타일 샘플을 훑어 격자 경계 상자의 Z 범위를 갱신합니다.
         * @param[in] Texture 인코딩한 타일 샘플을 포함하는 텍스처입니다.
         * @param[in] GridBounds 타일의 XY 범위를 제공하는 로컬 격자 경계입니다.
         * @return 실제 높이 범위를 반영한 타일의 로컬 경계 상자입니다.
         */
        FBox GetBounds(const Asset::UTexture2D& Texture, const FBox& GridBounds) const;
        /**
         * @brief 타일 로컬 샘플 좌표에 있는 높이를 복원합니다.
         * @param[in] Texture 인코딩한 타일 샘플을 포함하는 텍스처입니다.
         * @param[in] X 타일 안의 X 샘플 좌표입니다.
         * @param[in] Y 타일 안의 Y 샘플 좌표입니다.
         * @return 해당 샘플의 디코딩된 높이입니다.
         * @pre X와 Y는 모두 mSamplesPerSide보다 작아야 합니다.
         */
        float ReadHeight(const Asset::UTexture2D& Texture, Uint32 X, Uint32 Y) const;
        /** @brief 타일 로컬 좌표에 저장된 부호 없는 16비트 높이 샘플을 읽습니다. */
        std::uint16_t ReadPackedHeight(const Asset::UTexture2D& Texture, Uint32 X, Uint32 Y) const;

        CoreUObject::TObjectRef<Asset::UTexture2D> mTexture{}; ///< 소유 프록시가 유지하는 높이맵 페이지의 비소유 참조입니다.
        Uint32 mOriginX{}; ///< 텍스처 페이지 안에서 타일이 시작하는 X 텍셀입니다.
        Uint32 mOriginY{}; ///< 텍스처 페이지 안에서 타일이 시작하는 Y 텍셀입니다.
        Uint32 mSamplesPerSide{}; ///< 끝 정점을 포함한 타일 한 변의 샘플 수입니다.
        Engine::FLandscapeHeightEncoding mHeightEncoding{}; ///< 텍스처의 높이 바이트를 실제 높이로 복원하는 범위입니다.
    };

}
