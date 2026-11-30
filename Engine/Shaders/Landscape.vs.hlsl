#include "LandscapeVertex.hlsli"
#include "MeshVertex.hlsli"

FPixelInput VertexMain(FMeshVertexInput Input) {
    const float4 Texel = {ReadLandscapeHeightmap(Input.mPosition.xy)};
    const float3 Normal = {DecodeLandscapeNormal(Texel.ba)};
    const float3 Tangent = {float3(Normal.z, 0.0f, -Normal.x)};

    Input.mPosition.z += DecodeLandscapeHeight(Texel.rg);
    Input.mNormal = Normal;
    Input.mTangent = float4(dot(Tangent, Tangent) > 0.0f ? Tangent : float3(1.0f, 0.0f, 0.0f), 1.0f);

    return BuildPixelInput(Input);
}
