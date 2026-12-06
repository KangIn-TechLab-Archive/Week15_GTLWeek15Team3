/**
 * @file FShadowResources.cpp
 * @brief 광원별 그림자 맵의 아틀라스 할당·행렬과 셰이더·미리보기 자원을 관리합니다.
 * @ingroup Renderer
 */

#include "Core/Types.h"
#include "Core/Literals/AngleFunctions.h"
#include "FShadowResources.h"

#include "FMeshPass.h"
#include "FScene.h"
#include "FScenePrimitive.h"
#include "CoreUObject/Reflection/NewObject.h"

#include <d3dcompiler.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <numeric>
#include <utility>

using namespace Core::Literals;

namespace Renderer {

    /**
     * @brief 그림자 내장 셰이더와 아틀라스 구성에 사용하는 내부 도우미입니다.
     */
    namespace {

        static_assert(sizeof(FGpuShadow) == 144);

        /**
         * @brief 그림자 타일의 각 가장자리에 확보하는 보호 픽셀 수입니다.
         */
        constexpr Uint32 Guard{4};
        constexpr Uint32 LargeSpotSize{8192};
        constexpr UINT LargeSpotTextureSlot{21};

        /**
         * @brief 그림자 아틀라스 미리보기 패스의 내장 HLSL 소스입니다.
         */
        constexpr char ShadowShader[]{"struct FOutput { float4 mPosition : SV_POSITION; float2 mUV : TEXCOORD0; };" "FOutput PreviewVertex(uint Index : SV_VertexID) { FOutput Output = {(FOutput)0}; Output.mUV = float2((Index << 1) & 2, Index & 2); Output.mPosition = float4(Output.mUV * float2(2, -2) + float2(-1, 1), 0, 1); return Output; }" "Texture2D<float> Atlas : register(t5);" "float4 PreviewPixel(FOutput Input) : SV_TARGET { uint Width = {0}; uint Height = {0}; Atlas.GetDimensions(Width, Height); float Depth = {Atlas.Load(int3(min(uint2(Input.mUV * float2(Width, Height)), uint2(Width - 1, Height - 1)), 0))}; float Value = {pow(saturate(Depth), 32)}; return float4(Value, Value, Value, 1); }"};

        /**
         * @brief 내장 그림자 HLSL의 지정한 진입점을 컴파일합니다.
         * @param[in] Entry 컴파일할 HLSL 진입점 이름입니다.
         * @param[in] Profile 컴파일 대상 셰이더 프로필입니다.
         * @param[out] Code 생성한 셰이더 바이트코드를 받을 COM 포인터입니다.
         * @return 셰이더 바이트코드 생성에 성공하면 true입니다.
         */
        bool CompileShadow(const char* Entry, const char* Profile, Microsoft::WRL::ComPtr<ID3DBlob>& Code) {
            Microsoft::WRL::ComPtr<ID3DBlob> Errors{};
            UINT CompileFlags{D3DCOMPILE_ENABLE_STRICTNESS};

#ifdef _DEBUG
            CompileFlags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#else
            CompileFlags |= D3DCOMPILE_OPTIMIZATION_LEVEL3;
#endif

            return SUCCEEDED(D3DCompile(ShadowShader, sizeof(ShadowShader) - 1, "ShadowAtlas", nullptr, nullptr, Entry, Profile, CompileFlags, 0, Code.GetAddressOf(), Errors.GetAddressOf()));
        }

        /**
         * @brief 광원 방향과 평행하지 않은 뷰 행렬용 위쪽 축을 선택합니다.
         * @param[in] Direction 광원이 비추는 월드 공간 방향입니다.
         * @return 안정적인 LookTo() 계산에 사용할 월드 Y축 또는 Z축입니다.
         */
        FVector LightUp(const FVector& Direction) {
            return std::abs(Direction.z) > 0.95f ? FVector{0.0f, 1.0f, 0.0f} : FVector{0.0f, 0.0f, 1.0f};
        }

        /**
         * @brief 그림자 바이어스 프리셋 범위를 검증하고 잘못된 값은 기본값으로 대체합니다.
         * @param Preset 유효 범위 안의 그림자 바이어스 단계입니다.
         * @return 유효한 프리셋 단계입니다.
         */
        Engine::EShadowBiasPreset ValidBiasPreset(Engine::EShadowBiasPreset Preset) {
            return static_cast<Uint32>(Preset) < Engine::ShadowBiasPresetCount ? Preset : Engine::DefaultShadowBiasPreset;
        }

        Engine::EShadowBiasPreset QuantizeBiasPreset(float Bias, float Step) {
            if (!std::isfinite(Bias)) {
                return Engine::DefaultShadowBiasPreset;
            }

            const float MaximumLevel{static_cast<float>(Engine::ShadowBiasPresetCount - 1)};
            const float Level{std::round(std::clamp(Bias / Step, 0.0f, MaximumLevel))};

            return static_cast<Engine::EShadowBiasPreset>(Level);
        }

        Engine::EShadowBiasPreset SelectDepthBiasPreset(const Renderer::FGpuShadow& Map, Uint32 Resolution) {
            constexpr float DepthUnits{static_cast<float>((1u << 24) - 1u)};
            constexpr float MinimumOffset{(0.25_mm).GetBase()};
            constexpr float MaximumOffset{(3_mm).GetBase()};
            constexpr float ReferenceDepthFraction{0.25f};
            constexpr float TexelFraction{0.25f};
            const float NearPlane{Map.mSoftness.z};
            const float FarPlane{Map.mSoftness.w};
            const float DepthRange{FarPlane - NearPlane};
            float WorldTexelSize{1.0f / (Map.mSoftness.y * static_cast<float>(Resolution))};
            float DepthScale{1.0f / DepthRange};

            if (NearPlane > 0.0f) {
                const float ReferenceDepth{NearPlane + DepthRange * ReferenceDepthFraction};
                WorldTexelSize *= ReferenceDepth;
                DepthScale *= (NearPlane / ReferenceDepth) * (FarPlane / ReferenceDepth);
            }

            const float WorldOffset{std::clamp(WorldTexelSize * TexelFraction, MinimumOffset, MaximumOffset)};

            return QuantizeBiasPreset(WorldOffset * DepthScale * DepthUnits, static_cast<float>(Engine::ShadowDepthBiasStep));
        }

