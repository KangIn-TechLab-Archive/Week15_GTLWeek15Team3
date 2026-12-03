#pragma once

#include "Editor/Widget/FEditorWidget.h"

#include <imgui.h>

namespace Editor {
    class FEditorSectionWidget final : public Editor::FEditorWidget {
    private:
        FEditorSectionWidget(const char* Label, ImGuiTreeNodeFlags Flags);

    public:
        static bool DrawHeader(const char* Label, ImGuiTreeNodeFlags Flags = 0);

    private:
        void DrawContent(float DeltaTime) override;

    private:
        Core::FString mLabel{};
        ImGuiTreeNodeFlags mFlags{};
        bool mExpanded{};
    };
}
