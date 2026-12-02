#include "FMaterialInstanceEditorToolkit.h"
#include "Asset/UStaticMesh.h"
#include "Asset/UTexture2D.h"
#include "Editor/FAssetThumbnailCache.h"
#include "Editor/FEditorContext.h"
#include "Editor/FEditorToolkitHost.h"
#include "EditorStyle.h"
#include "Engine/FProject.h"
#include "Engine/PrimitiveMesh.h"
#include "Core/FilePath.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Viewer/FMeshViewerContent.h"

#include <algorithm>
#include <cmath>
#include <imgui.h>
#include <utility>

using namespace Editor;

namespace {
    float LinearToSrgb(float Value) {
        const float Linear{std::max(0.0f, Value)};

        return Linear <= 0.0031308f ? Linear * 12.92f : 1.055f * std::pow(Linear, 1.0f / 2.4f) - 0.055f;
    }

    float SrgbToLinear(float Value) {
        return Value <= 0.04045f ? Value / 12.92f : std::pow((Value + 0.055f) / 1.055f, 2.4f);
    }

    FVector4 ToDisplayColor(const FVector4& Linear) {
        return {LinearToSrgb(Linear.x), LinearToSrgb(Linear.y), LinearToSrgb(Linear.z), Linear.w};
    }
}

FMaterialInstanceEditorToolkit::FMaterialInstanceEditorToolkit(FEditorContext& Context, const std::filesystem::path& Path, Asset::UMaterialInstance& Instance, FEditorAssetCatalog& Catalog, FAssetThumbnailCache& Thumbnails, FMessageBox& Messages)
    : FAssetEditorToolkit{Path, Asset::EAssetType::MaterialInstance, "###MaterialInstanceEditor:" + Core::FilePath::ToGenericUtf8(Path)},
      mContext{Context},
      mCatalog{Catalog},
      mThumbnails{Thumbnails},
      mMessages{Messages},
      mInstance{&Instance},
      mOverrides{Instance.GetOverrides()},
      mPreviewMaterial{CoreUObject::NewObject<Asset::UMaterialInstance>()},
      mViewer{Context.GetRenderer(), Context.GetProject()->GetAssets(), true} {
    mPreviewMaterial->SetPreviewMeshGuid(Instance.GetPreviewMeshGuid());
    GetTab().SetIcon(EEditorIcon::Material, IM_COL32(64, 192, 64, 255));
    FEditorToolkitHost& Host{GetToolkitHost()};
    Host.SetDockSpaceName("MaterialInstancePreview");
    Host.AddWidget("Preview", "Viewport", [this](float) {
        DrawViewport();
    }, EEditorDockRegion::Center, false);
    Host.GetTabManager().FindTab("Preview")->SetWindowFlags(ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    Host.AddWidget("Parameters", "Parameters", [this](float) {
        DrawParameters();
    }, EEditorDockRegion::Details, false);
    GetTab().SetCanCloseHandler([this]() {
        return RequestTabClose();
    });
}

std::optional<FMessageBox::FSavePrompt> FMaterialInstanceEditorToolkit::GetClosePrompt() {
    if (!IsDirty()) {
        return {};
    }

    return FMessageBox::FSavePrompt{"Material Instance", "Save changes to " + Core::FilePath::ToUtf8(GetAssetPath().filename()) + "?", [this]() {
        return Save();
    }, [this]() {
        mOverrides = mInstance->GetOverrides();
        mColorEdit.reset();
        mPreviewMaterial->SetPreviewMeshGuid(mInstance->GetPreviewMeshGuid());
        if (auto* Content{static_cast<Viewer::FMeshViewerContent*>(mViewer.GetContent())}) {
            RestorePreviewMesh(*Content);
        }
        mError.clear();

        return true;
    }};
}

void FMaterialInstanceEditorToolkit::UpdateEditor(float) {
    GetTab().SetName(EditorStyle::TabIconPadding + Core::FilePath::ToUtf8(GetAssetPath().stem()) + (IsDirty() ? "*" : "") + "###MaterialInstanceEditor:" + Core::FilePath::ToGenericUtf8(GetAssetPath()));
}

void FMaterialInstanceEditorToolkit::HandleCommands() {
    if (IsDirty() && mContext.CanEditWorld() && GetTab().IsFocused() && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S)) {
        Save();
    }
}