        Engine::EShadowBiasPreset SelectSlopeBiasPreset(const Renderer::FGpuShadow& Map, const RenderCore::FShadowSettings& Settings) {
            float FilterRadius{};

            if (Settings.mFilter == RenderCore::EShadowFilter::PCF) {
                FilterRadius = static_cast<float>(Settings.mPCFSize / 2);
            } else if (Settings.mFilter == RenderCore::EShadowFilter::PCSS) {
                const float RepresentativeRadius{Map.mSoftness.x > 0.0f ? 3.0f : 1.0f};
                FilterRadius = std::min(RepresentativeRadius, Settings.mPCSSMaxFilterTexels);
            }

            return QuantizeBiasPreset(0.5f + FilterRadius, Engine::ShadowSlopeBiasStep);
        }

        float GetCascadeSplit(float NearDistance, float FarDistance, float Exponent, Uint32 Split, Uint32 Count) {
            if (Split == 0) {
                return NearDistance;
            }

            if (Split == Count) {
                return FarDistance;
            }

            float Weight{1.0f};
            float Total{};
            float Accumulated{};

            for (Uint32 Index{}; Index < Count; ++Index) {
                Total += Weight;
                if (Index < Split) {
                    Accumulated += Weight;
                }

                Weight *= Exponent;
            }

            return std::lerp(NearDistance, FarDistance, Accumulated / Total);
        }

        Core::TStaticArray<FVector, 8> GetCascadeCorners(const Engine::FSceneView& View, float NearDistance, float FarDistance) {
            const FVector Right{View.mView(0, 0), View.mView(1, 0), View.mView(2, 0)};
            const FVector Up{View.mView(0, 1), View.mView(1, 1), View.mView(2, 1)};
            const FVector Forward{View.mForward.Normalized()};
            Core::TStaticArray<FVector, 8> Corners{};

            for (Index_t Index{}; Index < Corners.size(); ++Index) {
                const float Depth{Index < 4 ? NearDistance : FarDistance};
                const float Scale{View.mOrthographic ? 1.0f : Depth};
                const float XOffset{View.mOrthographic ? View.mProjection(3, 0) : View.mProjection(2, 0)};
                const float YOffset{View.mOrthographic ? View.mProjection(3, 1) : View.mProjection(2, 1)};
                const float X{((Index & 1 ? 1.0f : -1.0f) - XOffset) * Scale / View.mProjection(0, 0)};
                const float Y{((Index & 2 ? 1.0f : -1.0f) - YOffset) * Scale / View.mProjection(1, 1)};
                Corners[Index] = Forward * Depth + Right * X + Up * Y;
            }

            return Corners;
        }

        FDirectionalShadowCull MakeDirectionalCasterVolume(const Engine::FSceneView& View, const Core::TStaticArray<FVector, 8>& Corners, const FVector& Direction, float MinimumLightDepth, bool FarCascade) {
            constexpr Core::TStaticArray<Core::TStaticArray<Index_t, 3>, 6> Faces{{{0, 1, 2}, {4, 5, 6}, {0, 2, 4}, {1, 3, 5}, {0, 1, 4}, {2, 3, 6}}};
            constexpr Core::TStaticArray<Core::TStaticArray<Index_t, 2>, 12> Edges{{{0, 1}, {1, 3}, {3, 2}, {2, 0}, {4, 5}, {5, 7}, {7, 6}, {6, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}}};
            const FVector InteriorPoint{std::accumulate(Corners.begin(), Corners.end(), FVector{}) / static_cast<float>(Corners.size())};
            FDirectionalShadowCull Cull{};
            Cull.mOrigin = View.mLocation;
            Cull.mFarCascade = FarCascade;
            const float MinimumScreenRadius{0.01f / std::max(std::abs(View.mProjection(0, 0)), std::abs(View.mProjection(1, 1)))};
            Cull.mMinimumScreenRadiusSquared = View.mOrthographic ? 0.0f : MinimumScreenRadius * MinimumScreenRadius;

            for (const auto& Face : Faces) {
                const FVector& A{Corners[Face[0]]};
                FVector Normal{(Corners[Face[1]] - A).Cross(Corners[Face[2]] - A).Normalized()};
                if (Normal.Dot(InteriorPoint - A) < 0.0f) {
                    Normal = -Normal;
                }

                if (Normal.Dot(Direction) <= 0.0f) {
                    Cull.mPlanes[Cull.mPlaneCount++] = {Normal, -Normal.Dot(A)};
                }
            }

            for (const auto& Edge : Edges) {
                const FVector& A{Corners[Edge[0]]};
                FVector Normal{(Corners[Edge[1]] - A).Cross(Direction).Normalized()};
                if (Normal.LengthSquared() == 0.0f) {
                    continue;
                }

                if (Normal.Dot(InteriorPoint - A) < 0.0f) {
                    Normal = -Normal;
                }

                const bool Supporting{std::ranges::all_of(Corners, [&](const FVector& Corner) {
                    return Normal.Dot(Corner - A) >= -(0.001_m).GetBase();
                })};

                if (Supporting) {
                    Cull.mPlanes[Cull.mPlaneCount++] = {Normal, -Normal.Dot(A)};
                }
            }

            Cull.mPlanes[Cull.mPlaneCount++] = {Direction, -MinimumLightDepth};
            return Cull;
        }

