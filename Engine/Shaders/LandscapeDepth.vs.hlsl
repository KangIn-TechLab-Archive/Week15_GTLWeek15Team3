#include "LandscapeVertex.hlsli"
#include "ViewConstants.hlsli"

cbuffer ObjectConstants : register(b0) {
    row_major float4x4 World;
};

float4 VertexMain(float3 Position : POSITION) : SV_POSITION {
    Position.z += ReadLandscapeHeight(GetLandscapeHeightmapTexel(Position.xy), GetLandscapeHeightmapSize());

    return mul(mul(float4(Position, 1.0f), World), ViewProjection);
}
