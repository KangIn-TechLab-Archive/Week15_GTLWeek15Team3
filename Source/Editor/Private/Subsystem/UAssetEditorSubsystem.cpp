#include "Editor/Subsystem/UAssetEditorSubsystem.h"
#include "Editor/EditorEngine.h"
#include "FAssetEditorManager.h"

#include <utility>

namespace Editor {

    UAssetEditorSubsystem::UAssetEditorSubsystem() = default;
    UAssetEditorSubsystem::~UAssetEditorSubsystem() = default;

    void UAssetEditorSubsystem::OpenContentAsset(const std::filesystem::path& Path, Asset::EAssetType Type) {
        if (mManager != nullptr) {
            mManager->OpenContentAsset(Path, Type);
        }
    }

    void UAssetEditorSubsystem::OpenLuaScript(const std::filesystem::path& Path) {
        if (mManager != nullptr) {
            mManager->OpenLuaScript(Path);
        }
    }

    void UAssetEditorSubsystem::OpenShaderSource(const std::filesystem::path& Path) {
        if (mManager != nullptr) {
            mManager->OpenShaderSource(Path);
        }
    }

    bool UAssetEditorSubsystem::HasOpenAsset(Asset::EAssetType Type, const std::function<bool(const std::filesystem::path&)>& Predicate) const {
        return mManager != nullptr && mManager->HasOpenAsset(Type, Predicate);
    }

    bool UAssetEditorSubsystem::HasUnsavedSource(const std::function<bool(const std::filesystem::path&)>& Predicate) const {
        return mManager != nullptr && mManager->HasUnsavedSource(Predicate);
    }

    bool UAssetEditorSubsystem::HasUnsavedChanges() {
        return mManager != nullptr && !mManager->CollectSavePrompts().empty();
    }

    void UAssetEditorSubsystem::ConfirmClose(std::function<void()> Action) {
        if (mManager != nullptr) {
            mManager->ConfirmClose(std::move(Action));
        } else if (Action) {
            Action();
        }
    }

    void UAssetEditorSubsystem::CloseRetired(const std::filesystem::path& Absolute) {
        if (mManager != nullptr) {
            mManager->CloseRetired(Absolute);
        }
    }

    void UAssetEditorSubsystem::Deinitialize() {
        DetachWorkspace();
    }

    Editor::FAssetEditorManager* UAssetEditorSubsystem::AttachWorkspace(Platform::FWindowsApplication* Platform, Editor::FEditorAssetCatalog& Catalog, Editor::FAssetThumbnailCache& Thumbnails, Editor::FEditorWorkspace& Workspace, Editor::FEditorCommands& Commands, Editor::FMessageBox& Messages) {
        auto* Engine{GetEditorEngine()};

        if (Engine == nullptr || mManager != nullptr) {
            return nullptr;
        }

        mManager = std::make_unique<Editor::FAssetEditorManager>(Engine->GetEditorContext(), Platform, Catalog, Thumbnails, Workspace, Commands, Messages);
        return mManager.get();
    }

    void UAssetEditorSubsystem::DetachWorkspace() {
        mManager.reset();
    }

}