        void SetupDirectionalCascade(const Engine::FSceneView& View, const Engine::FLightSceneProxy& Light, const RenderCore::FShadowSettings& Settings, float NearDistance, float FarDistance, Uint32 Resolution, bool FarCascade, FGpuShadow& Map, FDirectionalShadowCull& Cull, Core::TStaticArray<FVector4, 2>& DepthConstants) {
            const FVector Direction{Light.mDirection.Normalized()};
            const FVector Forward{View.mForward.Normalized()};
            const auto Corners{GetCascadeCorners(View, NearDistance, FarDistance)};
            const float NearWidthSquared{(Corners[0] - Forward * NearDistance).LengthSquared()};
            const float FarWidthSquared{(Corners[4] - Forward * FarDistance).LengthSquared()};
            const float CenterDepth{std::clamp((NearDistance + FarDistance) * 0.5f + (FarWidthSquared - NearWidthSquared) / (2.0f * (FarDistance - NearDistance)), NearDistance, FarDistance)};
            const FVector Center{Forward * CenterDepth};
            float RadiusSquared{};

            for (const FVector& Corner : Corners) {
                RadiusSquared = std::max(RadiusSquared, (Corner - Center).LengthSquared());
            }

            constexpr float RadiusStep{(0.01_m).GetBase()};
            constexpr float SnapTexels{4.0f};
            const float Radius{std::max(RadiusStep, std::ceil(std::sqrt(RadiusSquared) / RadiusStep) * RadiusStep)};
            const float Extent{Radius * static_cast<float>(Resolution) / (static_cast<float>(Resolution) - 2.0f * SnapTexels)};
            const FMatrix Rotation{FMatrix::LookTo({}, Direction, LightUp(Direction))};
            const FVector LightCenter{Rotation.TransformPosition(View.mLocation + Center)};
            const float SnapStep{2.0f * Extent * SnapTexels / static_cast<float>(Resolution)};
            const float CenterX{LightCenter.x - std::fmod(LightCenter.x, SnapStep)};
            const float CenterY{LightCenter.y - std::fmod(LightCenter.y, SnapStep)};
            const float DepthExtent{std::max(Radius, (50_m).GetBase())};
            const float DepthRange{2.0f * DepthExtent};
            FMatrix Projection{FMatrix::Orthographic(2.0f * Extent, 2.0f * Extent, LightCenter.z - DepthExtent, LightCenter.z + DepthExtent)};
            Projection(3, 0) = -CenterX / Extent;
            Projection(3, 1) = -CenterY / Extent;

            Map.mViewProjection = Rotation * Projection;
            Map.mSoftness = {Core::Math::Tan(Light.mShadowSourceAngle), 0.5f / Extent, 0.0f, DepthRange};

            const float TexelScale{Radius / static_cast<float>(Resolution)};
            const float BaseBias{Settings.mCSMDepthBias * (0.01_m).GetBase() / DepthRange * Light.mShadowBias};
            const float ConstantBias{BaseBias * std::lerp(1.0f, TexelScale / (0.01_m).GetBase(), Light.mShadowCascadeBiasDistribution)};
            const float SlopeBias{ConstantBias * Settings.mCSMSlopeScaleDepthBias * Light.mShadowSlopeBias};
            Map.mReceiverTransition = BaseBias * TexelScale / (0.01_m).GetBase();
            Map.mReceiverBias = Settings.mCSMReceiverBias;

            DepthConstants = {{{Direction, 1.0f}, {ConstantBias, SlopeBias, 1.0f, 0.0f}}};
            const float MinimumLightDepth{Center.Dot(Direction) - std::max(Radius, (10485.76_m).GetBase())};
            Cull = MakeDirectionalCasterVolume(View, Corners, Direction, MinimumLightDepth, FarCascade);
        }
    }

    bool FDirectionalShadowCull::Intersects(const FBox& Bounds, bool CastFarShadow) const {
        if (mFarCascade && !CastFarShadow) {
            return false;
        }

        const FVector Center{(Bounds.mMinimum + Bounds.mMaximum) * 0.5f - mOrigin};
        const FVector Extent{(Bounds.mMaximum - Bounds.mMinimum) * 0.5f};
        if (Extent.LengthSquared() < mMinimumScreenRadiusSquared * Center.LengthSquared()) {
            return false;
        }

        for (Index_t Index{}; Index < mPlaneCount; ++Index) {
            const FVector4& Plane{mPlanes[Index]};
            const float Distance{Plane.x * Center.x + Plane.y * Center.y + Plane.z * Center.z + Plane.w};
            const float Radius{std::abs(Plane.x) * Extent.x + std::abs(Plane.y) * Extent.y + std::abs(Plane.z) * Extent.z};
            if (Distance + Radius < -(0.001_m).GetBase()) {
                return false;
            }
        }

        return true;
    }

    /**
     * @brief 광원의 그림자 맵이 현재 뷰의 화면에 영향을 줄 수 있는지 검사합니다.
     */
    bool Renderer::FShadowResources::AffectsView(const Engine::FLightSceneProxy& Light, std::span<const FBox> Receivers, std::span<const FBox> Casters) {
        if (Light.mType == Engine::ELightType::Directional) {
            return !Receivers.empty() && !Casters.empty();
        }

        const FVector& Center{Light.mPosition};
        const Core::FLength Radius{Light.mAttenuationRadius};
        const FMatrix SpotMatrix{Light.mType == Engine::ELightType::Spot ? FMatrix::LookTo(Center, Light.mDirection, LightUp(Light.mDirection)) * FMatrix::Perspective(std::clamp(Light.mOuterConeAngle * 2.0f, 1_deg, 179_deg), 1.0f, std::min(0.05_m, Radius * 0.01f), Radius) : FMatrix{}};
        const auto IsInRange{[&](const FBox& Bounds) {
            if (Light.mType == Engine::ELightType::Spot) {
                return Renderer::FMeshPass::IsVisible(SpotMatrix, Bounds);
            }

            const float X{std::clamp(Center.x, Bounds.mMinimum.x, Bounds.mMaximum.x) - Center.x};
            const float Y{std::clamp(Center.y, Bounds.mMinimum.y, Bounds.mMaximum.y) - Center.y};
            const float Z{std::clamp(Center.z, Bounds.mMinimum.z, Bounds.mMaximum.z) - Center.z};

            return Core::FArea::FromBase(X * X + Y * Y + Z * Z) <= Radius * Radius;
        }};

        return std::any_of(Receivers.begin(), Receivers.end(), IsInRange) && std::any_of(Casters.begin(), Casters.end(), IsInRange);
    }

    /**
     * @brief 이번 뷰의 타일을 담을 깊이 아틀라스와 샘플링 상수 버퍼 확보
     */
    bool Renderer::FShadowResources::CreateResources(ID3D11Device* Device, Uint32 AtlasSize) {
        Core::FString Error{};
        return (mViewBuffer.IsCreated() || mViewBuffer.Create(Device, Error)) &&
            (AtlasSize == 0 || CreateDepthTexture(Device, AtlasSize, false)) &&
            (!mUsesLargeSpot || CreateDepthTexture(Device, LargeSpotSize, true));
    }

    bool Renderer::FShadowResources::CreateDepthTexture(ID3D11Device* Device, Uint32 Size, bool LargeSpot) {
        auto& Depth{LargeSpot ? mLargeSpotDepth : mAtlas};
        if (Depth != nullptr && Depth->GetSizeX() == Size) {
            return true;
        }

        auto Texture{CoreUObject::NewObject<Asset::UTexture2D>()};
        if (!Texture->Configure(Size, Size, Asset::ETextureFormat::D24S8, Asset::ETextureUsage::DepthStencil | Asset::ETextureUsage::ShaderResource) || !Texture->CreateResources(Device)) {
            return false;
        }

        // 교체한 텍스처의 타일만 무효화. 다른 텍스처에 남아 있는 깊이와 캐시는 유지
        Depth = std::move(Texture);
        mTileCache.InvalidateIf([LargeSpot](const Renderer::FShadowTileKey&, const Renderer::FShadowTileStamp& Cached) {
            return Cached.mLargeSpot == LargeSpot;
        });
        mPreviewDirty = true;
        return true;
    }

    bool Renderer::FShadowResources::HasRegularAtlas() const {
        return mMaps.size() > (mUsesLargeSpot ? 1u : 0u);
    }