void FMaterialInstanceEditorToolkit::DrawViewport() {
    Core::FString Error{};
    if (ApplyDraft(Error, true) && mViewer.GetContent() == nullptr) {
        if (mViewer.SetAsset(mPreviewMaterial.get(), Asset::EAssetType::MaterialInstance)) {
            RestorePreviewMesh(*static_cast<Viewer::FMeshViewerContent*>(mViewer.GetContent()));
        } else {
            Error = mViewer.GetError();
        }
    }

    if (!Error.empty()) {
        ImGui::TextWrapped("%s", Error.c_str());
    }

    auto* Content{static_cast<Viewer::FMeshViewerContent*>(mViewer.GetContent())};
    if (Content == nullptr) {
        return;
    }

    DrawViewportControls(*Content);
    if (!mPreviewMeshError.empty()) {
        ImGui::TextWrapped("%s", mPreviewMeshError.c_str());
    }

    const ImVec2 Size{ImGui::GetContentRegionAvail()};
    if (Size.x < 1.0f || Size.y < 1.0f) {
        return;
    }

    if (!mViewer.Resize(static_cast<Uint32>(Size.x), static_cast<Uint32>(Size.y))) {
        ImGui::TextUnformatted("Cannot resize the material viewport.");

        return;
    }

    ImGui::InvisibleButton("##PreviewViewport", Size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_MouseButtonRight);
    const bool Hovered{ImGui::IsItemHovered()};
    const ImGuiIO& Input{ImGui::GetIO()};
    Viewer::FViewerCamera& Camera{mViewer.GetCamera()};
    if (mNeedsFrame || (Hovered && !Input.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F))) {
        Camera = Viewer::FViewerCamera{};
        mNeedsFrame = !mViewer.Fit(1.15f);
    }

    if (ImGui::IsItemActive()) {
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f)) {
            Camera.Pan({Input.MouseDelta.x, Input.MouseDelta.y}, Size.y);
        } else if (ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f)) {
            Camera.Orbit({Input.MouseDelta.x, Input.MouseDelta.y});
        } else if (ImGui::IsMouseDragging(ImGuiMouseButton_Right, 0.0f)) {
            Camera.Zoom(-Input.MouseDelta.y * 0.04f);
        }
    }

    if (Hovered && Input.MouseWheel != 0.0f) {
        Camera.Zoom(Input.MouseWheel);
    }

    const ImVec2 Origin{ImGui::GetItemRectMin()};
    const ImVec2 End{ImGui::GetItemRectMax()};
    ImDrawList* DrawList{ImGui::GetWindowDrawList()};
    if (!mViewer.Render()) {
        DrawList->AddText(Origin, ImGui::GetColorU32(ImGuiCol_Text), "Cannot render the material viewport.");

        return;
    }

    const ImTextureRef Texture{static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(mViewer.GetNativeTexture()))};
    DrawList->AddImage(Texture, Origin, End);
}

