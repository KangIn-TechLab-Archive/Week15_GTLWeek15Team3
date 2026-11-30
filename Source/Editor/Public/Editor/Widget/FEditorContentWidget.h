/**
 * @file
 * @brief 에디터 콘텐츠에 연결되는 위젯의 공통 인터페이스를 선언합니다.
 * @ingroup Editor
 */

#pragma once

#include "Editor/Widget/FEditorWidget.h"

namespace Editor {
    /** @brief 호출자가 제공한 콘텐츠 그리기와 크기 계산 콜백을 위젯에 연결합니다. */
    class FEditorContentWidget final : public Editor::FEditorWidget {
    public:
        /**
         * @brief 콘텐츠 위젯의 그리기 및 배치 동작을 구성합니다.
         * @param[in] Id 위젯을 구분하는 이름입니다.
         * @param[in] Content 프레임 경과 시간을 받아 콘텐츠를 그리는 콜백입니다.
         * @param[in] DesiredSize 콘텐츠가 원하는 가로·세로 크기를 계산하는 선택적 콜백입니다.
         * @param[in] ContentRegion 부모의 콘텐츠 영역을 사용하는지 지정합니다.
         */
        FEditorContentWidget(Core::FString Id, std::function<void(float)> Content, std::function<FVector2()> DesiredSize = {}, bool ContentRegion = true);
        /** @brief 이 위젯에 연결한 콜백을 해제합니다. */
        ~FEditorContentWidget() override;

    public:
        /**
         * @brief 콘텐츠에 연결된 크기 콜백을 평가합니다.
         * @return 콜백이 계산한 가로·세로 크기입니다. 콜백이 없으면 기반 크기를 반환합니다.
         */
        FVector2 ComputeDesiredSize() const override;
        /**
         * @brief 콘텐츠가 부모의 콘텐츠 영역을 사용하는지 확인합니다.
         * @return 생성 시 콘텐츠 영역 사용이 설정되었으면 true입니다.
         */
        bool UsesContentRegion() const override;

    private:
        /**
         * @brief 콘텐츠 그리기 콜백에 프레임 시간과 함께 실행을 전달합니다.
         * @param[in] DeltaTime 콘텐츠 콜백에 전달할 프레임 경과 시간입니다.
         */
        void DrawContent(float DeltaTime) override;

    private:
        std::function<void(float)> mContent{}; ///< 콘텐츠를 그리는 콜백입니다.
        std::function<FVector2()> mDesiredSize{}; ///< 콘텐츠가 원하는 크기를 계산하는 콜백입니다.
        bool mContentRegion{}; ///< 부모의 콘텐츠 영역을 사용하는지 나타냅니다.
    };
}
