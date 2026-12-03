#include "Editor/Widget/FEditorSectionWidget.h"

using namespace Editor;

FEditorSectionWidget::FEditorSectionWidget(const char* Label, ImGuiTreeNodeFlags Flags)
	: FEditorWidget{Label},
	  mLabel{Core::FString{Label} + "###Header"},
	  mFlags{Flags} {
}

bool FEditorSectionWidget::DrawHeader(const char* Label, ImGuiTreeNodeFlags Flags) {
    FEditorSectionWidget Section{Label, Flags};
    Section.Draw(0.0f);

    return Section.mExpanded;
}

void FEditorSectionWidget::DrawContent(float) {
    mExpanded = ImGui::CollapsingHeader(mLabel.c_str(), mFlags);
}
