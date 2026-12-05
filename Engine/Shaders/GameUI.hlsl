// 스크린 공간 게임 UI 사각형 및 텍스처 출력 셰이더

cbuffer GameUIConstants : register(b0) {
	float4 RectNDC;
	float4 UVRect;
	float4 Color;
	float4 Options;	// x: 1 = 텍스처 사용, y: 1 = sRGB 텍스처 (샘플 값을 다시 sRGB로 인코딩)
	float4 Effect;	// x: 1 = 액체 채움, y: 채움 비율, z: 물결 진폭(UV), w: 시간
};

struct FPixelInput {
	float4 Position : SV_POSITION;
	float2 UV : TEXCOORD0;
};

Texture2D UITexture : register(t0);
SamplerState UISampler : register(s0);

FPixelInput VertexMain(uint VertexId : SV_VertexID) {
	FPixelInput Output;

	float2 Corner;
	Corner.x = (VertexId == 1 || VertexId == 3) ? 1.0f : 0.0f;
	Corner.y = (VertexId >= 2) ? 1.0f : 0.0f;

	float PosX = lerp(RectNDC.x, RectNDC.z, Corner.x);
	float PosY = lerp(RectNDC.y, RectNDC.w, Corner.y);

	Output.Position = float4(PosX, PosY, 0.0f, 1.0f);
	Output.UV.x = lerp(UVRect.x, UVRect.z, Corner.x);
	Output.UV.y = lerp(UVRect.y, UVRect.w, Corner.y);

	return Output;
}

// 선형 → sRGB 인코딩 (PostProcess.hlsl의 LinearToSRGB와 같은 식)
float3 LinearToSRGB(float3 Color) {
	const float3 Clamped = saturate(Color);
	return lerp(12.92f * Clamped, 1.055f * pow(Clamped, 1.0f / 2.4f) - 0.055f, step(0.0031308f, Clamped));
}

// 텍스처 샘플 (sRGB 텍스처는 선형으로 디코딩된 값을 다시 인코딩해 원본 색으로 되돌림)
float4 SampleUI(float2 UV) {
	float4 Sampled = UITexture.Sample(UISampler, UV);

	if (Options.y > 0.5f) {
		Sampled.rgb = LinearToSRGB(Sampled.rgb);
	}

	return Sampled;
}

// 아래에서 차오르는 액체: 수면이 두 개의 사인파로 출렁이고, 내부 무늬가 천천히 흐르며, 수면 바로 아래가 밝게 빛남
float4 LiquidFill(float2 UV) {
	const float Time = Effect.w;
	const float Wave = sin(UV.x * 9.0f + Time * 2.6f) * 0.6f + sin(UV.x * 17.0f - Time * 3.7f) * 0.4f;
	const float Surface = (1.0f - Effect.y) + Wave * Effect.z;
	const float Pixel = max(fwidth(UV.y), 1e-4f);
	const float Mask = saturate((UV.y - Surface) / Pixel + 0.5f);

	float4 Sampled = float4(1.0f, 1.0f, 1.0f, 1.0f);

	if (Options.x > 0.5f) {
		// 색은 흐르는 좌표에서, 외곽선(알파)은 원래 좌표에서 읽어 테두리 모양 유지
		const float2 Flow = float2(sin(UV.y * 7.0f + Time * 1.3f), sin(UV.x * 6.0f - Time * 1.1f)) * 0.012f;
		Sampled.rgb = SampleUI(UV + Flow).rgb;
		Sampled.a = UITexture.Sample(UISampler, UV).a;
	}

	const float Foam = saturate(1.0f - (UV.y - Surface) / 0.035f);
	Sampled.rgb += Foam * 0.35f;
	Sampled.a *= Mask;

	return Sampled;
}

float4 PixelMain(FPixelInput Input) : SV_TARGET {
	float4 Sampled = float4(1.0f, 1.0f, 1.0f, 1.0f);

	if (Effect.x > 0.5f) {
		return LiquidFill(Input.UV) * Color;
	}

	if (Options.x > 0.5f) {
		Sampled = SampleUI(Input.UV);
	}

	return Sampled * Color;
}