void FMaterialInstanceEditorToolkit::DrawViewportControls(Viewer::FMeshViewerContent& Content) {
    const Core::FString Shape{mPreviewMeshPath.empty() ? Engine::PrimitiveName(mPreviewPrimitive) : "Custom"};
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Shape");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6.5f);
    if (ImGui::BeginCombo("##Shape", Shape.c_str())) {
        for (const Engine::EPrimitiveType Primitive : {Engine::EPrimitiveType::Sphere, Engine::EPrimitiveType::Cube, Engine::EPrimitiveType::Plane}) {
            const bool Selected{mPreviewMeshPath.empty() && mPreviewPrimitive == Primitive};
            if (ImGui::Selectable(Engine::PrimitiveName(Primitive).c_str(), Selected) && (!Selected || mPreviewMaterial->GetPreviewMeshGuid().IsValid())) {
                SetPreviewPrimitive(Content, Primitive, mPreviewMeshError);
            }
        }
        ImGui::EndCombo();
    }

    constexpr std::pair<Engine::EViewMode, const char*> Modes[]{{Engine::EViewMode::Lit, "Lit"}, {Engine::EViewMode::Unlit, "Unlit"}, {Engine::EViewMode::Wireframe, "Wireframe"}};
    const auto Mode{std::ranges::find(Modes, mViewMode, &std::pair<Engine::EViewMode, const char*>::first)};
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.0f);
    if (ImGui::BeginCombo("##ViewMode", Mode->second)) {
        for (const auto& [Value, Name] : Modes) {
            if (ImGui::Selectable(Name, Value == mViewMode)) {
                mViewMode = Value;
                mViewer.SetViewMode(Value);
            }
        }
        ImGui::EndCombo();
    }

    ImGui::SameLine();
    if (EditorStyle::Button("Reset View")) {
        mNeedsFrame = true;
    }

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Custom Mesh");
    ImGui::SameLine();
    Core::FString Path{mPreviewMeshPath};
    const Core::FString MeshName{Path.empty() ? "None" : Core::FilePath::ToUtf8(Core::FilePath::FromUtf8(Path).stem())};
    if (mPreviewMeshPicker.DrawCompact(mCatalog, mThumbnails, "##CustomMesh", MeshName.c_str(), Path, Asset::EAssetType::Mesh)) {
        if (Path.empty()) {
            SetPreviewPrimitive(Content, mPreviewPrimitive, mPreviewMeshError);
        } else {
            SetPreviewMesh(Content, Core::FilePath::FromUtf8(Path), mPreviewMeshError);
        }
    }
}

