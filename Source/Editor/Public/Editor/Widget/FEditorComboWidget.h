/**
 * @file
 * @brief 목록의 항목을 선택하는 편집기 콤보 상자를 선언합니다.
 * @ingroup Editor
 */

#pragma once

#include "Editor/Widget/FEditorWidget.h"

#include <imgui.h>
#include <span>

namespace Editor {
    /** @brief 선택 미리보기와 콜백으로 그리는 팝업 항목을 제공하는 콤보 상자입니다. */
    class FEditorComboWidget final : public Editor::FEditorWidget {
    public:
        /**
         * @brief 콤보 상자의 레이블, 현재 표시값과 항목 그리기를 구성합니다.
         * @param[in] Label 화면에 표시할 레이블과 위젯 ID입니다.
         * @param[in] Preview 팝업이 닫혀 있을 때 표시하는 값입니다.
         * @param[in] DrawItems 팝업의 선택지를 그리는 함수입니다.
         * @param[in] Flags ImGui 콤보 상자의 표시 옵션입니다.
         */
        FEditorComboWidget(Core::FString Label, Core::FString Preview, std::function<void()> DrawItems, ImGuiComboFlags Flags = 0);
        /** @brief 팝업 항목 콜백과 표시 상태를 해제합니다. */
        ~FEditorComboWidget() override = default;

    public:
        /**
         * @brief 한 프레임 동안 콤보 상자를 그리고 열렸을 때 항목 콜백을 호출합니다.
         * @param[in] Label 위젯 레이블과 ID입니다.
         * @param[in] Preview 닫힌 콤보 상자의 표시값입니다.
         * @param[in] DrawItems 열린 팝업에서 선택지를 그리는 함수입니다.
         * @param[in] Flags ImGui 콤보 상자의 표시 옵션입니다.
         */
        static void DrawPopup(const char* Label, const char* Preview, std::function<void()> DrawItems, ImGuiComboFlags Flags = 0);
        /**
         * @brief 항목 목록을 콤보 상자로 표시해 정수 선택 인덱스를 편집합니다.
         * @param[in] Label 위젯 레이블과 ID입니다.
         * @param[in,out] SelectedIndex 현재 선택이며 다른 항목을 고르면 해당 인덱스로 바뀝니다.
         * @param[in] Items 표시할 문자열 목록입니다.
         * @return 사용자가 다른 항목을 선택했으면 true입니다.
         */
        static bool EditIndex(const char* Label, int& SelectedIndex, std::span<const char* const> Items);

    private:
        /**
         * @brief 현재 미리보기와 옵션으로 콤보 상자를 그리고 열린 경우 항목을 그립니다.
         * @param[in] DeltaTime 프레임 경과 시간이며 콤보 상자는 사용하지 않습니다.
         */
        void DrawContent(float DeltaTime) override;

    private:
        Core::FString mLabel{}; ///< 콤보 상자에 표시할 레이블 및 내부 ID입니다.
        Core::FString mPreview{}; ///< 닫힌 콤보 상자에서 표시할 선택값입니다.
        std::function<void()> mDrawItems{}; ///< 열린 팝업에 선택지를 그리는 콜백입니다.
        ImGuiComboFlags mFlags{}; ///< ImGui 콤보 상자의 표시 옵션입니다.
    };
}
