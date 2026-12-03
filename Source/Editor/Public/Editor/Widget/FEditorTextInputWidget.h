/**
 * @file
 * @brief 텍스트 값 입력과 변경 알림을 연결하는 위젯을 선언합니다.
 * @ingroup Editor
 */

#pragma once

#include "Editor/Widget/FEditorWidget.h"

#include <span>
#include <string_view>
#include <vector>

namespace Editor {
    /** @brief 편집 버퍼와 선택적인 값 바인딩을 갖고 변경과 Enter 제출을 알리는 텍스트 입력입니다. */
    class FEditorTextInputWidget final : public Editor::FEditorWidget {
    public:
        /**
         * @brief 입력 버퍼, 레이블 및 값 바인딩을 초기화합니다.
         * @param[in] Id 위젯을 구분할 이름입니다.
         * @param[in] Label 입력란 옆에 표시할 레이블입니다.
         * @param[in] Hint 값이 비었을 때 표시할 안내 텍스트입니다.
         * @param[in] Getter 원본의 현재 텍스트를 읽는 선택적 함수입니다.
         * @param[in] Setter 편집한 텍스트를 저장하는 선택적 함수입니다.
         * @param[in] Capacity 종결 문자를 포함한 버퍼의 최대 바이트 수입니다. 최솟값은 2입니다.
         */
        FEditorTextInputWidget(Core::FString Id, Core::FString Label, Core::FString Hint = {}, std::function<Core::FString()> Getter = {}, std::function<void(const Core::FString&)> Setter = {}, Index_t Capacity = 1024);
        /** @brief 텍스트 버퍼와 입력 콜백을 해제합니다. */
        ~FEditorTextInputWidget() override;

    private:
        FEditorTextInputWidget(const char* Label, std::span<char> Buffer, const char* Hint);

    public:
        static bool EditValue(const char* Label, std::span<char> Buffer, const char* Hint = "");

        /**
         * @brief 현재 입력 버퍼의 내용을 조회합니다.
         * @return 위젯 내부 버퍼를 가리키는 비소유 문자열 뷰입니다.
         */
        std::string_view GetText() const;
        /**
         * @brief 입력 버퍼를 지정한 텍스트로 교체합니다.
         * @param[in] Text 복사할 텍스트입니다. 버퍼를 넘는 바이트는 잘립니다.
         */
        void SetText(std::string_view Text);
        /**
         * @brief Enter로 입력을 제출했을 때 호출할 함수를 설정합니다.
         * @param[in] Handler 제출한 텍스트를 받는 새 콜백입니다.
         */
        void SetCommittedHandler(std::function<void(const Core::FString&)> Handler);
        /**
         * @brief 현재 입력 너비와 레이블 폭을 사용해 배치 크기를 계산합니다.
         * @return 입력란과 레이블을 포함한 가로·세로 크기입니다.
         */
        FVector2 ComputeDesiredSize() const override;

    private:
        /**
         * @brief 입력에 포커스가 없을 때 원본과 동기화한 뒤 변경과 제출을 수집합니다.
         * @param[in] DeltaTime 프레임 경과 시간이며 텍스트 입력은 사용하지 않습니다.
         */
        void DrawContent(float DeltaTime) override;
        /** @brief 그리기 범위를 닫은 뒤 편집 변경과 Enter 제출을 각각 등록된 콜백에 전달합니다. */
        void AfterDraw() override;

    private:
        Core::FString mLabel{}; ///< 입력 레이블과 내부 위젯 ID입니다.
        Core::FString mHint{}; ///< 입력이 비어 있을 때 표시할 안내 텍스트입니다.
        std::function<Core::FString()> mGetter{}; ///< 편집하지 않을 때 버퍼를 동기화할 원본 값을 읽습니다.
        std::function<void(const Core::FString&)> mSetter{}; ///< 버퍼가 편집되었을 때 원본 값을 갱신합니다.
        std::function<void(const Core::FString&)> mCommitted{}; ///< Enter로 제출한 텍스트를 받는 콜백입니다.
        std::vector<char> mBuffer{}; ///< 종결 문자를 포함한 가변 텍스트 입력 버퍼입니다.
        std::span<char> mExternalBuffer{};
        bool mChanged{}; ///< 이번 프레임에 ImGui가 입력 변경을 보고했는지 나타냅니다.
        bool mSubmitted{}; ///< 이번 프레임에 Enter로 입력을 제출했는지 나타냅니다.
    };
}
