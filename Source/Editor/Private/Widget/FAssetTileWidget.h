/**
 * @file
 * @brief 에셋 타일의 표시 데이터와 입력 결과를 선언합니다.
 * @ingroup Editor
 */

#pragma once

#include "Asset/FAssetFile.h"
#include "Core/Types.h"
#include "Editor/EEditorIcon.h"

#include <imgui.h>
#include <wrl/client.h>

struct ID3D11ShaderResourceView;
struct ImRect;

namespace RenderCore {
    class IRendererModule;
}

namespace Editor {
    /** @brief 콘텐츠 항목별 썸네일, 아이콘, 이름과 선택 상태를 카드로 표시합니다. */
    class FAssetTileWidget {
    public:
        /** @brief 에셋 포맷과 별도로 처리하는 콘텐츠 항목의 종류입니다. */
        enum class EContentKind {
            File, ///< 별도 스타일이 없는 일반 파일입니다.
            Folder, ///< 콘텐츠 브라우저에서 열 수 있는 폴더입니다.
            LuaScript, ///< Lua 소스 편집기로 열 수 있는 스크립트 파일입니다.
            ShaderSource ///< 셰이더 소스 편집기로 열 수 있는 파일입니다.
        };

        /** @brief 에셋 종류에 맞춰 카드에 표시할 타입 이름, 아이콘과 강조 색상입니다. */
        struct FStyle {
            const char* mLabel{}; ///< 카드 아래에 표시할 타입 이름입니다.
            const char* mDescription{}; ///< 콘텐츠 종류를 설명하는 표시 문자열입니다.
            Uint32 mResourceId{}; ///< 전용 아이콘의 Windows 리소스 ID입니다. 0이면 공용 아이콘을 사용합니다.
            Editor::EEditorIcon mFallback{}; ///< 전용 아이콘을 사용할 수 없을 때 그릴 공용 아이콘입니다.
            ImU32 mAccent{}; ///< 미리보기 아래에 표시할 타입별 강조 색상입니다.
            ImU32 mIconTint{IM_COL32_WHITE}; ///< 아이콘에 곱할 색상입니다.
        };

    public:
        /** @brief 전용 아이콘 캐시가 빈 콘텐츠 타일을 생성합니다. */
        FAssetTileWidget();
        /** @brief 콘텐츠 타일이 보유한 GPU 아이콘 참조를 해제합니다. */
        ~FAssetTileWidget();

    public:
        /**
         * @brief 아직 캐시에 없는 실행 파일의 아이콘 리소스를 읽어 DX11 뷰를 준비합니다.
         * @param[in] Renderer 네이티브 DX11 디바이스를 제공할 렌더러입니다. 없으면 로드를 건너뜁니다.
         */
        void LoadIcons(RenderCore::IRendererModule* Renderer);

        /**
         * @brief 에셋 타입에 지정된 카드 스타일을 조회합니다.
         * @param[in] Type 콘텐츠 항목의 직렬화 에셋 타입입니다.
         * @return 정적 스타일 참조입니다. 별도 스타일이 없으면 일반 파일 스타일입니다.
         */
        static const FStyle& GetStyle(Asset::EAssetType Type);
        /**
         * @brief 콘텐츠 종류에 지정된 카드 스타일을 조회합니다.
         * @param[in] Kind 유효한 콘텐츠 항목 종류입니다.
         * @return 종류에 대응하는 정적 스타일 참조입니다.
         */
        static const FStyle& GetStyle(EContentKind Kind);
        /**
         * @brief 이미지 폭과 이름·유형 레이블이 차지하는 높이로 타일 크기를 계산합니다.
         * @param[in] Width 타일의 가로 폭입니다.
         * @param[in] Scale 현재 UI 배율입니다.
         * @return 가로 폭과 계산한 타일 높이입니다.
         */
        static ImVec2 Measure(float Width, float Scale);

