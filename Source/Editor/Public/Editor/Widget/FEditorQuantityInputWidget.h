/**
 * @file
 * @brief 단위를 표시하고 물리량을 편집하는 입력 위젯을 선언합니다.
 * @ingroup Editor
 */

#pragma once

#include "Core/Literals/QuantityUnits.h"
#include "Editor/Widget/FEditorWidget.h"

namespace Editor {
    /** @brief 기본 단위 값을 선택한 표시 단위로 편집하고 결과를 다시 기본 단위 값으로 반환합니다. */
    class FEditorQuantityInputWidget final : public Editor::FEditorWidget {
    public:
        /**
         * @brief 현재 물리량과 표시 단위로 수치 입력을 생성합니다.
         * @param[in] Label 수치 앞에 표시할 레이블과 위젯 ID입니다.
         * @param[in] BaseValue 엔진 기본 단위로 표현한 물리량입니다.
         * @param[in] Unit 표시 및 텍스트 해석에 사용하는 단위입니다.
         */
        FEditorQuantityInputWidget(Core::FString Label, float BaseValue, const Core::FQuantityUnit& Unit);
        /** @brief 현재 그리기에서 보관한 물리량 편집 상태를 해제합니다. */
        ~FEditorQuantityInputWidget() override = default;

    public:
        /**
         * @brief 한 프레임 동안 물리량 입력을 그려 유효한 새 값이 있으면 원본을 갱신합니다.
         * @param[in] Label 입력 레이블과 ID입니다.
         * @param[in,out] BaseValue 표시하고 수정할 기본 단위 값입니다.
         * @param[in] Unit 표시 단위와 입력 차원입니다.
         * @return 기본 단위 값이 바뀌었으면 true입니다.
         */
        static bool EditValue(const char* Label, float& BaseValue, const Core::FQuantityUnit& Unit);

        /**
         * @brief 마지막 그리기에서 유효하게 편집된 값을 조회합니다.
         * @return 기본 단위의 편집 결과입니다. 편집하지 않았거나 변환에 실패하면 std::nullopt입니다.
         */
        std::optional<float> GetEditedValue() const;
        /**
         * @brief 여러 대상으로부터 읽은 값이 서로 다른 상태를 표시합니다.
         * @param[in] Mixed 값이 서로 다를 때 true입니다.
         */
        void SetMixedValue(bool Mixed);
        /**
         * @brief 수치 항목에 축 식별용 색상 마커를 지정합니다.
         * @param[in] Color ImGui의 패킹된 색상 값입니다. 0이면 마커를 표시하지 않습니다.
         */
        void SetAxisColor(Uint32 Color);
        /**
         * @brief 단위를 숫자 안의 접미사로 표시할지 지정합니다.
         * @param[in] Inline true이면 접미사, false이면 별도 단위 영역을 사용합니다.
         */
        void SetInlineUnit(bool Inline);
        /**
         * @brief 현재 입력 너비와 레이블을 기준으로 배치 크기를 계산합니다.
         * @return 입력과 레이블을 포함한 가로·세로 크기입니다.
         */
        FVector2 ComputeDesiredSize() const override;

    private:
        /**
         * @brief 기본 단위 값을 표시 단위로 변환하고 입력 및 단위 레이블을 배치합니다.
         * @param[in] DeltaTime 프레임 경과 시간이며 물리량 입력은 사용하지 않습니다.
         */
        void DrawContent(float DeltaTime) override;
        /**
         * @brief 수치 드래그 또는 텍스트 입력을 처리하고 유효한 편집 결과를 기본 단위로 기록합니다.
         * @param[in] Width 숫자 입력의 가로 폭입니다.
         * @param[in] Number 표시 단위로 변환한 현재 숫자입니다.
         */
        void DrawNumber(float Width, float Number);
        /**
         * @brief 숫자 입력 옆에 별도 단위 표식을 그립니다.
         * @param[in] Width 단위 표식의 너비입니다.
         * @param[in] Gap 숫자 입력과 단위 표식 사이의 거리입니다.
         */
        void DrawUnit(float Width, float Gap) const;

    private:
        float mBaseValue{}; ///< 현재 표시하는 기본 단위 값입니다.
        Core::FQuantityUnit mUnit{}; ///< 표시, 드래그 변환 및 입력 해석에 적용하는 단위입니다.
        std::optional<float> mEditedValue{}; ///< 마지막에 편집한 기본 단위 값입니다.
        Uint32 mAxisColor{}; ///< 축 마커에 사용하는 ImGui 색상입니다.
        bool mMixedValue{}; ///< 여러 선택 대상의 값이 서로 다름을 표시합니다.
        bool mInlineUnit{}; ///< 단위를 별도 표식 대신 숫자의 접미사로 표시할지 지정합니다.
    };
}