    bool Renderer::FShadowResources::CreatePreviewResources(ID3D11Device* Device) {
        auto Preview{CoreUObject::NewObject<Asset::UTexture2D>()};
        if (!Preview->Configure(2048, 2048, Asset::ETextureFormat::RGBA8, Asset::ETextureUsage::RenderTarget | Asset::ETextureUsage::ShaderResource) || !Preview->CreateResources(Device)) {
            return false;
        }

        Microsoft::WRL::ComPtr<ID3DBlob> PreviewVertexCode{};
        Microsoft::WRL::ComPtr<ID3DBlob> PreviewPixelCode{};

        if (!CompileShadow("PreviewVertex", "vs_5_0", PreviewVertexCode) || !CompileShadow("PreviewPixel", "ps_5_0", PreviewPixelCode)) {
            return false;
        }

        D3D11_DEPTH_STENCIL_DESC Depth{};
        Depth.DepthEnable = false;
        Depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        Depth.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;

        if (FAILED(Device->CreateVertexShader(PreviewVertexCode->GetBufferPointer(), PreviewVertexCode->GetBufferSize(), nullptr, mPreviewVertexShader.ReleaseAndGetAddressOf())) || FAILED(Device->CreatePixelShader(PreviewPixelCode->GetBufferPointer(), PreviewPixelCode->GetBufferSize(), nullptr, mPreviewPixelShader.ReleaseAndGetAddressOf())) || FAILED(Device->CreateDepthStencilState(&Depth, mPreviewDepthState.ReleaseAndGetAddressOf()))) {
            return false;
        }

        mPreview = std::move(Preview);

        return true;
    }

