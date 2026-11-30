/**
 * @file
 * @brief 편집기 모달 메시지와 사용자 응답 콜백의 인터페이스를 선언합니다.
 * @ingroup Editor
 */

#pragma once

#include "Core/Types.h"
#include <functional>

namespace Editor {

    class FMessageBox {
    public:
        struct FSavePrompt {
            Core::FString mTitle{};
            Core::FString mMessage{};
            std::function<bool()> mSave{};
            std::function<bool()> mDiscard{};
        };

    private:
        /** @brief 미저장 변경을 확인하는 대화상자에서 받은 사용자 응답입니다. */
        enum class EChoice {
            None, ///< 사용자가 아직 응답을 선택하지 않았습니다.
            Save, ///< 변경 내용을 저장한 후 보류된 작업을 계속합니다.
            Discard, ///< 변경 내용을 버리고 보류된 작업을 계속합니다.
            Cancel ///< 보류된 작업을 취소합니다.
        };

    public:
        void Show(Core::FString Title, Core::FString Message);
        void ConfirmSave(Core::TArray<FSavePrompt> Prompts, std::function<void()> Action);

        bool IsOpen() const;
        void Draw();
        void Reset();

    private:
        EChoice DrawButtons(bool CanSave) const;
        void HandleChoice(EChoice Choice);

    private:
        Core::TArray<FSavePrompt> mPrompts{};
        Core::TArray<std::function<bool()>> mDiscards{};
        std::function<void()> mAction{};
        Index_t mPromptIndex{};
        bool mAcknowledgement{};
    };

}
