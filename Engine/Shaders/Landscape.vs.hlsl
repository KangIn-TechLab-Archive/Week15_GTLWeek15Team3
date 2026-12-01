#include "LandscapeVertex.hlsli"
#include "MeshVertex.hlsli"

struct FLandscapeSurfaceVertex {
    FPixelInput mSurface;
    float2 mQuadPosition : TEXCOORD15;
};

FLandscapeSurfaceVertex VertexMain(FMeshVertexInput Input) {
    Input.mPosition = ApplyLandscapeGeometry(Input.mPosition);
    const float4 Texel = ReadLandscapeHeightmap(Input.mPosition.xy);
    const float3 Normal = {DecodeLandscapeNormal(Texel.ba)};
    const float3 Tangent = {float3(Normal.z, 0.0f, -Normal.x)};

    // 이동한 XY에 UV를 맞춰 메시 전환 순간 텍스처가 튀는 것을 줄입니다.
    if (LandscapeBaseQuads > 0u) {
        Input.mUV = Input.mPosition.xy / GetLandscapeTileWidth();
    }

    Input.mNormal = Normal;
    Input.mTangent = float4(dot(Tangent, Tangent) > 0.0f ? Tangent : float3(1.0f, 0.0f, 0.0f), 1.0f);

    FLandscapeSurfaceVertex Output;
    Output.mSurface = BuildPixelInput(Input);
    Output.mQuadPosition = Input.mPosition.xy * LandscapeHeightmapOriginAndQuadsPerMeter.z;
    return Output;
}
