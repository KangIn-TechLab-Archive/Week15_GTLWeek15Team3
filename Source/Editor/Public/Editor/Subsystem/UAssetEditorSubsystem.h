#pragma once

#include "Editor/Subsystem/UEditorSubsystem.h"
#include <filesystem>
#include <functional>
#include <memory>
#include "UAssetEditorSubsystem.generated.h"

namespace Asset {
    enum class EAssetType : Uint32;
}

namespace Platform {
    class FWindowsApplication;
}

namespace Editor {

    class FAssetEditorManager;
    class FAssetThumbnailCache;
    class FEditorAssetCatalog;
    class FEditorCommands;
    class FEditorWorkspace;
    class FLevelEditorToolkit;
    class FMessageBox;

    UCLASS()
    class UAssetEditorSubsystem final : public Editor::UEditorSubsystem {
        GENERATED_BODY()

    public:
        UAssetEditorSubsystem();
        ~UAssetEditorSubsystem() override;

    public:
        void OpenContentAsset(const std::filesystem::path& Path, Asset::EAssetType Type);
        void OpenLuaScript(const std::filesystem::path& Path);
        void OpenShaderSource(const std::filesystem::path& Path);

        bool HasOpenAsset(Asset::EAssetType Type, const std::function<bool(const std::filesystem::path&)>& Predicate) const;
        bool HasUnsavedSource(const std::function<bool(const std::filesystem::path&)>& Predicate) const;
        bool HasUnsavedChanges();
        void ConfirmClose(std::function<void()> Action);
        void CloseRetired(const std::filesystem::path& Absolute);

    private:
        friend class FLevelEditorToolkit;

        void Deinitialize() override;
        Editor::FAssetEditorManager* AttachWorkspace(Platform::FWindowsApplication* Platform, Editor::FEditorAssetCatalog& Catalog, Editor::FAssetThumbnailCache& Thumbnails, Editor::FEditorWorkspace& Workspace, Editor::FEditorCommands& Commands, Editor::FMessageBox& Messages);
        void DetachWorkspace();

    private:
        std::unique_ptr<Editor::FAssetEditorManager> mManager{};
    };

}
