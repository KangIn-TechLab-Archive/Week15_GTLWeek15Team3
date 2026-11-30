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
