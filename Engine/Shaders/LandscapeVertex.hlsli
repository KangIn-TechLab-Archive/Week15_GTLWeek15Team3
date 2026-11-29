Texture2D<float> LandscapeHeightmap : register(t13);

cbuffer LandscapeHeightmapConstants : register(b6) {
    float2 LandscapeHeightmapOrigin;
    float LandscapeQuadsPerMeter;
};

int2 GetLandscapeHeightmapSize() {
    uint Width = {0};
    uint Height = {0};
    LandscapeHeightmap.GetDimensions(Width, Height);

    return int2(Width, Height);
}

int2 GetLandscapeHeightmapTexel(float2 Position) {
    return int2(round(Position * LandscapeQuadsPerMeter + LandscapeHeightmapOrigin));
}

float ReadLandscapeHeight(int2 Texel, int2 Size) {
    const int2 Wrapped = {Texel & (Size - 1)};

    return LandscapeHeightmap.Load(int3(Wrapped, 0));
}
