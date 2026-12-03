#pragma once

#include "Editor/Widget/FEditorWidget.h"

struct FVector4;

namespace Editor {
    class FEditorColorInputWidget final : public Editor::FEditorWidget {
    private:
        FEditorColorInputWidget(const char* Label, FVector4& Value);

    public:
        static bool EditValue(const char* Label, FVector4& Value);

    private:
        void DrawContent(float DeltaTime) override;

    private:
        Core::FString mLabel{};
        FVector4& mValue;
        bool mChanged{};
    };
}
