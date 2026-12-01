#ifndef MacawLandscapeHoleMaskIncluded
#define MacawLandscapeHoleMaskIncluded

#include "LandscapeHeightmapConstants.hlsli"

Texture2D<uint> LandscapeHoleMask : register(t20);

void ApplyMacawPixelCoverage(float2 QuadPosition) {
    const int2 Quad = clamp(int2(floor(QuadPosition)), 0, int(LandscapeHoleMaskQuads) - 1);
    const float2 InQuad = saturate(QuadPosition - float2(Quad));
    const bool FirstTriangle = LandscapeCollisionTessFlag != 0.0f
        ? InQuad.y >= InQuad.x
        : InQuad.x + InQuad.y <= 1.0f;
    const uint HoleBit = FirstTriangle ? 1u : 2u;
    if ((LandscapeHoleMask.Load(int3(Quad, 0)) & HoleBit) != 0u) {
        discard;
    }
}

#endif