void FMaterialInstanceEditorToolkit::DrawParameters() {
    Asset::UMaterial* Parent{mInstance == nullptr ? nullptr : mInstance->GetParent()};
    if (Parent == nullptr || !Parent->GetMaterialGraph()) {
        DrawColorPicker({});
        ImGui::TextDisabled("The parent Material graph is unavailable.");

        return;
    }

    ImGui::Text("Parent  %s", Parent->GetName().c_str());
    ImGui::BeginDisabled(!mContext.CanEditWorld() || !IsDirty());
    if (ImGui::Button("Save")) {
        Save();
    }
    ImGui::EndDisabled();

    if (!mError.empty()) {
        ImGui::TextWrapped("%s", mError.c_str());
    }

    const auto& Program{Parent->GetMaterialGraphProgram()};
    const auto& Parameters{Program.mParameters};
    const bool HasTextureParameters{std::ranges::any_of(Program.mTextures, [](const Asset::FMaterialGraphTexture& Binding) {
        return Binding.mParameterId.IsValid();
    })};
    if (Parameters.empty() && !HasTextureParameters) {
        ImGui::TextDisabled("The parent graph has no connected parameters.");
    }

    bool OpenColorPicker{};
    ImGui::BeginDisabled(!mContext.CanEditWorld());
    if ((!Parameters.empty() || HasTextureParameters) && ImGui::BeginTable("##Parameters", 3, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Parameter", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Override", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableHeadersRow();

        for (const auto& Parameter : Parameters) {
            ImGui::PushID(Parameter.mId.ToString().c_str());
            auto* Override{DrawParameterRow(Parameter.mName, {Parameter.mId, Parameter.mType, Parameter.mDefaultValue})};
            const bool Enabled{Override != nullptr};
            ImGui::BeginDisabled(!Enabled);
            FVector4 Value{Enabled ? Override->mValue : Parameter.mDefaultValue};
            if (Parameter.mType == Asset::EMaterialExpression::ScalarParameter) {
                ImGui::SetNextItemWidth(-1.0f);
                if (ImGui::DragFloat("##Value", &Value.x, 0.01f) && Enabled) {
                    Override->mValue = Value;
                }
            } else {
                const bool Editing{mColorEdit && mColorEdit->mParameter == Parameter.mId};
                const FVector4 Display{ToDisplayColor(Editing ? mColorEdit->mValue : Value)};
                constexpr ImGuiColorEditFlags Flags{ImGuiColorEditFlags_AlphaPreviewHalf | ImGuiColorEditFlags_NoDragDrop};
                if (ImGui::ColorButton("##Color", {Display.x, Display.y, Display.z, Display.w}, Flags, {std::max(1.0f, ImGui::GetContentRegionAvail().x), ImGui::GetFrameHeight()}) && Enabled) {
                    mColorEdit = FColorEdit{Parameter.mId, Value};
                    OpenColorPicker = true;
                }
            }
            ImGui::EndDisabled();
            ImGui::PopID();
        }

        for (const auto& Binding : Program.mTextures) {
            if (Binding.mParameterId.IsValid()) {
                DrawTextureParameter(Binding);
            }
        }

        ImGui::EndTable();
    }

    const auto Inactive{[&Program, &Parameters](const Asset::FMaterialParameterOverride& Override) {
        if (Override.mType == Asset::EMaterialExpression::TextureObjectParameter) {
            return std::ranges::find(Program.mTextures, Override.mId, &Asset::FMaterialGraphTexture::mParameterId) == Program.mTextures.end();
        }

        const auto Parameter{std::ranges::find(Parameters, Override.mId, &Asset::FMaterialGraphParameter::mId)};

        return Parameter == Parameters.end() || Parameter->mType != Override.mType;
    }};
    if (const auto Count{std::ranges::count_if(mOverrides, Inactive)}; Count > 0) {
        ImGui::TextDisabled("%zu inactive overrides", static_cast<std::size_t>(Count));
        ImGui::SameLine();
        if (ImGui::Button("Clear inactive overrides")) {
            std::erase_if(mOverrides, Inactive);
        }
    }
    ImGui::EndDisabled();

    if (OpenColorPicker) {
        ImGui::OpenPopup("##ColorPicker");
    }
    DrawColorPicker(Parameters);
}

Asset::FMaterialParameterOverride* FMaterialInstanceEditorToolkit::DrawParameterRow(const Core::FString& Name, const Asset::FMaterialParameterOverride& Default) {
    auto Override{std::ranges::find(mOverrides, Default.mId, &Asset::FMaterialParameterOverride::mId)};
    bool Enabled{Override != mOverrides.end() && Override->mType == Default.mType};
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(Name.c_str());
    ImGui::TableNextColumn();

    if (ImGui::Checkbox("##Override", &Enabled)) {
        if (Override != mOverrides.end()) {
            mOverrides.erase(Override);
        }

        Override = Enabled ? mOverrides.insert(mOverrides.end(), Default) : mOverrides.end();
    }

    ImGui::TableNextColumn();

    return Enabled ? &*Override : nullptr;
}

void FMaterialInstanceEditorToolkit::DrawTextureParameter(const Asset::FMaterialGraphTexture& Binding) {
    ImGui::PushID(Binding.mParameterId.ToString().c_str());
    auto* Override{DrawParameterRow(Binding.mParameterName, {Binding.mParameterId, Asset::EMaterialExpression::TextureObjectParameter, {}, Binding.mGuid})};
    const Core::FGuid& Guid{Override == nullptr ? Binding.mGuid : Override->mTexture};
    Core::FString Path{Core::FilePath::ToGenericUtf8(mThumbnails.GetTexturePath(Guid))};
    const bool MissingOverride{Override != nullptr && Path.empty()};
    ImGui::BeginDisabled(Override == nullptr);
    const bool Changed{mTexturePicker.Draw(mCatalog, mThumbnails, "##Texture", Path, Asset::EAssetType::Texture, {}, "Use Parent Texture", {}, false)};
    ImGui::EndDisabled();

    if (MissingOverride && !Changed) {
        ImGui::TextDisabled("Missing override. Using parent texture.");
    }

    if (Changed && Override != nullptr) {
        if (Path.empty()) {
            std::erase_if(mOverrides, [&Binding](const Asset::FMaterialParameterOverride& Value) {
                return Value.mId == Binding.mParameterId;
            });
            mError.clear();
        } else {
            auto& Assets{*mContext.GetProject()->GetAssets()};
            const Asset::UTexture2D* Texture{Assets.LoadTexture(Core::FilePath::FromUtf8(Path), mError)};
            if (Texture != nullptr) {
                if (Binding.SupportsColorSpace(Texture->IsSRGB())) {
                    Override->mTexture = Texture->GetGuid();
                    mError.clear();
                } else {
                    mError = Binding.mSamplerType == Asset::EMaterialSamplerType::Color ? "The Color sampler requires an sRGB texture." : "This sampler type requires a linear texture.";
                }
            }
        }
    }
    ImGui::PopID();
}

void FMaterialInstanceEditorToolkit::DrawColorPicker(const Core::TArray<Asset::FMaterialGraphParameter>& Parameters) {
    if (!mColorEdit) {
        return;
    }

    if (!ImGui::BeginPopup("##ColorPicker")) {
        mColorEdit.reset();

        return;
    }

    const auto Parameter{std::ranges::find(Parameters, mColorEdit->mParameter, &Asset::FMaterialGraphParameter::mId)};
    const auto Override{std::ranges::find(mOverrides, mColorEdit->mParameter, &Asset::FMaterialParameterOverride::mId)};
    if (!mContext.CanEditWorld() || Parameter == Parameters.end() || Parameter->mType != Asset::EMaterialExpression::VectorParameter || Override == mOverrides.end() || Override->mType != Parameter->mType) {
        mColorEdit.reset();
        ImGui::CloseCurrentPopup();
        ImGui::EndPopup();

        return;
    }

    ImGui::TextUnformatted(Parameter->mName.c_str());
    const auto OriginalLinear{Override->mValue.ToArray()};
    const auto Original{ToDisplayColor(Override->mValue).ToArray()};
    const auto Previous{ToDisplayColor(mColorEdit->mValue).ToArray()};
    auto Display{Previous};
    constexpr ImGuiColorEditFlags PickerFlags{ImGuiColorEditFlags_PickerHueWheel | ImGuiColorEditFlags_InputRGB | ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_NoOptions | ImGuiColorEditFlags_NoDragDrop};
    const float PickerWidth{ImGui::GetFontSize() * 19.0f};
    ImGui::SetNextItemWidth(PickerWidth);
    if (ImGui::ColorPicker4("##Wheel", Display.data(), PickerFlags, Original.data())) {
        auto Linear{mColorEdit->mValue.ToArray()};
        for (Index_t Channel{}; Channel < 3; ++Channel) {
            if (Display[Channel] != Previous[Channel]) {
                Linear[Channel] = Display[Channel] == Original[Channel] ? OriginalLinear[Channel] : SrgbToLinear(Display[Channel]);
            }
        }
        mColorEdit->mValue = {Linear[0], Linear[1], Linear[2], Display[3]};
    }

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Linear RGBA");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(PickerWidth - ImGui::CalcTextSize("Linear RGBA").x - ImGui::GetStyle().ItemSpacing.x);
    auto Linear{mColorEdit->mValue.ToArray()};
    if (ImGui::InputFloat4("##Linear", Linear.data(), "%.5g") && std::ranges::all_of(Linear, [](float Value) {
        return std::isfinite(Value);
    })) {
        mColorEdit->mValue = {Linear[0], Linear[1], Linear[2], Linear[3]};
    }

    const bool Accept{EditorStyle::Button("OK")};
    ImGui::SameLine();
    const bool Cancel{EditorStyle::Button("Cancel")};
    if (Accept) {
        Override->mValue = mColorEdit->mValue;
    }

    if (Accept || Cancel) {
        mColorEdit.reset();
        ImGui::CloseCurrentPopup();
    }

    ImGui::EndPopup();
}

bool FMaterialInstanceEditorToolkit::ApplyDraft(Core::FString& Error, bool PreviewColor) {
    Error.clear();
    Asset::UMaterial* Parent{mInstance == nullptr ? nullptr : mInstance->GetParent()};
    if (Parent == nullptr || !Parent->GetMaterialGraph()) {
        Error = "The parent Material graph is unavailable.";

        return false;
    }

    if (mPreviewMaterial->GetParent() != Parent && !mPreviewMaterial->SetParent(*Parent, Error)) {
        return false;
    }

    const auto* Overrides{&mOverrides};
    Core::TArray<Asset::FMaterialParameterOverride> PreviewOverrides{};
    if (PreviewColor && mColorEdit) {
        PreviewOverrides = mOverrides;
        const auto Override{std::ranges::find(PreviewOverrides, mColorEdit->mParameter, &Asset::FMaterialParameterOverride::mId)};
        if (Override != PreviewOverrides.end() && Override->mType == Asset::EMaterialExpression::VectorParameter) {
            Override->mValue = mColorEdit->mValue;
        }
        Overrides = &PreviewOverrides;
    }

    return mPreviewMaterial->GetOverrides() == *Overrides || mPreviewMaterial->SetOverrides(*Overrides, Error, mContext.GetProject()->GetAssets());
}

void FMaterialInstanceEditorToolkit::RestorePreviewMesh(Viewer::FMeshViewerContent& Content) {
    auto& Assets{*mContext.GetProject()->GetAssets()};
    const Core::FGuid Guid{mPreviewMaterial->GetPreviewMeshGuid()};
    Core::FString Error{};
    if (Guid.IsValid()) {
        const auto Path{Assets.FindAssetPath(Guid, Error)};
        if (!Path.empty() && SetPreviewMesh(Content, Path, Error)) {
            mPreviewMeshError.clear();

            return;
        }
    }

    mPreviewMeshError.clear();
    if (!mPreviewMeshPath.empty() || mPreviewPrimitive != Engine::EPrimitiveType::Sphere) {
        SetPreviewPrimitive(Content, Engine::EPrimitiveType::Sphere, mPreviewMeshError);
        mPreviewMaterial->SetPreviewMeshGuid(Guid);
    }

    if (Guid.IsValid() && mPreviewMeshError.empty()) {
        mPreviewMeshError = "Cannot restore the saved preview mesh. " + Error;
    }
}

bool FMaterialInstanceEditorToolkit::SetPreviewPrimitive(Viewer::FMeshViewerContent& Content, Engine::EPrimitiveType Primitive, Core::FString& Error) {
    if (!Content.SetMaterialPreviewPrimitive(Primitive, Error)) {
        return false;
    }

    mPreviewMaterial->SetPreviewMeshGuid(Core::FGuid::Null());
    mPreviewMeshPath.clear();
    mPreviewPrimitive = Primitive;
    mNeedsFrame = true;

    return true;
}

bool FMaterialInstanceEditorToolkit::SetPreviewMesh(Viewer::FMeshViewerContent& Content, const std::filesystem::path& Path, Core::FString& Error) {
    auto& Assets{*mContext.GetProject()->GetAssets()};
    const auto Resolved{Assets.ResolvePath(Path, Error)};
    Asset::EAssetType Type{};
    Core::FGuid Guid{Core::FGuid::Null()};
    if (Resolved.empty() || !Asset::FAssetFile::GetIdentity(Resolved, Type, Guid, Error)) {
        return false;
    }

    if (Type != Asset::EAssetType::Mesh || !Guid.IsValid()) {
        Error = "Select a saved Static Mesh with a valid asset GUID.";

        return false;
    }

    Asset::UStaticMesh* Mesh{Assets.LoadMesh(Path, Error)};
    if (Mesh == nullptr || !Content.SetMaterialPreviewMesh(*Mesh, Error)) {
        return false;
    }

    mPreviewMaterial->SetPreviewMeshGuid(Guid);
    mPreviewMeshPath = Core::FilePath::ToGenericUtf8(Path);
    mNeedsFrame = true;

    return true;
}

bool FMaterialInstanceEditorToolkit::IsDirty() const {
    return mInstance != nullptr && (mOverrides != mInstance->GetOverrides() || mPreviewMaterial->GetPreviewMeshGuid() != mInstance->GetPreviewMeshGuid());
}

bool FMaterialInstanceEditorToolkit::Save() {
    auto& Assets{*mContext.GetProject()->GetAssets()};
    if (!ApplyDraft(mError, false) || !Assets.SaveMaterialInstance(GetAssetPath(), *mPreviewMaterial, mError)) {
        return false;
    }

    mError.clear();
    NotifyChanged();
    mContext.AddLog("Saved " + Core::FilePath::ToGenericUtf8(GetAssetPath()));

    return true;
}

bool FMaterialInstanceEditorToolkit::RequestTabClose() {
    mColorEdit.reset();
    auto Prompt{GetClosePrompt()};
    if (!Prompt) {
        return true;
    }

    mMessages.ConfirmSave({std::move(*Prompt)}, [this]() {
        GetTab().SetVisible(false);
    });

    return false;
}
