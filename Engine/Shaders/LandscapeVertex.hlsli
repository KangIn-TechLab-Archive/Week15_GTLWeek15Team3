Texture2D<float4> LandscapeHeightmap : register(t13);

cbuffer LandscapeHeightmapConstants : register(b6) {
    float4 LandscapeHeightmapOriginAndQuadsPerMeter;
    float2 LandscapeHeightRange;
};

float4 ReadLandscapeHeightmap(float2 Position) {
    uint Width = {0};
    uint Height = {0};
    LandscapeHeightmap.GetDimensions(Width, Height);

    const int2 Texel = {int2(round(Position * LandscapeHeightmapOriginAndQuadsPerMeter.z + LandscapeHeightmapOriginAndQuadsPerMeter.xy))};
    const int2 Clamped = {clamp(Texel, int2(0, 0), int2(Width, Height) - 1)};

    return LandscapeHeightmap.Load(int3(Clamped, 0));
}

float DecodeLandscapeHeight(float2 EncodedHeight) {
    const uint2 Bytes = {uint2(round(EncodedHeight * 255.0f))};
    const float Weight = {float((Bytes.x << 8) | Bytes.y) / 65535.0f};
    precise float Height = {(1.0f - Weight) * LandscapeHeightRange.x + Weight * LandscapeHeightRange.y};

    return Height;
}

float3 DecodeLandscapeNormal(float2 EncodedNormal) {
    const float2 NormalXY = {(round(EncodedNormal * 255.0f) - 128.0f) / 127.0f};

    return float3(NormalXY, sqrt(saturate(1.0f - dot(NormalXY, NormalXY))));
}

cbuffer LandscapeLodConstants : register(b7) {
    uint LandscapeBaseQuads;
    uint LandscapeDrawLod;
    uint LandscapeMaxLod;
    float LandscapeInteriorLod;
    float4 LandscapeEdgeLods; // -X, +X, -Y, +Y
};

uint GetLandscapeQuadsAtLod(uint Lod) {
    return ((LandscapeBaseQuads + 1u) >> Lod) - 1u;
}

float GetLandscapeTileWidth() {
    return float(LandscapeBaseQuads) / LandscapeHeightmapOriginAndQuadsPerMeter.z;
}

float2 GetLandscapeGridXY(uint2 Index, uint Quads, float TileWidth) {
    precise float2 XY = (float2(Index) / float(Quads)) * TileWidth;
    XY.x = Index.x == Quads ? TileWidth : XY.x;
    XY.y = Index.y == Quads ? TileWidth : XY.y;
    return XY;
}

float GetLandscapeVertexLod(uint2 Index, uint DrawQuads) {
    // 코너는 모든 LOD에서 같은 좌표와 높이를 샘플링합니다.
    if (Index.x == 0u) return LandscapeEdgeLods.x;
    if (Index.x == DrawQuads) return LandscapeEdgeLods.y;
    if (Index.y == 0u) return LandscapeEdgeLods.z;
    if (Index.y == DrawQuads) return LandscapeEdgeLods.w;
    return LandscapeInteriorLod;
}

float3 ApplyLandscapeGeometry(float3 Position) {
    precise float2 XY = Position.xy;
    precise float Height = 0.0f;

    if (LandscapeBaseQuads == 0u) {
        Height = DecodeLandscapeHeight(ReadLandscapeHeightmap(XY).rg);
    } else {
        const float TileWidth = GetLandscapeTileWidth();
        const uint DrawQuads = GetLandscapeQuadsAtLod(LandscapeDrawLod);
        const uint2 DrawIndex = uint2(round(Position.xy * (float(DrawQuads) / TileWidth)));
        const float Lod = clamp(GetLandscapeVertexLod(DrawIndex, DrawQuads), float(LandscapeDrawLod), float(LandscapeMaxLod));
        const uint SourceLod = uint(Lod);

        // 해상도 차이만큼 인덱스를 접어 양쪽 타일이 같은 에지 정점을 참조합니다.
        const uint2 SourceIndex = DrawIndex >> (SourceLod - LandscapeDrawLod);
        XY = GetLandscapeGridXY(SourceIndex, GetLandscapeQuadsAtLod(SourceLod), TileWidth);
        Height = DecodeLandscapeHeight(ReadLandscapeHeightmap(XY).rg);

        const float Morph = frac(Lod);
        if (Morph > 0.0f && SourceLod < LandscapeMaxLod) {
            // 다음 LOD의 XY와 높이를 각각 읽고 XYZ를 함께 보간합니다.
            const float2 TargetXY = GetLandscapeGridXY(SourceIndex >> 1u, GetLandscapeQuadsAtLod(SourceLod + 1u), TileWidth);
            const float TargetHeight = DecodeLandscapeHeight(ReadLandscapeHeightmap(TargetXY).rg);
            XY = lerp(XY, TargetXY, Morph);
            Height = lerp(Height, TargetHeight, Morph);
        }
    }

    return float3(XY, Position.z + Height);
}