    /**
     * @brief 광원 우선순위에 따라 그림자 타일과 캐스케이드·큐브 면 행렬을 구성합니다.
     */
    Uint32 Renderer::FShadowResources::Build(const Renderer::FScene& Scene, const Engine::FSceneViewFamily& Family, RenderCore::FRenderStats& Stats) {
        mAllocator.Reset();
        mMaps.clear();
        mTileDepths.clear();
        mTiles.clear();
        mLightRanges.assign(Scene.GetLights().size(), {});
        mDirectionalShadowStart = 0;
        mDirectionalShadowCount = 0;
        mDirectionalShadowDirection = {};

        Core::TArray<Index_t> Order{};
        bool HasLocalShadow{};
        for (Index_t Index{}; Index < Scene.GetLights().size(); ++Index) {
            const auto& Light{Scene.GetLights()[Index]};
            if (Light.mVisible && Light.mIntensity > 0.0f && Light.mCastShadows && Light.mType != Engine::ELightType::Ambient) {
                Order.push_back(Index);
                HasLocalShadow |= Light.mType != Engine::ELightType::Directional;
            }
        }

        Core::TArray<FBox> CasterBounds{};
        Core::TArray<FBox> ReceiverBounds{};
        if (mSettings.mSkipUnseenLights && !Order.empty()) {
            for (const Renderer::FScenePrimitive& Primitive : Scene.GetPrimitives()) {
                if (Primitive.mProxy->mSprite.has_value() || Primitive.mProxy->mText.has_value()) {
                    continue;
                }

                if (Primitive.mProxy->mCastShadow) {
                    CasterBounds.push_back(Primitive.mProxy->mBounds);
                }
                if (Primitive.mProxy->mReceiveShadow && Renderer::FMeshPass::IsVisible(Family.mView.mViewProjection, Primitive.mProxy->mBounds)) {
                    ReceiverBounds.push_back(Primitive.mProxy->mBounds);
                }

                // 방향광만 그림자를 만들면 범위 검사에 필요한 것은 생성 물체와 가시 수신 물체가 각각 하나 이상인지 여부
                if (!HasLocalShadow && !CasterBounds.empty() && !ReceiverBounds.empty()) {
                    break;
                }
            }
        }

        std::stable_sort(Order.begin(), Order.end(), [&Scene](Index_t First, Index_t Second) {
            const Engine::FLightSceneProxy& A{Scene.GetLights()[First]};
            const Engine::FLightSceneProxy& B{Scene.GetLights()[Second]};
            return A.mShadowResolution * A.mShadowResolutionScale > B.mShadowResolution * B.mShadowResolutionScale;
        });

        Uint32 RequiredExtent{};
        bool HasDirectional{};
        const auto RequestedTileSize{[](const Engine::FLightSceneProxy& Light) {
            return std::bit_ceil(static_cast<Uint32>(std::clamp(Light.mShadowResolution * Light.mShadowResolutionScale, 64.0f, static_cast<float>(LargeSpotSize))));
        }};

        for (Index_t LightIndex : Order) {
            const Engine::FLightSceneProxy& Light{Scene.GetLights()[LightIndex]};

            if (Light.mType == Engine::ELightType::Directional && HasDirectional) {
                ++Stats.mShadowDroppedLights;

                continue;
            }

            if (mSettings.mSkipUnseenLights && !AffectsView(Light, ReceiverBounds, CasterBounds)) {
                ++Stats.mShadowSkippedLights;

                continue;
            }

            const bool Directional{Light.mType == Engine::ELightType::Directional};
            const Engine::FSceneView& View{Family.mView};
            const float ProjectionDepth{View.mProjection(2, 2)};
            const float CameraNear{-View.mProjection(3, 2) / ProjectionDepth};
            const float CameraFar{View.mOrthographic ? (1.0f - View.mProjection(3, 2)) / ProjectionDepth : ProjectionDepth > 1.0f ? -View.mProjection(3, 2) / (ProjectionDepth - 1.0f) : std::numeric_limits<float>::max()};
            const Uint32 RequestedNearCount{mSettings.mCascadeOverride != 0 ? mSettings.mCascadeOverride : Light.mCascadeCount};
            const float NearShadowEnd{std::min(CameraFar, Light.mShadowDistance.GetBase())};
            constexpr float MinimumCascadeSpan{(0.01_m).GetBase()};
            const Uint32 NearCount{Directional && Light.mShadowDistance > 0_m && NearShadowEnd > CameraNear + MinimumCascadeSpan ? std::min(10u, RequestedNearCount) : 0u};
            const float FarShadowStart{NearCount > 0 ? NearShadowEnd : std::max(CameraNear, NearShadowEnd)};
            const float FarShadowEnd{std::min(CameraFar, Light.mFarShadowDistance.GetBase())};
            const Uint32 FarCount{Directional && FarShadowEnd > FarShadowStart + MinimumCascadeSpan ? std::min(4u, Light.mFarShadowCascadeCount) : 0u};
            const Uint32 Count{Directional ? NearCount + FarCount : Light.mType == Engine::ELightType::Point ? 6u : 1u};
            if (Count == 0) {
                continue;
            }
            const Uint32 Requested{RequestedTileSize(Light)};
            // 8192 블록이 하나뿐인 뷰에서 작은 타일이 16384 정사각 아틀라스를 유발하는 경우의 분리.
            // 8192 요청이 여럿이면 기존 공용 할당의 해상도 우선순위 유지.
            const bool LargeSpot{Light.mType == Engine::ELightType::Spot && Requested == LargeSpotSize && LightIndex == Order.front() &&
                (Order.size() == 1 || RequestedTileSize(Scene.GetLights()[Order[1]]) != LargeSpotSize)};
            Uint32 Size{Requested};
            Core::TArray<Renderer::FShadowAtlasBlock> Blocks{};
            const Renderer::FShadowAtlasAllocator Saved{mAllocator};

            while (Size >= 64) {
                mAllocator = Saved;

                Blocks.clear();

                for (Index_t Face{}; Face < Count; ++Face) {
                    const auto Block{LargeSpot ? Renderer::FShadowAtlasBlock{0, 0, Size} : mAllocator.Allocate(Size)};

                    if (!Block.has_value()) {
                        break;
                    }

                    Blocks.push_back(*Block);
                }

                if (Blocks.size() == Count) {
                    break;
                }

                Size /= 2;
            }

            if (Blocks.size() != Count) {
                mAllocator = Saved;
                ++Stats.mShadowDroppedLights;

                continue;
            }

            Stats.mShadowReducedLights += Size < Requested;
            HasDirectional = HasDirectional || Light.mType == Engine::ELightType::Directional;
            mUsesLargeSpot |= LargeSpot;
            mLightRanges[LightIndex] = {static_cast<Uint32>(mMaps.size()) + 1, Count};

            if (Directional) {
                mDirectionalShadowStart = mLightRanges[LightIndex][0] - 1;
                mDirectionalShadowCount = Count;
                mDirectionalShadowDirection = Light.mDirection;
            }

            const float ShadowEnd{FarCount > 0 ? FarShadowEnd : NearShadowEnd};
            const bool AutomaticBias{!Directional && Light.mShadowBiasMode == Engine::EShadowBiasMode::Auto};
            const Engine::EShadowBiasPreset BiasPreset{ValidBiasPreset(Light.mShadowBiasPreset)};
            const Engine::EShadowBiasPreset SlopeBiasPreset{ValidBiasPreset(Light.mShadowSlopeBiasPreset)};
            const Index_t FirstMap{mMaps.size()};

            for (Index_t Face{}; Face < Count; ++Face) {
                const Renderer::FShadowAtlasBlock& Block{Blocks[Face]};
                const Uint32 Resolution{Block.mSize - Guard * 2};
                Renderer::FGpuShadow Map{};
                if (!LargeSpot) {
                    RequiredExtent = std::max(RequiredExtent, std::max(Block.mX, Block.mY) + Block.mSize);
                }
                Map.mLargeSpot = LargeSpot ? 1u : 0u;
                Map.mSharpen = Light.mShadowSharpen;

                FTileDepth Tile{Block, BiasPreset, SlopeBiasPreset};

                if (Directional) {
                    const bool FarCascade{Face >= NearCount};
                    const Uint32 SplitIndex{FarCascade ? static_cast<Uint32>(Face) - NearCount : static_cast<Uint32>(Face)};
                    const Uint32 SplitCount{FarCascade ? FarCount : NearCount};
                    const float Start{FarCascade ? FarShadowStart : CameraNear};
                    const float End{FarCascade ? FarShadowEnd : NearShadowEnd};
                    const float SplitNear{GetCascadeSplit(Start, End, Light.mCascadeDistributionExponent, SplitIndex, SplitCount)};
                    const float SplitFar{GetCascadeSplit(Start, End, Light.mCascadeDistributionExponent, SplitIndex + 1, SplitCount)};
                    const float Transition{(SplitFar - SplitNear) * Light.mCascadeTransitionFraction};
                    const bool Last{Face + 1 == Count};
                    const float ProjectionFar{Last ? SplitFar : std::min(ShadowEnd, SplitFar + Transition)};
                    const float FadeStart{ShadowEnd - std::abs(ShadowEnd) * Light.mShadowDistanceFadeoutFraction};

                    Tile.mBiasPreset = Engine::EShadowBiasPreset::Level0;
                    Tile.mSlopeBiasPreset = Engine::EShadowBiasPreset::Level0;
                    SetupDirectionalCascade(View, Light, mSettings, SplitNear, std::max(SplitNear + MinimumCascadeSpan, ProjectionFar), Resolution, FarCascade, Map, Tile.mDirectionalCull.emplace(), Tile.mDepthConstants);
                    Map.mCascade = {SplitNear, ProjectionFar, SplitFar, FadeStart};
                } else {
                    const Core::TStaticArray<FVector, 6> Directions{{{1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -1.0f}}};
                    const FVector Direction{Light.mType == Engine::ELightType::Point ? Directions[Face] : Light.mDirection};
                    const Core::FLength NearPlane{std::min(0.05_m, Light.mAttenuationRadius * 0.01f)};
                    const Core::FAngle FieldOfView{Light.mType == Engine::ELightType::Point ? 90_deg : std::clamp(Light.mOuterConeAngle * 2.0f, 1_deg, 179_deg)};

                    Map.mViewProjection = FMatrix::LookTo(Light.mPosition, Direction, LightUp(Direction)) * FMatrix::Perspective(FieldOfView, 1.0f, NearPlane, Light.mAttenuationRadius);
                    Map.mSoftness = {Light.mShadowSourceRadius.GetBase(), 0.5f / Core::Math::Tan(FieldOfView * 0.5f), NearPlane.GetBase(), Light.mAttenuationRadius.GetBase()};
                }

                mMaps.push_back(Map);
                mTileDepths.push_back(std::move(Tile));
                mTiles.push_back({Light.mId, {}, Face, Resolution});

                Stats.mShadowAllocatedBytes += static_cast<std::size_t>(Block.mSize) * Block.mSize * 4;
            }

            if (AutomaticBias) {
                for (Index_t Index{FirstMap}; Index < mMaps.size(); ++Index) {
                    const Renderer::FGpuShadow& Map{mMaps[Index]};
                    FTileDepth& Tile{mTileDepths[Index]};
                    Tile.mBiasPreset = SelectDepthBiasPreset(Map, mTiles[Index].mResolution);
                    Tile.mSlopeBiasPreset = SelectSlopeBiasPreset(Map, mSettings);
                }
            }
        }

        // 일반 타일이 있는 뷰에서만 아틀라스를 확보하며, 기존 타일 캐시를 위해 할당 크기는 유지.
        const Uint32 AtlasSize{RequiredExtent != 0 ? std::max(std::bit_ceil(RequiredExtent), mAtlas != nullptr ? mAtlas->GetSizeX() : 0u) : 0u};
        const bool CombinedPreview{mUsesLargeSpot && AtlasSize != 0};
        for (Index_t Index{}; Index < mTiles.size(); ++Index) {
            const auto& Block{mTileDepths[Index].mBlock};
            auto& Tile{mTiles[Index]};
            auto& Map{mMaps[Index]};
            const bool LargeSpot{Map.mLargeSpot != 0};
            const float Texel{1.0f / static_cast<float>(LargeSpot ? LargeSpotSize : AtlasSize)};
            Map.mInverseAtlasSize = Texel;
            Map.mAtlasRectangle = {(Block.mX + Guard) * Texel, (Block.mY + Guard) * Texel, Tile.mResolution * Texel, Tile.mResolution * Texel};
            // 미리보기만 좌우에 합성. 실제 깊이 샘플링은 각 원본 텍스처의 좌표 유지.
            const float PreviewTexel{CombinedPreview ? Texel * 0.5f : Texel};
            const float PreviewOffset{CombinedPreview && !LargeSpot ? 0.5f : 0.0f};
            Tile.mRectangle = {PreviewOffset + Block.mX * PreviewTexel, Block.mY * PreviewTexel, Block.mSize * PreviewTexel, Block.mSize * PreviewTexel};
        }
        Stats.mShadowMaps = static_cast<Uint32>(mMaps.size());
        return AtlasSize;
    }

