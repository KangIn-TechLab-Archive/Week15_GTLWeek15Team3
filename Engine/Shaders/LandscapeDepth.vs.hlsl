#include "LandscapeVertex.hlsli"
#include "LandscapeHoleMask.hlsli"
#include "ViewConstants.hlsli"
#include "DirectionalShadowDepth.hlsli"

cbuffer ObjectConstants : register(b0) {
    row_major float4x4 World;
    row_major float4x4 WorldInverse;
};

struct FLandscapeDepthVertex {
    float4 mPosition : SV_POSITION;
    float2 mQuadPosition : TEXCOORD15;
};

FLandscapeDepthVertex VertexMain(float3 Position : POSITION) {
    // 표면 패스와 같은 월드 위치와 투영 경로를 사용합니다.
    Position = ApplyLandscapeGeometry(Position);
    const float3 WorldPosition = mul(float4(Position, 1.0f), World).xyz;

    FLandscapeDepthVertex Output = {(FLandscapeDepthVertex)0};
    const float4 Clip = {mul(float4(WorldPosition, 1.0f), ViewProjection)};
    const float3 Normal = {DirectionalShadowDirection.w != 0.0f ? DecodeLandscapeNormal(ReadLandscapeHeightmap(Position.xy).ba) : float3(0.0f, 0.0f, 1.0f)};
    Output.mPosition = ApplyDirectionalShadowDepth(Clip, Normal, (float3x3)WorldInverse);
    Output.mQuadPosition = Position.xy * LandscapeHeightmapOriginAndQuadsPerMeter.z;
    return Output;
}

void PixelMain(FLandscapeDepthVertex Input) {
    ApplyMacawPixelCoverage(Input.mQuadPosition);
}

static const float3 LandscapeLodColors[10] = {
    float3(0.35f, 0.75f, 0.95f),
    float3(0.35f, 0.85f, 0.55f),
    float3(0.90f, 0.80f, 0.30f),
    float3(0.95f, 0.50f, 0.30f),
    float3(0.85f, 0.40f, 0.70f),
    float3(0.55f, 0.45f, 0.90f),
    float3(0.20f, 0.30f, 0.95f),
    float3(0.15f, 0.65f, 0.60f),
    float3(0.95f, 0.25f, 0.25f),
    float3(0.90f, 0.90f, 0.90f),
};

float4 LodColorPixelMain(FLandscapeDepthVertex Input) : SV_TARGET {
#if defined(MacawLandscapeHoles)
    ApplyMacawPixelCoverage(Input.mQuadPosition);
#endif

    const uint ColorIndex = min(LandscapeDrawLod, 9u);
    return float4(LandscapeLodColors[ColorIndex], 0.45f);
}

float4 WireframePixelMain(FLandscapeDepthVertex Input) : SV_TARGET {
#if defined(MacawLandscapeHoles)
    ApplyMacawPixelCoverage(Input.mQuadPosition);
#endif

    return float4(0.025f, 0.025f, 0.025f, 0.85f);
}

cbuffer LandscapeBrushConstants : register(b9) {
    float4 LandscapeBrushCenterRadii;
    float4 LandscapeBrushColor;
};

float4 BrushPixelMain(FLandscapeDepthVertex Input) : SV_TARGET {
    const float Distance = {length(Input.mQuadPosition - LandscapeBrushCenterRadii.xy)};
    const float Remaining = {LandscapeBrushCenterRadii.z - Distance};
    const float EdgeWidth = {max(fwidth(Distance), 0.0001f)};
    const float Coverage = {saturate(Remaining / EdgeWidth)};
    const float FalloffWidth = {max(LandscapeBrushCenterRadii.z - LandscapeBrushCenterRadii.w, 0.0001f)};
    const float Alpha = {saturate(Remaining / FalloffWidth)};
    const float Weight = {Alpha * Alpha * (3.0f - 2.0f * Alpha)};

    clip(Remaining);
#if defined(MacawLandscapeHoles)
    ApplyMacawPixelCoverage(Input.mQuadPosition);
#endif

    return float4(LandscapeBrushColor.rgb, Coverage * lerp(0.18f, 0.55f, Weight));
}
