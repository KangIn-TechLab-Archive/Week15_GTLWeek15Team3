/**
 * @file
 * @brief 편집 월드의 컨텍스트를 참조하는 위젯의 공통 인터페이스를 선언합니다.
 * @ingroup Editor
 */

#pragma once

#include "Editor/Widget/FEditorWidget.h"

namespace Editor {
    class FEditorContext;

    /** @brief 현재 편집 컨텍스트의 비소유 연결을 갖고 콘텐츠 영역에 그리는 위젯 기반입니다. */
    class FEditorContextWidget : public Editor::FEditorWidget {
    public:
        /**
         * @brief 편집 컨텍스트와 위젯 ID를 연결합니다.
         * @param[in] Context 연결할 편집 컨텍스트의 비소유 주소입니다.
         * @param[in] Id 위젯을 구분하는 이름입니다.
         */
        FEditorContextWidget(Editor::FEditorContext* Context, Core::FString Id);
        /** @brief 편집 컨텍스트를 사용한 위젯을 소멸시킵니다. */
        ~FEditorContextWidget() override;

    public:
        /**
         * @brief 위젯이 사용하는 편집 컨텍스트를 조회합니다.
         * @return 연결된 컨텍스트의 비소유 주소입니다.
         */
        Editor::FEditorContext* GetEditorContext() const;
        /**
         * @brief 위젯이 사용할 편집 컨텍스트를 교체합니다.
         * @param[in] Context 새 편집 컨텍스트의 비소유 주소입니다.
         */
        void SetEditorContext(Editor::FEditorContext* Context);
        /**
         * @brief 위젯이 부모의 콘텐츠 영역을 사용함을 표시합니다.
         * @return 항상 true입니다.
         */
        bool UsesContentRegion() const override;

    private:
        Editor::FEditorContext* mContext{}; ///< 현재 연결된 편집 컨텍스트의 비소유 주소입니다.
    };
}