    /**
     * @brief 구성한 그림자 맵의 샘플링 정보를 GPU 구조화 버퍼에 업로드합니다.
     */
    bool Renderer::FShadowResources::Upload(ID3D11Device* Device, ID3D11DeviceContext* Context) {
        Core::FString Error{};

        // 그림자 맵이 없어도 셰이더가 읽을 뷰가 있어야 하므로 최소 한 칸을 확보합니다.
        if (!mShadowBuffer.Reserve(Device, std::max<Uint64>(mMaps.size(), 1), Error)) {
            return false;
        }

        return mMaps.empty() || mShadowBuffer.Upload(Context, mMaps, Error);
    }

    /**
     * @brief 현재 뷰에 필요한 광원별 그림자 타일과 행렬을 구성하고 샘플링 정보를 업로드합니다.
     */
    bool Renderer::FShadowResources::Prepare(ID3D11Device* Device, ID3D11DeviceContext* Context, const Renderer::FScene& Scene, const Engine::FSceneViewFamily& Family, const RenderCore::FShadowSettings& Settings, RenderCore::FRenderStats& Stats) {
        Unbind(Context);

        const bool UsedLargeSpot{mUsesLargeSpot};
        const bool UsedRegularAtlas{HasRegularAtlas()};
        mSettings = Settings;
        mEnabled = false;
        mUsesLargeSpot = false;
        mMaps.clear();
        mTileDepths.clear();
        mTiles.clear();
        mLightRanges.assign(Scene.GetLights().size(), {});

        if (mSampler == nullptr) {
            D3D11_SAMPLER_DESC Sampler{};
            Sampler.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
            Sampler.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
            Sampler.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
            Sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
            Sampler.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
            Sampler.MaxLOD = D3D11_FLOAT32_MAX;

            if (FAILED(Device->CreateSamplerState(&Sampler, mSampler.GetAddressOf()))) {
                return false;
            }
        }

        Core::FString DepthBufferError{};
        if (!mDepthBuffer.IsCreated() && !mDepthBuffer.Create(Device, DepthBufferError)) {
            return false;
        }

        Stats.mDirectionalLights = 0;
        Stats.mPointLights = 0;
        Stats.mSpotLights = 0;
        Stats.mShadowMaps = 0;
        Stats.mShadowDrawCalls = 0;
        Stats.mShadowAllocatedBytes = 0;
        Stats.mShadowDroppedLights = 0;
        Stats.mShadowReducedLights = 0;
        Stats.mShadowSkippedLights = 0;
        Stats.mShadowCachedTiles = 0;

        for (const Engine::FLightSceneProxy& Light : Scene.GetLights()) {
            if (Light.mVisible && Light.mIntensity > 0.0f) {
                Stats.mDirectionalLights += Light.mType == Engine::ELightType::Directional;
                Stats.mPointLights += Light.mType == Engine::ELightType::Point;
                Stats.mSpotLights += Light.mType == Engine::ELightType::Spot;
            }
        }

        const bool SupportsShadows{Family.mViewMode == Engine::EViewMode::Lit_Lambert || Family.mViewMode == Engine::EViewMode::Lit_Phong};

        const Uint32 AtlasSize{SupportsShadows && Family.mShowFlags.mShadows && Family.mShowFlags.mPrimitives ? Build(Scene, Family, Stats) : 0u};
        if (!mMaps.empty() && (!CreateResources(Device, AtlasSize) || !Upload(Device, Context))) {
            mMaps.clear();
            mTileDepths.clear();
            mTiles.clear();
            mLightRanges.assign(Scene.GetLights().size(), {});
            mUsesLargeSpot = false;

            return false;
        }

        Stats.mShadowAtlasBytes = (mAtlas != nullptr ? mAtlas->GetResourceBytes() : 0u) +
            (mLargeSpotDepth != nullptr ? mLargeSpotDepth->GetResourceBytes() : 0u) +
            (mPreview != nullptr ? mPreview->GetResourceBytes() : 0u);
        // 타일이 모두 캐시 적중이어도 현재 뷰나 표시 배치가 바뀌면 미리보기 합성 갱신.
        mPreviewDirty |= UsedLargeSpot != mUsesLargeSpot || UsedRegularAtlas != HasRegularAtlas() || mSceneIdentity != Scene.GetIdentity();
        mSceneIdentity = Scene.GetIdentity();

        return true;
    }

    /**
     * @brief 타일 캐시의 프레임을 진행하고 오래 쓰지 않은 항목을 제거합니다.
     */
    void Renderer::FShadowResources::BeginFrame() {
        mTileCache.BeginFrame();
    }

    const FDirectionalShadowCull* FShadowResources::GetDirectionalShadowCull(Index_t Index) const {
        const auto& Cull{mTileDepths[Index].mDirectionalCull};
        return Cull.has_value() ? &*Cull : nullptr;
    }

    void FShadowResources::BindDepth(ID3D11DeviceContext* Context, Index_t Index) const {
        mDepthBuffer.Update(Context, mTileDepths[Index].mDepthConstants);
        mDepthBuffer.Bind(Context, RenderCore::EShaderStage::Vertex, 4);
    }

