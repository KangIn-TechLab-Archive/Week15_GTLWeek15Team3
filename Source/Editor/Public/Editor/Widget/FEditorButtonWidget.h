/**
 * @file
 * @brief 편집기 버튼의 표시 옵션과 클릭 콜백을 선언합니다.
 * @ingroup Editor
 */

#pragma once

#include "Editor/Widget/FEditorWidget.h"
#include "Editor/EEditorIcon.h"

#include <imgui.h>
#include <optional>

namespace Editor {
    /** @brief 편집기 버튼을 그릴 ImGui 컨트롤과 스타일을 지정합니다. */
    enum class EEditorButtonStyle {
        Normal, ///< 일반 버튼입니다.
        Small, ///< 텍스트 한 줄 높이의 작은 버튼입니다.
        Icon, ///< 아이콘이 지정된 경우 아이콘으로 표시하는 버튼입니다.
        Label, ///< 텍스트 레이블 중심의 버튼입니다.
        Radio, ///< 선택 상태를 표시하는 라디오 버튼입니다.
        ArrowLeft, ///< 왼쪽을 가리키는 화살표 버튼입니다.
        Selectable, ///< 목록 행과 같이 선택 상태를 갖는 항목입니다.
        Invisible,
        MenuItem ///< 메뉴 안에서 표시할 명령 항목입니다.
    };

    /** @brief 일반 버튼, 선택 항목과 메뉴 항목을 같은 ID 및 클릭 인터페이스로 제공합니다. */
    class FEditorButtonWidget final : public Editor::FEditorWidget {
    public:
        /**
         * @brief 버튼의 ID, 레이블과 클릭 동작을 초기화합니다.
         * @param[in] Id 같은 컨테이너에서 버튼을 구분할 이름입니다.
         * @param[in] Label 버튼에 표시할 텍스트입니다.
         * @param[in] OnClicked 클릭이 처리되면 실행할 선택적 콜백입니다.
         */
        FEditorButtonWidget(Core::FString Id, Core::FString Label, std::function<void()> OnClicked = {});
        /** @brief 버튼이 보관하는 표시 상태와 클릭 콜백을 해제합니다. */
        ~FEditorButtonWidget() override;

    public:
        /**
         * @brief 버튼을 한 번 그려 이번 호출의 클릭 결과를 읽습니다.
         * @param[in] Label 버튼 텍스트와 ID입니다.
         * @param[in] Style 그릴 버튼 유형입니다.
         * @param[in] Selected 선택 강조에 사용할 상태입니다.
         * @param[in] Enabled 입력을 허용할지 지정합니다.
         * @return 이번 그리기에서 버튼이 눌렸으면 true입니다.
         */
        static bool Press(const char* Label, Editor::EEditorButtonStyle Style = Editor::EEditorButtonStyle::Normal, bool Selected = false, bool Enabled = true);
        static bool Press(const char* Label, const FVector2& Size, bool Selected = false);
        static void DrawHitArea(const char* Id, const FVector2& Size, ImGuiButtonFlags Flags = 0);

        /**
         * @brief 버튼에 다음으로 표시할 텍스트를 교체합니다.
         * @param[in] Label 버튼에 표시할 텍스트입니다.
         */
        void SetLabel(Core::FString Label);
        /**
         * @brief 아이콘을 지원하는 스타일에서 사용할 에디터 아이콘을 설정합니다.
         * @param[in] Icon 표시할 아이콘입니다.
         */
        void SetIcon(Editor::EEditorIcon Icon);
        /**
         * @brief 그리기에 사용할 버튼 유형을 설정합니다.
         * @param[in] Style 일반, 메뉴, 선택 항목 등 표시 유형입니다.
         */
        void SetStyle(Editor::EEditorButtonStyle Style);
        /**
         * @brief 지원하는 버튼 스타일에 드롭다운 표시를 지정합니다.
         * @param[in] Dropdown 화살표를 표시할지 지정합니다.
         */
        void SetDropdown(bool Dropdown);
        /**
         * @brief 버튼을 선택된 상태로 표시할지 설정합니다.
         * @param[in] Selected 적용할 선택 상태입니다.
         */
        void SetSelected(bool Selected);
        void SetSelectableFlags(ImGuiSelectableFlags Flags);
        /**
         * @brief 자동으로 계산한 버튼 크기를 축별로 재정의합니다.
         * @param[in] Size 원하는 가로·세로 크기입니다. 0 이하인 성분은 자동 계산합니다.
         */
        void SetSize(const FVector2& Size);
        /**
         * @brief 그리기 이후 클릭에 응답할 함수를 교체합니다.
         * @param[in] Handler 새 클릭 콜백입니다. 빈 함수로 기존 콜백을 해제합니다.
         */
        void SetClickedHandler(std::function<void()> Handler);
        /**
         * @brief 마지막 콘텐츠 그리기의 클릭 결과를 조회합니다.
         * @return 마지막 그리기에서 버튼이 눌렸으면 true입니다.
         */
        bool WasClicked() const;
        /**
         * @brief 레이블과 장식, 스타일 및 명시적으로 설정한 크기로 버튼의 배치 크기를 계산합니다.
         * @return 버튼이 필요한 가로·세로 크기입니다.
         */
        FVector2 ComputeDesiredSize() const override;

    private:
        /**
         * @brief 현재 스타일로 버튼을 그려 클릭 결과를 기록합니다.
         * @param[in] DeltaTime 프레임 경과 시간이며 버튼은 사용하지 않습니다.
         */
        void DrawContent(float DeltaTime) override;
        /** @brief 클릭이 발생했고 콜백이 등록됐으면 그리기 범위를 닫은 뒤 콜백을 실행합니다. */
        void AfterDraw() override;

    private:
        Core::FString mLabel{}; ///< 버튼에 표시할 레이블입니다.
        std::function<void()> mOnClicked{}; ///< 클릭 시 그리기 이후에 실행할 동작입니다.
        std::optional<Editor::EEditorIcon> mIcon{}; ///< 지원하는 스타일에 표시할 아이콘입니다.
        Editor::EEditorButtonStyle mStyle{Editor::EEditorButtonStyle::Normal}; ///< 다음 그리기에서 사용할 버튼 유형입니다.
        FVector2 mSize{}; ///< 크기를 직접 지정할 때 사용하는 가로·세로 값입니다.
        ImGuiSelectableFlags mSelectableFlags{};
        ImGuiButtonFlags mButtonFlags{};
        bool mDropdown{}; ///< 지원하는 버튼에서 드롭다운 표시를 그릴지 지정합니다.
        bool mSelected{}; ///< 선택 표시를 지원하는 스타일의 선택 상태입니다.
        bool mClicked{}; ///< 마지막 콘텐츠 그리기에서 받은 버튼 클릭 결과입니다.
    };
}
