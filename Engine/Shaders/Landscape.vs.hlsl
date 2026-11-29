#include "LandscapeVertex.hlsli"
#include "MeshVertex.hlsli"

FPixelInput VertexMain(FMeshVertexInput Input) {
    const int2 Size = {GetLandscapeHeightmapSize()};
    const int2 Texel = {GetLandscapeHeightmapTexel(Input.mPosition.xy)};
    const float Left = {ReadLandscapeHeight(Texel - int2(1, 0), Size)};
    const float Right = {ReadLandscapeHeight(Texel + int2(1, 0), Size)};
    const float Down = {ReadLandscapeHeight(Texel - int2(0, 1), Size)};
    const float Up = {ReadLandscapeHeight(Texel + int2(0, 1), Size)};
    const float2 Slope = {float2(Right - Left, Up - Down) * (0.5f * LandscapeQuadsPerMeter)};

    Input.mPosition.z += ReadLandscapeHeight(Texel, Size);
    Input.mNormal = float3(-Slope, 1.0f);
    Input.mTangent = float4(1.0f, 0.0f, Slope.x, 1.0f);

    return BuildPixelInput(Input);
}
