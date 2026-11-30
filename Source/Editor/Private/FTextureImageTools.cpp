#include "FTextureImageTools.h"
#include "../ThirdParty/ImGuiImageEditor/addons/imguiyesaddons/imguiimageeditor.h"
#include "../ThirdParty/ImGuiTexInspect/backends/tex_inspect_directx11.h"
#include "../ThirdParty/ImGuiTexInspect/imgui_tex_inspect.h"
#include <imgui_impl_dx11.h>
#include <cstdint>
#include <unordered_map>
#include <vector>

using namespace Editor;
using Microsoft::WRL::ComPtr;

/** @brief 이미지 편집기의 텍스처 업로드·샘플러 콜백과 지연 해제 상태를 보관합니다. */
namespace {
    /** @brief 이미지 편집 텍스처의 GPU 뷰와 샘플링 상태를 보관합니다. */
    struct FImageTexture {
        ComPtr<ID3D11ShaderResourceView> View{}; ///< ImGui에 텍스처로 전달하는 셰이더 리소스 뷰입니다.
        ComPtr<ID3D11SamplerState> Sampler{}; ///< 텍스처별 필터링과 주소 지정 모드를 보관합니다.
    };

    ID3D11Device* Device{}; ///< 이미지 텍스처를 생성하는 공유 DX11 디바이스의 비소유 주소입니다.
    ID3D11DeviceContext* Context{}; ///< 이미지 데이터 전송과 밉맵 생성에 사용하는 DX11 컨텍스트의 비소유 주소입니다.
    bool InspectorReady{}; ///< 텍스처 검사 백엔드의 초기화 성공 여부입니다.
    std::unordered_map<ImTextureID, FImageTexture> Textures{}; ///< ImGui 텍스처 ID로 관리하는 이미지 편집용 뷰와 샘플러입니다.
    std::vector<ImTextureID> RetiredIds{}; ///< 현재 제출이 끝나면 텍스처 테이블에서 제거할 ID입니다.
    std::vector<ComPtr<ID3D11ShaderResourceView>> RetiredViews{}; ///< 현재 제출이 끝날 때까지 유지하는 외부 텍스처 뷰 참조입니다.
    std::vector<ImGuiTexInspect::Context*> RetiredInspectors{}; ///< 현재 제출이 끝나면 파괴할 이미지 검사 컨텍스트입니다.

    /**
     * @brief 유효한 텍스처 ID를 프레임 종료 시 해제 목록에 넣습니다.
     * @param[in,out] Texture 예약한 후 무효 ID로 바꿀 텍스처 식별자입니다.
     */
    void ReleaseTexture(ImTextureID& Texture) {
        if (Texture != ImTextureID_Invalid) {
            RetiredIds.push_back(Texture);
            Texture = ImTextureID_Invalid;
        }
    }

