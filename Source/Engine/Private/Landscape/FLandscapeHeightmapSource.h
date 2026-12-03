/**
 * @file
 * @brief 텍스처에서 읽은 높이 샘플을 지형 격자에 대응시키는 CPU 원본을 선언합니다.
 * @ingroup Engine
 */

#pragma once

#include "Engine/Landscape/FLandscapeHeightmapRegion.h"
#include <memory>

namespace Asset {
    class FAssetManager;
}

namespace Engine {
    /** @brief 원본 높이맵의 샘플과 인코딩 범위를 저장하고 임의의 지형 격자 위치에서 보간합니다. */
    class FLandscapeHeightmapSource {
    public:
        /**
         * @brief 텍스처를 읽어 레드 채널을 높이 샘플로 변환하고 최소·최대 범위를 구합니다.
         * @param[in,out] Assets 원본 텍스처를 로드하는 에셋 관리자입니다.
         * @param[in] Path UTF-8로 표현한 높이맵 텍스처 경로입니다.
         * @param[out] Error 로드 또는 픽셀 디코딩 실패를 설명합니다.
         * @return 높이맵 샘플의 공유 소유권입니다. 텍스처나 샘플이 유효하지 않으면 빈 포인터입니다.
         */
        static std::shared_ptr<Engine::FLandscapeHeightmapSource> Load(Asset::FAssetManager& Assets, const Core::FString& Path, Core::FString& Error);

        /**
         * @brief 전체 지형 좌표를 이미지에 매핑해 높이를 이중선형 보간합니다.
         * @param[in] X 전체 지형 격자에서 샘플링할 X 좌표입니다.
         * @param[in] Y 전체 지형 격자에서 샘플링할 Y 좌표입니다.
         * @param[in] QuadsX 0보다 큰 전체 지형의 X축 쿼드 수입니다.
         * @param[in] QuadsY 0보다 큰 전체 지형의 Y축 쿼드 수입니다.
         * @return 지형 범위를 벗어난 좌표를 경계로 제한한 뒤 보간한 높이입니다.
         */
        float Sample(std::int64_t X, std::int64_t Y, Uint64 QuadsX, Uint64 QuadsY) const;
        /**
         * @brief 원본 높이 샘플의 최소·최대 범위를 조회합니다.
         * @return 원본이 보관하는 높이 인코딩의 참조입니다.
         */
        const Engine::FLandscapeHeightEncoding& GetHeightEncoding() const;

    private:
        Uint32 mWidth{}; ///< 원본 이미지 한 행의 샘플 수입니다.
        Uint32 mHeight{}; ///< 원본 이미지의 샘플 행 수입니다.
        Core::TArray<float> mSamples{}; ///< 행 우선으로 저장한 부동소수점 높이 샘플입니다.
        Engine::FLandscapeHeightEncoding mHeightEncoding{}; ///< 원본 샘플 전체의 최소·최대 높이입니다.
    };
}
