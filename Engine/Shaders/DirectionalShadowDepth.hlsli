#ifndef MacawDirectionalShadowDepthIncluded
#define MacawDirectionalShadowDepthIncluded

cbuffer DirectionalShadowDepthConstants : register(b4) {
    float4 DirectionalShadowDirection;
    float4 DirectionalShadowBias;
};

float4 ApplyDirectionalShadowDepth(float4 Clip, float3 Normal, float3x3 ObjectInverse) {
    if (DirectionalShadowDirection.w == 0.0f) {
        return Clip;
    }

    const float3 WorldNormal = {mul(Normal, transpose(ObjectInverse))};
    const float NormalLengthSquared = {dot(WorldNormal, WorldNormal)};
    const float NoL = {saturate(abs(dot(WorldNormal, DirectionalShadowDirection.xyz)) * rsqrt(max(NormalLengthSquared, 1.0e-12f)))};
    const float Slope = {min(sqrt(saturate(1.0f - NoL * NoL)) / max(NoL, 1.0e-6f), DirectionalShadowBias.z)};
    const float Bias = {DirectionalShadowBias.x + DirectionalShadowBias.y * Slope};
    Clip.z = max(Clip.z, 0.0f) + Bias * Clip.w;
    return Clip;
}

#endif
