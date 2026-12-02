#ifndef MacawLandscapeHeightmapConstantsIncluded
#define MacawLandscapeHeightmapConstantsIncluded

cbuffer LandscapeHeightmapConstants : register(b6) {
    float4 LandscapeHeightmapOriginAndQuadsPerMeter;
    float2 LandscapeHeightRange;
    float LandscapeHoleMaskQuads;
    float LandscapeCollisionTessFlag;
};

#endif
