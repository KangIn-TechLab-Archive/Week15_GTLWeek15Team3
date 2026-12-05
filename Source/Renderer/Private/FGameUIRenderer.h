#pragma once

#include "Core/Math/FVector2.h"
#include "Core/Math/FVector4.h"
#include "Core/Types.h"
#include "RenderCore/TConstantBuffer.h"

#include <d3d11.h>
#include <wrl/client.h>
#include <span>

namespace Engine {
	struct FWidgetDrawList;
}

namespace Renderer {

	class FTextRenderer;

	// 이름으로 고르는 추가 게임 UI 폰트 (Engine/Content/Fonts/GameUI_<이름>.json)
	struct FGameUINamedFont {
		Core::FString mName{};
		Renderer::FTextRenderer* mRenderer{};
	};

	// 스크린 공간 게임 UI 드로우 리스트를 그래픽스 파이프라인으로 출력하는 렌더러
	class FGameUIRenderer {
	private:
		struct FGameUIConstants {
			FVector4 mRectNDC{};
			FVector4 mUVRect{};
			FVector4 mColor{};
			FVector4 mOptions{};
			FVector4 mEffect{};
		};

	public:
		FGameUIRenderer();
		~FGameUIRenderer();

	public:
		bool Initialize(ID3D11Device* Device);
		bool CreateShaders(ID3D11Device* Device, std::span<const Uint8> VertexCode, std::span<const Uint8> PixelCode);
		// 텍스트 명령의 폰트 이름이 NamedFonts에 있으면 그 폰트, 없거나 비어 있으면 TextRenderer(기본 폰트)로 그림
		Uint32 Render(ID3D11Device* Device, ID3D11DeviceContext* Context, const Engine::FWidgetDrawList& DrawList, const FVector2& ViewportSize, Renderer::FTextRenderer* TextRenderer, std::span<const FGameUINamedFont> NamedFonts, ID3D11BlendState* BlendState, ID3D11DepthStencilState* DepthDisabledState);
		std::size_t GetResourceBytes() const;

	private:
		RenderCore::TConstantBuffer<FGameUIConstants> mConstants{};
		Microsoft::WRL::ComPtr<ID3D11VertexShader> mVertexShader{};
		Microsoft::WRL::ComPtr<ID3D11PixelShader> mPixelShader{};
		Microsoft::WRL::ComPtr<ID3D11SamplerState> mSampler{};
		Microsoft::WRL::ComPtr<ID3D11RasterizerState> mRasterizer{};
	};

}
