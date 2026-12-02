#pragma once

#include "FAssetEditorToolkit.h"
#include "Asset/MaterialGraph/UMaterialInstance.h"
#include "Editor/FAssetPicker.h"
#include "Engine/EPrimitiveType.h"
#include "Viewer/FAssetViewer.h"

namespace Viewer {
    class FMeshViewerContent;
}

namespace Editor {
    class FAssetThumbnailCache;
    class FEditorAssetCatalog;
    class FEditorContext;

    class FMaterialInstanceEditorToolkit final : public Editor::FAssetEditorToolkit {
    private:
        struct FColorEdit {
            Core::FGuid mParameter{Core::FGuid::Null()};
            FVector4 mValue{};
        };

    public:
        FMaterialInstanceEditorToolkit(Editor::FEditorContext& Context, const std::filesystem::path& Path, Asset::UMaterialInstance& Instance, Editor::FEditorAssetCatalog& Catalog, Editor::FAssetThumbnailCache& Thumbnails, Editor::FMessageBox& Messages);
        ~FMaterialInstanceEditorToolkit() override = default;

    public:
        std::optional<Editor::FMessageBox::FSavePrompt> GetClosePrompt() override;

    private:
        void UpdateEditor(float DeltaTime) override;
        void HandleCommands() override;
        void DrawViewport();
        void DrawViewportControls(Viewer::FMeshViewerContent& Content);
        void DrawParameters();
        Asset::FMaterialParameterOverride* DrawParameterRow(const Core::FString& Name, const Asset::FMaterialParameterOverride& Default);
        void DrawTextureParameter(const Asset::FMaterialGraphTexture& Binding);
        void DrawColorPicker(const Core::TArray<Asset::FMaterialGraphParameter>& Parameters);

        bool ApplyDraft(Core::FString& Error, bool PreviewColor);
        void RestorePreviewMesh(Viewer::FMeshViewerContent& Content);
        bool SetPreviewPrimitive(Viewer::FMeshViewerContent& Content, Engine::EPrimitiveType Primitive, Core::FString& Error);
        bool SetPreviewMesh(Viewer::FMeshViewerContent& Content, const std::filesystem::path& Path, Core::FString& Error);

        bool IsDirty() const;
        bool Save();
        bool RequestTabClose();

    private:
        Editor::FEditorContext& mContext;
        Editor::FEditorAssetCatalog& mCatalog;
        Editor::FAssetThumbnailCache& mThumbnails;
        Editor::FMessageBox& mMessages;
        CoreUObject::TObjectRef<Asset::UMaterialInstance> mInstance{};
        Core::TArray<Asset::FMaterialParameterOverride> mOverrides{};
        std::optional<FColorEdit> mColorEdit{};
        Core::FString mError{};

        std::unique_ptr<Asset::UMaterialInstance> mPreviewMaterial{};
        Viewer::FAssetViewer mViewer;
        Editor::FAssetPicker mPreviewMeshPicker{};
        Editor::FAssetPicker mTexturePicker{};
        Engine::EPrimitiveType mPreviewPrimitive{Engine::EPrimitiveType::Sphere};
        Engine::EViewMode mViewMode{Engine::EViewMode::Lit};
        Core::FString mPreviewMeshPath{};
        Core::FString mPreviewMeshError{};
        bool mNeedsFrame{true};
    };
}
