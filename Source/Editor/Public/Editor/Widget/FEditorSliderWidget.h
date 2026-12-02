/**
 * @file
 * @brief 범위를 갖는 수치 값을 편집하는 슬라이더 위젯을 선언합니다.
 * @ingroup Editor
 */

#pragma once

#include "Editor/Widget/FEditorWidget.h"

#include <imgui.h>
#include <span>

namespace Editor {
    /** @brief 선언한 범위에서 하나 이상의 실수 값을 슬라이더 또는 드래그 컨트롤로 편집합니다. */
    class FEditorSliderWidget final : public Editor::FEditorWidget {
    public:
        /**
         * @brief 읽기·쓰기 콜백에 연결한 실수 슬라이더를 생성합니다.
         * @param[in] Id 위젯을 구분할 이름입니다.
         * @param[in] Label 컨트롤 옆에 표시할 레이블입니다.
         * @param[in] Minimum 편집 범위의 최솟값입니다.
         * @param[in] Maximum 편집 범위의 최댓값입니다. Minimum보다 작으면 Minimum을 사용합니다.
         * @param[in] Getter 현재 값을 읽는 함수입니다.
         * @param[in] Setter 편집한 값을 쓰는 함수입니다.
         * @param[in] Format ImGui가 숫자를 표시할 때 쓰는 서식입니다.
         */
        FEditorSliderWidget(Core::FString Id, Core::FString Label, float Minimum, float Maximum, std::function<float()> Getter, std::function<void(float)> Setter, Core::FString Format = "%.3f");
        /** @brief 슬라이더가 저장한 입력 바인딩을 해제합니다. */
        ~FEditorSliderWidget() override;

    private:
        FEditorSliderWidget(const char* Label, Int32& Value, Int32 Minimum, Int32 Maximum, float Speed);

        /**
         * @brief 연속된 가변 값에 바로 연결하는 일회성 슬라이더를 구성합니다.
         * @param[in] Label 컨트롤에 표시할 레이블과 ID입니다.
         * @param[in,out] Values 이번 그리기에서 수정할 값의 배열 뷰입니다.
         * @param[in] Minimum 편집 범위의 최솟값입니다.
         * @param[in] Maximum 편집 범위의 최댓값입니다.
         * @param[in] Format 숫자 표시 서식입니다.
         * @param[in] DragSpeed 양수이면 드래그 속도로 쓰고 0 이하면 슬라이더를 사용합니다.
         * @param[in] Flags ImGui 숫자 컨트롤에 전달할 옵션입니다.
         */
        FEditorSliderWidget(const char* Label, std::span<float> Values, float Minimum, float Maximum, const char* Format, float DragSpeed, ImGuiSliderFlags Flags);

    public:
        static bool DragInteger(const char* Label, Int32& Value, Int32 Minimum = 0, Int32 Maximum = 0, float Speed = 1.0f);

        /**
         * @brief 실수 변수 하나를 슬라이더 또는 드래그 컨트롤로 편집합니다.
         * @param[in] Label 컨트롤 레이블과 ID입니다.
         * @param[in,out] Value 그리기에 표시하고 편집할 실수입니다.
         * @param[in] Minimum 편집 범위의 최솟값입니다.
         * @param[in] Maximum 편집 범위의 최댓값입니다.
         * @param[in] Format 숫자 표시 서식입니다.
         * @param[in] DragSpeed 양수이면 드래그 속도로 쓰고 0 이하면 슬라이더를 사용합니다.
         * @param[in] Flags ImGui 숫자 컨트롤 옵션입니다.
         * @return ImGui가 값 변경을 보고했으면 true입니다.
         */
        static bool EditValue(const char* Label, float& Value, float Minimum, float Maximum, const char* Format = "%.3f", float DragSpeed = 0.0f, ImGuiSliderFlags Flags = 0);
        /**
         * @brief 연속된 실수 값을 성분별 슬라이더 또는 드래그 컨트롤로 편집합니다.
         * @param[in] Label 컨트롤 레이블과 ID입니다.
         * @param[in,out] Values 편집할 실수 성분의 배열 뷰입니다.
         * @param[in] Minimum 각 성분의 편집 범위 최솟값입니다.
         * @param[in] Maximum 각 성분의 편집 범위 최댓값입니다.
         * @param[in] Format 숫자 표시 서식입니다.
         * @param[in] DragSpeed 양수이면 드래그 속도로 쓰고 0 이하면 슬라이더를 사용합니다.
         * @param[in] Flags ImGui 숫자 컨트롤 옵션입니다.
         * @return ImGui가 하나 이상의 값 변경을 보고했으면 true입니다.
         */
        static bool EditValue(const char* Label, std::span<float> Values, float Minimum, float Maximum, const char* Format = "%.3f", float DragSpeed = 0.0f, ImGuiSliderFlags Flags = 0);

        /**
         * @brief 슬라이더와 드래그 컨트롤 중 사용할 방식을 설정합니다.
         * @param[in] Speed 양수는 드래그 속도이고 0 이하는 슬라이더를 선택합니다.
         */
        void SetDragSpeed(float Speed);
        /**
         * @brief 현재 ImGui 항목 너비와 레이블을 기준으로 배치 크기를 계산합니다.
         * @return 입력 영역과 레이블을 포함한 가로·세로 크기입니다.
         */
        FVector2 ComputeDesiredSize() const override;

    private:
        /**
         * @brief 값의 개수와 드래그 속도에 맞는 숫자 컨트롤을 그리고 변경 여부를 기록합니다.
         * @param[in] DeltaTime 프레임 경과 시간이며 숫자 컨트롤은 사용하지 않습니다.
         */
        void DrawContent(float DeltaTime) override;
        /** @brief 콜백 방식의 유한한 변경값을 범위 안으로 제한해 쓰기 콜백에 전달합니다. */
        void AfterDraw() override;

    private:
        Core::FString mLabel{}; ///< 입력 레이블과 내부 ID입니다.
        Core::FString mFormat{}; ///< ImGui 숫자 표시 서식입니다.
        std::function<float()> mGetter{}; ///< 원본의 현재 값을 읽는 콜백입니다.
        std::function<void(float)> mSetter{}; ///< 편집한 값을 원본에 기록하는 콜백입니다.
        std::span<float> mValues{}; ///< 일회성 편집에서 직접 수정하는 실수 성분의 배열 뷰입니다.
        Int32* mIntegerValue{};
        Int32 mIntegerMinimum{};
        Int32 mIntegerMaximum{};
        float mMinimum{}; ///< 편집 범위의 최솟값입니다.
        float mMaximum{}; ///< 편집 범위의 최댓값입니다.
        float mDragSpeed{}; ///< 양수이면 드래그 속도입니다. 0이면 슬라이더를 사용합니다.
        float mEditedValue{}; ///< 콜백에 연결한 단일 수치의 임시 편집값입니다.
        ImGuiSliderFlags mFlags{ImGuiSliderFlags_AlwaysClamp}; ///< ImGui 슬라이더 또는 드래그에 전달하는 옵션입니다.
        bool mChanged{}; ///< 이번 그리기에서 숫자 변경을 보고했는지 나타냅니다.
    };
}
