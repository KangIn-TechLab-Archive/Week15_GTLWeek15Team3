#include "LandscapeVertex.hlsli"
#include "ViewConstants.hlsli"

cbuffer ObjectConstants : register(b0) {
    row_major float4x4 World;
};

float4 VertexMain(float3 Position : POSITION) : SV_POSITION {
    // 표면과 같은 로컬 정점 위치를 광원 뷰로 투영합니다.
    Position = ApplyLandscapeGeometry(Position);

    return mul(mul(float4(Position, 1.0f), World), ViewProjection);
}
