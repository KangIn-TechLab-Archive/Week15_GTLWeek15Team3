/**
 * @file
 * @brief 이미지 편집 및 검사 UI의 DX11 연결과 리소스 해제를 선언합니다.
 * @ingroup Editor
 */

#pragma once

#include <d3d11.h>
#include <wrl/client.h>

namespace ImGuiTexInspect {
    struct Context;
}

/** @brief 이미지 편집·검사 라이브러리의 DX11 콜백과 프레임 종료 시 리소스 해제를 담당합니다. */
namespace Editor::TextureImageTools {
    /**
     * @brief 이미지 검사 백엔드를 초기화하고 이미지 에디터의 텍스처 콜백을 등록합니다.
     * @param[in] Device 편집기 텍스처를 생성할 DX11 디바이스의 비소유 주소입니다.
     * @param[in] Context 텍스처 갱신과 샘플러 연결을 수행할 DX11 컨텍스트의 비소유 주소입니다.
     */
    void Initialize(ID3D11Device* Device, ID3D11DeviceContext* Context);
    /** @brief 콜백 등록을 해제하고 남은 이미지 편집·검사 리소스를 정리합니다. */
    void Shutdown();

    /**
     * @brief DX11 텍스처 검사 백엔드의 초기화 상태를 조회합니다.
     * @return 백엔드 초기화에 성공했고 종료하지 않았으면 true입니다.
     */
    bool IsInspectorReady();
    /**
     * @brief 프레임 종료 시 검사 컨텍스트를 파괴하도록 예약합니다.
     * @param[in] Inspector 이번 프레임의 그리기가 끝날 때까지 유지할 검사 컨텍스트입니다. nullptr은 무시합니다.
     */
    void RetireInspector(ImGuiTexInspect::Context* Inspector);
    /**
     * @brief 셰이더 리소스 뷰를 프레임 종료까지 유지합니다.
     * @param[in] Texture 예약 목록이 수명을 유지할 DX11 셰이더 리소스 뷰입니다.
     */
    void RetireTexture(Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> Texture);
    /** @brief ImGui 그리기 제출이 끝난 뒤 예약된 검사 컨텍스트와 텍스처 참조를 해제합니다. */
    void EndFrame();
}