    void FShadowResources::UnbindDepth(ID3D11DeviceContext* Context) const {
        mDepthBuffer.Unbind(Context, RenderCore::EShaderStage::Vertex, 4);
    }

    Uint32 FShadowResources::GetDirectionalShadowStart() const {
        return mEnabled ? mDirectionalShadowStart : 0;
    }

    Uint32 FShadowResources::GetDirectionalShadowCount() const {
        return mEnabled ? mDirectionalShadowCount : 0;
    }

    const FVector& FShadowResources::GetDirectionalShadowDirection() const {
        return mDirectionalShadowDirection;
    }

    /**
     * @brief 그림자 맵 하나의 깊이 내용을 결정하는 현재 입력 스탬프를 만듭니다.
     */
    Renderer::FShadowTileStamp Renderer::FShadowResources::MakeTileStamp(const FScene& Scene, Index_t Index, Uint64 DepthShaderRevision, Core::FRevision LandscapeLodRevision) const {
        const FTileDepth& Tile{mTileDepths[Index]};

        // 캐스터가 진입한 프레임에는 즉시 깊이 패스로 복귀. 아무것도 그릴 수 없는 캐스케이드의 깊이는 카메라·바이어스·LOD와 무관하게 1.
        if (mSettings.mCacheWholeSceneShadows && Tile.mDirectionalCull.has_value() &&
            std::none_of(Scene.GetPrimitives().begin(), Scene.GetPrimitives().end(), [&Tile](const FScenePrimitive& Primitive) {
                return Primitive.mShadowDepthRevision.IsValid() && Tile.mDirectionalCull->Intersects(Primitive.mProxy->mBounds, Primitive.mProxy->mCastFarShadow);
            })) {
            Renderer::FShadowTileStamp ClearDepth{Tile.mBlock};
            ClearDepth.mEmptyDirectional = true;
            return ClearDepth;
        }

        Renderer::FShadowTileStamp Stamp{Tile.mBlock, mMaps[Index].mViewProjection, {}, DepthShaderRevision, Tile.mBiasPreset, Tile.mSlopeBiasPreset, LandscapeLodRevision};
        Stamp.mLargeSpot = mMaps[Index].mLargeSpot != 0;
        // 부분적으로 채워진 방향광 캐스케이드는 매 프레임 렌더링. 지역광 캐시만 개별 캐스터 변경 번호 수집
        if (mSettings.mCacheWholeSceneShadows && !Tile.mDirectionalCull.has_value()) {
            Stamp.mMaterialRevision = Scene.GetShadowCasterRevisions(Stamp.mViewProjection, Stamp.mCasterRevisions);
        }
        return Stamp;
    }

    /**
     * @brief 아틀라스 타일이 이미 같은 입력으로 그려져 있는지 검사합니다.
     */
    bool Renderer::FShadowResources::IsTileCurrent(Index_t Index, const Renderer::FShadowTileStamp& Stamp) {
        return mSettings.mCacheWholeSceneShadows && (Stamp.mEmptyDirectional || !mTileDepths[Index].mDirectionalCull.has_value()) && mTileCache.Find(MakeTileKey(Index), Stamp) != nullptr;
    }

    /**
     * @brief 타일을 다시 그리는 데 성공했음을 기록하고, 같은 아틀라스 영역을 덮어쓰인 다른 항목을 무효화합니다.
     */
    void Renderer::FShadowResources::CommitTile(Index_t Index, const Renderer::FShadowTileStamp& Stamp) {
        mTileCache.InvalidateIf([&Stamp](const Renderer::FShadowTileKey&, const Renderer::FShadowTileStamp& Cached) {
            return Cached.mLargeSpot == Stamp.mLargeSpot && Cached.mBlock.Overlaps(Stamp.mBlock);
        });
        if (mSettings.mCacheWholeSceneShadows && (Stamp.mEmptyDirectional || !mTileDepths[Index].mDirectionalCull.has_value())) {
            mTileCache.Commit(MakeTileKey(Index), Stamp, {});
        }

        mPreviewDirty = true;
    }

    /**
     * @brief 그림자 맵 하나의 타일을 지울 아틀라스 영역을 반환합니다.
     */
    Renderer::FPassTarget Renderer::FShadowResources::GetClearTarget(Index_t Index) const {
        const Renderer::FShadowAtlasBlock& Block{mTileDepths[Index].mBlock};
        Renderer::FPassTarget Target{};
        if (mMaps[Index].mLargeSpot != 0) {
            // 이 깊이 뷰에는 스폿 한 면만 존재. 사각 영역 드로 대신 하드웨어 전체 초기화 사용.
            Target.mDepth = mLargeSpotDepth->GetDepthStencilView();
            return Target;
        }
        Target.mDepth = mAtlas->GetDepthStencilView();
        Target.mViewport = {static_cast<float>(Block.mX), static_cast<float>(Block.mY), static_cast<float>(Block.mSize), static_cast<float>(Block.mSize), 0.0f, 1.0f};
        Target.mScissor = D3D11_RECT{static_cast<LONG>(Block.mX), static_cast<LONG>(Block.mY), static_cast<LONG>(Block.mX + Block.mSize), static_cast<LONG>(Block.mY + Block.mSize)};

        return Target;
    }

    /**
     * @brief 그림자 맵 하나를 타일 캐시에서 구분하는 키를 만듭니다.
     */
    Renderer::FShadowTileKey Renderer::FShadowResources::MakeTileKey(Index_t Index) const {
        return {mSceneIdentity, mTiles[Index].mLightId, mTiles[Index].mFace};
    }

    /**
     * @brief 깊이 패스가 끝난 아틀라스로 장면 패스의 그림자 샘플링을 활성화합니다.
     */
    void Renderer::FShadowResources::Finish(ID3D11DeviceContext* Context, const Engine::FSceneViewFamily& Family) {
        if (mMaps.empty()) {
            return;
        }

        Context->OMSetRenderTargets(0, nullptr, nullptr);

        const Core::TStaticArray<FVector4, 3> ViewData{{{Family.mView.mLocation, 0.0f}, {Family.mView.mForward, 0.0f}, {static_cast<float>(mSettings.mFilter), static_cast<float>(mSettings.mPCFSize / 2), mSettings.mPCSSMaxFilterTexels, 0.0f}}};

        mViewBuffer.Update(Context, ViewData);
        mEnabled = true;
    }

    /**
     * @brief Prepare가 구성한 그림자 맵 목록을 반환합니다.
     */
    std::span<const Renderer::FGpuShadow> Renderer::FShadowResources::GetMaps() const {
        return mMaps;
    }

