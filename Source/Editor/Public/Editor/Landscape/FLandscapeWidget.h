/**
 * @file
 * @brief 지형 생성 설정을 입력하고 편집 월드에 적용하는 위젯을 선언합니다.
 * @ingroup Editor
 */

#pragma once

#include "Editor/FAssetPicker.h"
#include "Editor/Landscape/FLandscapeCreateSettings.h"
#include "Editor/Widget/FEditorContextWidget.h"

namespace Editor {
    /** @brief 타일 구성, 생성 위치와 높이맵을 입력받아 지형 생성 요청을 보냅니다. */
    class FLandscapeWidget final : public Editor::FEditorContextWidget {
    public:
        /**
         * @brief 지형 생성 입력 위젯을 초기화합니다.
         * @param[in] Context 지형을 생성할 편집 컨텍스트의 비소유 주소입니다.
         */
        explicit FLandscapeWidget(Editor::FEditorContext* Context);
        /** @brief 지형 생성 위젯이 소유한 상태를 정리합니다. */
        ~FLandscapeWidget() override;

    public:
        /**
         * @brief 높이맵 선택기에 필요한 작업 공간의 에셋 서비스를 연결합니다.
         * @param[in] Catalog 선택 가능한 텍스처를 찾을 에셋 카탈로그입니다.
         * @param[in] Thumbnails 에셋 미리보기를 제공하는 썸네일 캐시입니다.
         */
        void SetAssetServices(Editor::FEditorAssetCatalog& Catalog, Editor::FAssetThumbnailCache& Thumbnails);

    private:
        /**
         * @brief 지형 설정과 생성 버튼을 표시하고 마지막 생성 오류를 출력합니다.
         * @param[in] DeltaTime 호출 규약의 프레임 경과 시간입니다. 이 위젯에서는 사용하지 않습니다.
         */
        void DrawContent(float DeltaTime) override;

    private:
        Editor::FEditorAssetCatalog* mAssetCatalog{}; ///< 높이맵을 조회하는 에셋 카탈로그의 비소유 주소입니다.
        Editor::FAssetThumbnailCache* mThumbnails{}; ///< 높이맵 선택용 썸네일 캐시의 비소유 주소입니다.
        Editor::FAssetPicker mAssetPicker{}; ///< 높이맵 텍스처 선택 상태를 관리합니다.
        Editor::FLandscapeCreateSettings mSettings{}; ///< 현재 폼에서 입력한 지형 생성 설정입니다.
        Core::FString mError{}; ///< 화면에 표시할 마지막 지형 생성 오류입니다.
    };
}
