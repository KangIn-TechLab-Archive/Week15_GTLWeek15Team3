/**
 * @file
 * @brief 에디터 작업 공간 안의 에셋 편집기와 소스 탭을 관리하는 서비스를 선언합니다.
 * @ingroup Editor
 */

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

    /** @brief 작업 공간에 연결한 에셋 편집기 관리자를 소유하고 파일 열기와 저장 확인을 전달합니다. */
    UCLASS()
    class UAssetEditorSubsystem final : public Editor::UEditorSubsystem {
        GENERATED_BODY()

    public:
        /** @brief 작업 공간을 연결하기 전의 에셋 편집 서비스를 생성합니다. */
        UAssetEditorSubsystem();
        /** @brief 보유한 에셋 편집기 관리자를 해제합니다. */
        ~UAssetEditorSubsystem() override;

    public:
        /**
         * @brief 관리자가 연결되어 있으면 에셋 타입에 맞는 편집기를 엽니다.
         * @param[in] Path 열 콘텐츠 에셋의 파일 경로입니다.
         * @param[in] Type 편집기를 선택하는 에셋 타입입니다.
         */
        void OpenContentAsset(const std::filesystem::path& Path, Asset::EAssetType Type);
        /**
         * @brief 관리자가 연결되어 있으면 Lua 소스 탭을 엽니다.
         * @param[in] Path 열 Lua 파일 경로입니다.
         */
        void OpenLuaScript(const std::filesystem::path& Path);
        /**
         * @brief 관리자가 연결되어 있으면 셰이더 소스 탭을 엽니다.
         * @param[in] Path 열 셰이더 파일 경로입니다.
         */
        void OpenShaderSource(const std::filesystem::path& Path);

        /**
         * @brief 열려 있는 에셋 편집기에서 지정한 타입과 경로 조건을 검사합니다.
         * @param[in] Type 검사할 에셋 타입입니다.
         * @param[in] Predicate 각 경로가 조회 대상인지 판정하는 함수입니다.
         * @return 조건에 맞는 편집기가 열려 있으면 true입니다.
         */
        bool HasOpenAsset(Asset::EAssetType Type, const std::function<bool(const std::filesystem::path&)>& Predicate) const;
        /**
         * @brief 경로 조건에 맞는 소스 탭에 저장되지 않은 변경이 있는지 확인합니다.
         * @param[in] Predicate 각 경로가 조회 대상인지 판정하는 함수입니다.
         * @return 해당 경로의 미저장 소스 탭이 있으면 true입니다.
         */
        bool HasUnsavedSource(const std::function<bool(const std::filesystem::path&)>& Predicate) const;
        /**
         * @brief 열려 있는 편집기나 소스 탭의 저장 확인 항목을 수집합니다.
         * @return 연결된 관리자에 저장 확인이 필요한 항목이 있으면 true입니다.
         */
        bool HasUnsavedChanges();
        /**
         * @brief 저장 확인이 필요한 경우 사용자 결정을 기다린 뒤 종료 동작을 전달합니다.
         * @param[in] Action 종료를 승인했을 때 수행할 동작입니다. 관리자가 없으면 즉시 실행합니다.
         */
        void ConfirmClose(std::function<void()> Action);
        /**
         * @brief 경로가 제거되거나 이름이 바뀐 파일의 편집기를 닫도록 요청합니다.
         * @param[in] Absolute 더 이상 현재 경로에 존재하지 않는 파일의 절대 경로입니다.
         */
        void CloseRetired(const std::filesystem::path& Absolute);

    private:
        friend class FLevelEditorToolkit; ///< 레벨 편집기가 작업 공간에 에셋 편집기 관리자를 연결하거나 해제할 수 있게 합니다.

        /** @brief 서브시스템 종료 시 작업 공간 연결과 에셋 편집기 관리자를 해제합니다. */
        void Deinitialize() override;
        /**
         * @brief 현재 작업 공간에 에셋 편집기 관리자를 생성합니다.
         * @param[in] Platform 네이티브 창과 파일 대화상자에 쓸 플랫폼 애플리케이션입니다.
         * @param[in] Catalog 에셋 경로와 타입을 조회하는 카탈로그입니다.
         * @param[in] Thumbnails 에셋 미리보기를 공급하는 캐시입니다.
         * @param[in] Workspace 편집기 탭을 열 작업 공간입니다.
         * @param[in] Commands 편집기 동작을 제공하는 명령 집합입니다.
         * @param[in] Messages 저장과 닫기 확인을 표시할 메시지 서비스입니다.
         * @return 새 관리자의 비소유 주소입니다. 엔진이 없거나 이미 연결되었으면 nullptr입니다.
         */
        Editor::FAssetEditorManager* AttachWorkspace(Platform::FWindowsApplication* Platform, Editor::FEditorAssetCatalog& Catalog, Editor::FAssetThumbnailCache& Thumbnails, Editor::FEditorWorkspace& Workspace, Editor::FEditorCommands& Commands, Editor::FMessageBox& Messages);
        /** @brief 에셋 편집기 관리자를 파괴하고 작업 공간 연결을 정리합니다. */
        void DetachWorkspace();

    private:
        std::unique_ptr<Editor::FAssetEditorManager> mManager{}; ///< 현재 작업 공간에 대한 에셋 편집기 관리자의 단독 소유권입니다.
    };

}
