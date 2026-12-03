/**
 * @file
 * @brief 곡선 키를 표시하고 상호작용을 받는 편집기 위젯을 선언합니다.
 * @ingroup Editor
 */

#pragma once

#include "Core/Math/FVector4.h"
#include "Engine/Curves/FFloatCurveKey.h"

#include <optional>

namespace Editor {

    /** @brief 곡선과 키를 그리고 보간 설정, 선택, 드래그 및 표시 범위를 편집합니다. */
    class FCurveEditorWidget final {
    public:
        /** @brief 그리기에서 키 편집과 시간 범위에 적용할 옵션입니다. */
        struct FOptions {
            bool mEditable{true}; ///< 키를 수정할 수 있는지 지정합니다.
            std::optional<float> mMinimumTime{}; ///< 키 편집 시 선택적으로 적용하는 최소 시간입니다.
            Uint32 mColor{}; ///< 곡선을 그리는 데 사용할 색상입니다.
        };

    public:
        /**
         * @brief 지정한 ID로 독립적인 곡선 편집 상태를 생성합니다.
         * @param[in] Id 이 곡선 위젯을 구분할 이름입니다.
         */
        explicit FCurveEditorWidget(Core::FString Id);

    public:
        /**
         * @brief 곡선을 화면에 맞추는 버튼을 그립니다.
         * @param[in] Enabled 범위 맞춤 조작을 허용하는지 지정합니다.
         */
        void DrawFitButton(bool Enabled);
        /**
         * @brief 현재 곡선의 키와 그래프를 표시하고 편집이 발생하면 변경 사본을 반환합니다.
         * @param[in] Keys 표시하고 편집할 원본 키 배열입니다.
         * @param[in] Options 편집 허용, 시간 하한과 색상 설정입니다.
         * @return 변경된 키 배열입니다. 값이 바뀌지 않으면 std::nullopt입니다.
         */
        std::optional<Core::TArray<Engine::FFloatCurveKey>> Draw(const Core::TArray<Engine::FFloatCurveKey>* Keys, const Editor::FCurveEditorWidget::FOptions& Options);
        /** @brief 키 선택을 비우고 곡선 표시 범위를 다시 계산하도록 설정합니다. */
        void Reset();

    private:
        /** @brief 저장한 표시 범위를 비워 다음 그래프 그리기에서 곡선에 맞춥니다. */
        void FitView();
        /**
         * @brief 선택한 키의 시간, 값과 보간 설정을 입력 위젯으로 편집합니다.
         * @param[in,out] Keys 선택한 키와 이웃 키를 조회하고 편집할 배열입니다.
         * @param[in] Options 키 편집에 적용할 옵션입니다.
         * @return 편집 컨트롤에서 키 설정을 변경했으면 true입니다.
         */
        bool DrawKeyControls(Core::TArray<Engine::FFloatCurveKey>& Keys, const Editor::FCurveEditorWidget::FOptions& Options);
        /**
         * @brief 현재 표시 범위에 곡선을 그리고 키 선택과 드래그를 처리합니다.
         * @param[in,out] Keys 그리기와 편집에 사용할 키 배열입니다.
         * @param[in] Options 편집 가능 여부와 곡선 표시 설정입니다.
         * @return 그래프 조작으로 키 배열이 바뀌었으면 true입니다.
         */
        bool DrawGraph(Core::TArray<Engine::FFloatCurveKey>* Keys, const Editor::FCurveEditorWidget::FOptions& Options);

    private:
        Core::FString mId{}; ///< 같은 창에서 곡선 위젯을 구분하는 이름입니다.
        Int32 mSelectedKey{-1}; ///< 선택한 키의 식별자입니다. 선택이 없으면 -1입니다.
        std::optional<FVector4> mViewRange{}; ///< 그래프 표시 범위입니다. 비어 있으면 곡선에 맞춰 계산합니다.
        bool mDraggingKey{}; ///< 선택한 키의 드래그가 진행 중인지 나타냅니다.
    };

}