    /**
     * @brief ImGui 렌더 콜백을 통해 명령이 가리키는 이미지 텍스처의 픽셀 샘플러를 연결합니다.
     * @param[in] Command 텍스처 ID가 사용자 콜백 데이터에 들어 있는 그리기 명령입니다.
     */
    void ApplySampler(const ImDrawList*, const ImDrawCmd* Command) {
        const ImTextureID Id{static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(Command->UserCallbackData))};
        const auto Entry{Textures.find(Id)};
        const auto* State{static_cast<const ImGui_ImplDX11_RenderState*>(ImGui::GetPlatformIO().Renderer_RenderState)};
        if (State != nullptr && Entry != Textures.end()) {
            ID3D11SamplerState* Sampler{Entry->second.Sampler.Get()};
            State->DeviceContext->PSSetSamplers(0, 1, &Sampler);
        }
    }

    /**
     * @brief RGB 또는 RGBA 이미지로 DX11 텍스처와 샘플러를 만들고 이전 텍스처를 지연 해제합니다.
     * @param[in,out] Id 성공했을 때 교체할 ImGui 텍스처 ID입니다.
     * @param[in] Width 픽셀 단위 이미지 폭입니다.
     * @param[in] Height 픽셀 단위 이미지 높이입니다.
     * @param[in] Channels 픽셀당 채널 수입니다. 3 또는 4를 지원합니다.
     * @param[in] Pixels 행 우선 이미지 바이트 배열입니다.
     * @param[in] Mips 밉맵 생성을 요청합니다.
     * @param[in] WrapX 텍스처 U축에 반복 주소 지정을 사용합니다.
     * @param[in] WrapY 텍스처 V축에 반복 주소 지정을 사용합니다.
     * @param[in] MinNearest 축소 샘플링에 최근접 필터를 사용합니다.
     * @param[in] MagNearest 확대 샘플링에 최근접 필터를 사용합니다.
     */
    void UploadTexture(ImTextureID& Id, int Width, int Height, int Channels, const unsigned char* Pixels, bool Mips, bool WrapX, bool WrapY, bool MinNearest, bool MagNearest) {
        if (Device == nullptr || Pixels == nullptr || Width <= 0 || Height <= 0 || Width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION || Height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION || (Channels != 3 && Channels != 4)) {
            return;
        }

        std::vector<unsigned char> Expanded{};
        if (Channels == 3) {
            const std::size_t Count{static_cast<std::size_t>(Width) * Height};
            Expanded.resize(Count * 4);
            for (std::size_t Index{0}; Index < Count; ++Index) {
                Expanded[Index * 4] = Pixels[Index * 3];
                Expanded[Index * 4 + 1] = Pixels[Index * 3 + 1];
                Expanded[Index * 4 + 2] = Pixels[Index * 3 + 2];
                Expanded[Index * 4 + 3] = 255;
            }
            Pixels = Expanded.data();
        }

        D3D11_TEXTURE2D_DESC Image{};
        Image.Width = static_cast<UINT>(Width);
        Image.Height = static_cast<UINT>(Height);
        Image.MipLevels = Mips ? 0 : 1;
        Image.ArraySize = 1;
        Image.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        Image.SampleDesc.Count = 1;
        Image.BindFlags = D3D11_BIND_SHADER_RESOURCE | (Mips ? D3D11_BIND_RENDER_TARGET : 0);
        Image.MiscFlags = Mips ? D3D11_RESOURCE_MISC_GENERATE_MIPS : 0;
        const D3D11_SUBRESOURCE_DATA Initial{Pixels, Image.Width * 4, 0};

        FImageTexture Result{};
        ComPtr<ID3D11Texture2D> Texture{};
        if (FAILED(Device->CreateTexture2D(&Image, Mips ? nullptr : &Initial, Texture.GetAddressOf())) || FAILED(Device->CreateShaderResourceView(Texture.Get(), nullptr, Result.View.GetAddressOf()))) {
            return;
        }

        D3D11_SAMPLER_DESC Sampler{};
        Sampler.Filter = D3D11_ENCODE_BASIC_FILTER(MinNearest ? D3D11_FILTER_TYPE_POINT : D3D11_FILTER_TYPE_LINEAR, MagNearest ? D3D11_FILTER_TYPE_POINT : D3D11_FILTER_TYPE_LINEAR, MinNearest ? D3D11_FILTER_TYPE_POINT : D3D11_FILTER_TYPE_LINEAR, D3D11_FILTER_REDUCTION_TYPE_STANDARD);
        Sampler.AddressU = WrapX ? D3D11_TEXTURE_ADDRESS_WRAP : D3D11_TEXTURE_ADDRESS_CLAMP;
        Sampler.AddressV = WrapY ? D3D11_TEXTURE_ADDRESS_WRAP : D3D11_TEXTURE_ADDRESS_CLAMP;
        Sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        Sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
        Sampler.MaxAnisotropy = 1;
        Sampler.MaxLOD = D3D11_FLOAT32_MAX;
        if (FAILED(Device->CreateSamplerState(&Sampler, Result.Sampler.GetAddressOf()))) {
            return;
        }

        if (Mips) {
            Context->UpdateSubresource(Texture.Get(), 0, nullptr, Pixels, Initial.SysMemPitch, 0);
            Context->GenerateMips(Result.View.Get());
        }

        ReleaseTexture(Id);
        Id = static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(Result.View.Get()));
        Textures.emplace(Id, std::move(Result));
    }
}

void TextureImageTools::Initialize(ID3D11Device* InDevice, ID3D11DeviceContext* InContext) {
    Device = InDevice;
    Context = InContext;
    InspectorReady = ImGuiTexInspect::ImplDX11_Init(Device, Context);
    ImGuiTexInspect::Init();
    ImGui::ImageEditor::SetFreeTextureCallback(ReleaseTexture);
    ImGui::ImageEditor::SetGenerateOrUpdateTextureCallback(UploadTexture);
    ImGui::ImageEditor::SetTextureSamplerCallback(ApplySampler);
}

void TextureImageTools::Shutdown() {
    ImGui::ImageEditor::Destroy();
    ImGui::ImageEditor::SetTextureSamplerCallback(nullptr);
    ImGui::ImageEditor::SetGenerateOrUpdateTextureCallback(nullptr);
    ImGui::ImageEditor::SetFreeTextureCallback(nullptr);
    EndFrame();
    Textures.clear();
    ImGuiTexInspect::Shutdown();
    ImGuiTexInspect::ImplDX11_Shutdown();
    InspectorReady = false;
    Device = nullptr;
    Context = nullptr;
}

bool TextureImageTools::IsInspectorReady() {
    return InspectorReady;
}

void TextureImageTools::RetireInspector(ImGuiTexInspect::Context* Inspector) {
    if (Inspector) {
        RetiredInspectors.push_back(Inspector);
    }
}

void TextureImageTools::RetireTexture(Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> Texture) {
    if (Texture) {
        RetiredViews.push_back(std::move(Texture));
    }
}

void TextureImageTools::EndFrame() {
    for (auto* Inspector : RetiredInspectors) {
        ImGuiTexInspect::DestroyContext(Inspector);
    }
    RetiredInspectors.clear();
    for (const ImTextureID Id : RetiredIds) {
        Textures.erase(Id);
    }
    RetiredIds.clear();
    RetiredViews.clear();
}