    /**
     * @brief 그림자 맵 하나의 깊이를 기록할 아틀라스 타일 타깃을 반환합니다.
     */
    Renderer::FPassTarget Renderer::FShadowResources::GetTarget(Index_t Index) const {
        const auto& Block{mTileDepths[Index].mBlock};
        const float Resolution{static_cast<float>(mTiles[Index].mResolution)};
        Renderer::FPassTarget Target{};
        Target.mDepth = (mMaps[Index].mLargeSpot != 0 ? mLargeSpotDepth : mAtlas)->GetDepthStencilView();
        Target.mViewport = {static_cast<float>(Block.mX + Guard), static_cast<float>(Block.mY + Guard), Resolution, Resolution, 0.0f, 1.0f};
        Target.mScissor = D3D11_RECT{static_cast<LONG>(Target.mViewport.TopLeftX), static_cast<LONG>(Target.mViewport.TopLeftY), static_cast<LONG>(Target.mViewport.TopLeftX + Target.mViewport.Width), static_cast<LONG>(Target.mViewport.TopLeftY + Target.mViewport.Height)};

        return Target;
    }

    /**
     * @brief 깊이 아틀라스를 색상 미리보기 텍스처로 변환합니다.
     */
    void Renderer::FShadowResources::RenderPreview(ID3D11DeviceContext* Context) {
        ID3D11RenderTargetView* Target{mPreview->GetRenderTargetView()};
        const bool Combined{mUsesLargeSpot && HasRegularAtlas()};
        if (Combined) {
            constexpr float Background[4]{0.0f, 0.0f, 0.0f, 1.0f};
            Context->ClearRenderTargetView(Target, Background);
        }

        Context->OMSetRenderTargets(1, &Target, nullptr);
        Context->OMSetDepthStencilState(mPreviewDepthState.Get(), 0);

        Context->RSSetState(nullptr);
        Context->IASetInputLayout(nullptr);
        Context->VSSetShader(mPreviewVertexShader.Get(), nullptr, 0);
        Context->PSSetShader(mPreviewPixelShader.Get(), nullptr, 0);

        const float Size{Combined ? 1024.0f : 2048.0f};
        const auto DrawDepth{[Context, Size](const Asset::UTexture2D& Depth, float X) {
            const D3D11_VIEWPORT Viewport{X, 0.0f, Size, Size, 0.0f, 1.0f};
            Context->RSSetViewports(1, &Viewport);
            ID3D11ShaderResourceView* Resource{Depth.GetShaderResourceView()};
            Context->PSSetShaderResources(5, 1, &Resource);
            Context->Draw(3, 0);
        }};
        if (mUsesLargeSpot) {
            DrawDepth(*mLargeSpotDepth, 0.0f);
        }
        if (HasRegularAtlas()) {
            DrawDepth(*mAtlas, Combined ? Size : 0.0f);
        }

        ID3D11ShaderResourceView* Empty{};

        Context->PSSetShaderResources(5, 1, &Empty);
        Context->OMSetRenderTargets(0, nullptr, nullptr);
    }

    /**
     * @brief 그림자 아틀라스와 샘플링 정보의 셰이더 바인딩을 설정합니다.
     */
    void Renderer::FShadowResources::Bind(ID3D11DeviceContext* Context) const {
        ID3D11ShaderResourceView* Atlas{mEnabled && HasRegularAtlas() ? mAtlas->GetShaderResourceView() : nullptr};
        ID3D11ShaderResourceView* LargeSpot{mEnabled && mUsesLargeSpot ? mLargeSpotDepth->GetShaderResourceView() : nullptr};

        Context->PSSetShaderResources(5, 1, &Atlas);
        Context->PSSetShaderResources(LargeSpotTextureSlot, 1, &LargeSpot);

        if (mEnabled) {
            mShadowBuffer.Bind(Context, RenderCore::EShaderStage::Pixel, 6);
        } else {
            mShadowBuffer.Unbind(Context, RenderCore::EShaderStage::Pixel, 6);
        }

        ID3D11SamplerState* Sampler{mSampler.Get()};

        Context->PSSetSamplers(1, 1, &Sampler);
        mViewBuffer.Bind(Context, RenderCore::EShaderStage::Pixel, 4);
    }

    /**
     * @brief 그림자 아틀라스와 샘플링 정보의 셰이더 바인딩을 해제합니다.
     */
    void Renderer::FShadowResources::Unbind(ID3D11DeviceContext* Context) const {
        ID3D11ShaderResourceView* Empty{};

        Context->PSSetShaderResources(5, 1, &Empty);
        Context->PSSetShaderResources(LargeSpotTextureSlot, 1, &Empty);
        mShadowBuffer.Unbind(Context, RenderCore::EShaderStage::Pixel, 6);
    }

    /**
     * @brief 원본 광원별 그림자 맵 구간을 반환합니다.
     */
    const Core::TArray<Core::TStaticArray<Uint32, 2>>& Renderer::FShadowResources::GetLightRanges() const {
        return mLightRanges;
    }

    /**
     * @brief 현재 그림자 아틀라스의 미리보기와 타일 정보를 반환합니다.
     */
    RenderCore::FShadowAtlasView Renderer::FShadowResources::GetView(ID3D11Device* Device) {
        // 에디터가 아틀라스 영상을 요청한 경우에만 색상 타깃과 변환 셰이더 확보
        const bool HasPreview{mEnabled && (mPreview != nullptr || CreatePreviewResources(Device))};
        mPreviewRequested = mPreviewRequested || HasPreview;

        const bool Regular{mEnabled && HasRegularAtlas()};
        const bool LargeSpot{mEnabled && mUsesLargeSpot};
        const Uint32 Size{Regular ? mAtlas->GetSizeX() : 0u};
        // 합성 미리보기의 논리 크기이며, 두 실제 깊이 텍스처의 메모리는 렌더 통계에서 별도 집계.
        const Uint32 PreviewSize{LargeSpot ? (Regular ? std::max(Size, LargeSpotSize) * 2u : LargeSpotSize) : Size};
        ID3D11ShaderResourceView* Depth{Regular ? mAtlas->GetShaderResourceView() : LargeSpot ? mLargeSpotDepth->GetShaderResourceView() : nullptr};
        return {HasPreview ? mPreview->GetShaderResourceView() : nullptr, PreviewSize, mTiles, Depth};
    }

    /**
     * @brief 요청된 그림자 아틀라스 미리보기를 현재 깊이 자원에서 갱신합니다.
     */
    void Renderer::FShadowResources::UpdatePreview(ID3D11DeviceContext* Context) {
        if (mPreviewRequested && mPreviewDirty && mEnabled && mPreview != nullptr) {
            RenderPreview(Context);

            mPreviewDirty = false;
        }

        mPreviewRequested = false;
    }

}
