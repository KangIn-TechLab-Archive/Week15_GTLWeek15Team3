#pragma once

#include "Editor/Widget/FEditorWidget.h"

#include <imgui.h>
#include <span>

namespace Editor {
    class FEditorNumberInputWidget final : public Editor::FEditorWidget {
    private:
        FEditorNumberInputWidget(const char* Label, void* Values, ImGuiDataType Type, int Count, const char* Format);

    public:
        static bool EditValue(const char* Label, Int32& Value);
        static bool EditValue(const char* Label, std::span<Int32> Values);
        static bool EditValue(const char* Label, std::span<float> Values, const char* Format = "%.3f");

    private:
        void DrawContent(float DeltaTime) override;

    private:
        Core::FString mLabel{};
        void* mValues{};
        ImGuiDataType mType{};
        int mCount{};
        const char* mFormat{};
        bool mChanged{};
    };
}
