/**
 * @file
 * @brief 불리언 속성에 연결하는 편집기 체크 상자를 선언합니다.
 * @ingroup Editor
 */

#pragma once

#include "Editor/Widget/FEditorWidget.h"

namespace Editor {
    /** @brief 현재 불리언 값을 읽고 선택이 달라질 때만 갱신을 전달하는 체크 상자입니다. */
    class FEditorCheckBoxWidget final : public Editor::FEditorWidget {
    public:
        /**
         * @brief 체크 상자와 편집할 값의 읽기·쓰기 콜백을 연결합니다.
         * @param[in] Id 같은 그리기 범위에서 위젯을 구분할 이름입니다.
         * @param[in] Label 체크 상자 옆에 표시할 레이블입니다.
         * @param[in] Getter 현재 체크 상태를 읽는 함수입니다.
         * @param[in] Setter 변경된 체크 상태를 기록하는 함수입니다.
         */
        FEditorCheckBoxWidget(Core::FString Id, Core::FString Label, std::function<bool()> Getter, std::function<void(bool)> Setter);
        /** @brief 체크 상자의 값 바인딩을 해제합니다. */
        ~FEditorCheckBoxWidget() override;

    public:
        /**
         * @brief 불리언 변수에 일회성 체크 상자를 연결하여 그립니다.
         * @param[in] Label 위젯 레이블과 ID입니다.
         * @param[in,out] Value 체크 상자에 표시하고 입력으로 변경할 값입니다.
         * @return 사용자가 값을 바꿨으면 true입니다.
         */
        static bool EditValue(const char* Label, bool& Value);

        /**
         * @brief 체크 상자와 레이블에 필요한 가로·세로 크기를 계산합니다.
         * @return 현재 글꼴과 스타일을 반영한 위젯 크기입니다.
         */
        FVector2 ComputeDesiredSize() const override;

    private:
        /**
         * @brief 읽기와 쓰기 콜백이 모두 있으면 체크 상자를 그리고 편집 결과를 기록합니다.
         * @param[in] DeltaTime 프레임 경과 시간이며 체크 상자는 사용하지 않습니다.
         */
        void DrawContent(float DeltaTime) override;
        /** @brief 체크 상태가 바뀌었으면 그리기 범위를 닫은 뒤 쓰기 콜백을 호출합니다. */
        void AfterDraw() override;

    private:
        Core::FString mLabel{}; ///< 체크 상자 옆에 표시할 텍스트와 내부 ID입니다.
        std::function<bool()> mGetter{}; ///< 그리기 전에 원본 체크 상태를 읽는 콜백입니다.
        std::function<void(bool)> mSetter{}; ///< 새 체크 상태를 원본에 기록하는 콜백입니다.
        bool mEditedValue{}; ///< 원본에서 읽은 뒤 편집 UI에 전달하는 임시 값입니다.
        bool mChanged{}; ///< 이번 그리기에서 체크 상태가 바뀌었는지 나타냅니다.
    };
}
