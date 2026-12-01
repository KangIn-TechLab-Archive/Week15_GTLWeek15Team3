#include "LandscapeVertex.hlsli"
#include "LandscapeWeightmap.hlsli"
#include "MeshVertex.hlsli"

FPixelInput VertexMain(FMeshVertexInput Input) {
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

    FPixelInput Output = BuildPixelInput(Input);
    const float2 LocalQuads = Input.mPosition.xy * LandscapeHeightmapOriginAndQuadsPerMeter.z;

    // LOD 모핑이 반영된 격자점을 Weightmap의 텍셀 중심에 맞춥니다.
    Output.mWeightmapUV = (LocalQuads + 0.5f) * LandscapeInverseWeightmapSize;
    return Output;
}