        /**
         * @brief 입력 가능한 콘텐츠 카드를 그려 ImGui의 선택 항목 활성화를 반환합니다.
         * @param[in] Id 카드의 ImGui 식별자입니다.
         * @param[in] Name 카드에 표시할 콘텐츠 항목 이름입니다.
         * @param[in] Style 타입 이름과 아이콘 설정입니다.
         * @param[in] Thumbnail 표시할 텍스처 뷰 주소입니다. 없으면 유형 아이콘을 사용합니다.
         * @param[in] Size 카드의 가로·세로 크기입니다.
         * @param[in] Scale 현재 UI 배율입니다.
         * @param[in] Selected 타일의 현재 선택 상태입니다.
         * @return ImGui 선택 항목이 이번 호출에서 활성화되면 true입니다.
         */
        bool Draw(const char* Id, const Core::FString& Name, const FStyle& Style, void* Thumbnail, const ImVec2& Size, float Scale, bool Selected) const;
        /**
         * @brief 입력을 받지 않는 콘텐츠 미리보기 카드를 그립니다.
         * @param[in] Name 카드에 표시할 이름입니다.
         * @param[in] Style 타입 이름과 아이콘 설정입니다.
         * @param[in] Thumbnail 표시할 텍스처 뷰 주소입니다. 없으면 유형 아이콘을 사용합니다.
         * @param[in] Size 카드의 가로·세로 크기입니다.
         * @param[in] Scale 현재 UI 배율입니다.
         */
        void DrawPreview(const Core::FString& Name, const FStyle& Style, void* Thumbnail, const ImVec2& Size, float Scale) const;
        /**
         * @brief 전용 텍스처 또는 대체 에디터 아이콘을 명령 목록에 그립니다.
         * @param[in,out] DrawList 아이콘 그리기 명령을 추가할 목록입니다.
         * @param[in] Style 리소스, 대체 아이콘과 색상 설정입니다.
         * @param[in] Position 화면에서 아이콘의 왼쪽 위 위치입니다.
         * @param[in] Size 정사각형 아이콘의 한 변 크기입니다.
         */
        void DrawIcon(ImDrawList& DrawList, const FStyle& Style, const ImVec2& Position, float Size) const;

    private:
        /**
         * @brief 지정한 화면 영역에 타일 테두리, 이미지, 이름과 타입을 배치합니다.
         * @param[in] Bounds 배치된 카드의 화면 영역입니다.
         * @param[in] Name 카드에 표시할 콘텐츠 이름입니다.
         * @param[in] Style 타입 이름 및 아이콘 설정입니다.
         * @param[in] Thumbnail 표시할 썸네일 텍스처 뷰입니다. 없으면 타입 아이콘을 사용합니다.
         * @param[in] Scale 현재 UI 배율입니다.
         * @param[in] Selected 선택 강조를 표시할지 지정합니다.
         * @param[in] Hovered 포인터가 카드 위에 있는지 지정합니다.
         */
        void DrawCard(const ImRect& Bounds, const Core::FString& Name, const FStyle& Style, void* Thumbnail, float Scale, bool Selected, bool Hovered) const;
        /**
         * @brief 타일의 이미지 영역에 썸네일을 배치하거나 타입 아이콘을 그립니다.
         * @param[in,out] DrawList 그리기 명령을 추가할 목록입니다.
         * @param[in] Bounds 이미지 영역의 화면 경계입니다.
         * @param[in] Style 대체 아이콘과 색상입니다.
         * @param[in] Thumbnail 표시할 썸네일 텍스처 뷰입니다.
         * @param[in] Rounding 이미지 모서리의 반경입니다.
         */
        void DrawImage(ImDrawList& DrawList, const ImRect& Bounds, const FStyle& Style, void* Thumbnail, float Rounding) const;

    private:
        Core::TMap<Uint32, Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>> mIcons{}; ///< 리소스 ID로 조회하는 전용 콘텐츠 아이콘의 DX11 뷰입니다.
    };
}
