#include "LandscapeVertex.hlsli"
#include "LandscapeHoleMask.hlsli"
#include "ViewConstants.hlsli"

cbuffer ObjectConstants : register(b0) {
    row_major float4x4 World;
};

struct FLandscapeDepthVertex {
    float4 mPosition : SV_POSITION;
    float2 mQuadPosition : TEXCOORD15;
};

FLandscapeDepthVertex VertexMain(float3 Position : POSITION) {
    // 표면과 같은 로컬 정점 위치를 광원 뷰로 투영합니다.
    Position = ApplyLandscapeGeometry(Position);

    FLandscapeDepthVertex Output;
    Output.mPosition = mul(mul(float4(Position, 1.0f), World), ViewProjection);
    Output.mQuadPosition = Position.xy * LandscapeHeightmapOriginAndQuadsPerMeter.z;
    return Output;
}

void PixelMain(FLandscapeDepthVertex Input) {
    ApplyMacawPixelCoverage(Input.mQuadPosition);
}
