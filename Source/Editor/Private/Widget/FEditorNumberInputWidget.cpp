#include "Editor/Widget/FEditorNumberInputWidget.h"

using namespace Editor;

FEditorNumberInputWidget::FEditorNumberInputWidget(const char* Label, void* Values, ImGuiDataType Type, int Count, const char* Format)
	: FEditorWidget{Label},
	  mLabel{Core::FString{Label} + "###Value"},
	  mValues{Values},
	  mType{Type},
	  mCount{Count},
	  mFormat{Format} {
}

bool FEditorNumberInputWidget::EditValue(const char* Label, Int32& Value) {
    return EditValue(Label, std::span<Int32>{&Value, 1});
}

bool FEditorNumberInputWidget::EditValue(const char* Label, std::span<Int32> Values) {
    FEditorNumberInputWidget Input{Label, Values.data(), ImGuiDataType_S32, static_cast<int>(Values.size()), "%d"};
    Input.Draw(0.0f);

    return Input.mChanged;
}

bool FEditorNumberInputWidget::EditValue(const char* Label, std::span<float> Values, const char* Format) {
    FEditorNumberInputWidget Input{Label, Values.data(), ImGuiDataType_Float, static_cast<int>(Values.size()), Format};
    Input.Draw(0.0f);

    return Input.mChanged;
}

void FEditorNumberInputWidget::DrawContent(float) {
    if (mCount == 1) {
        mChanged = ImGui::InputScalar(mLabel.c_str(), mType, mValues, nullptr, nullptr, mFormat);
    } else if (mCount > 1) {
        mChanged = ImGui::InputScalarN(mLabel.c_str(), mType, mValues, mCount, nullptr, nullptr, mFormat);
    }
}
