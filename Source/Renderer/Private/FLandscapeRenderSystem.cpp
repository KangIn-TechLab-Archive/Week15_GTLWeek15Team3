#include "FLandscapeRenderSystem.h"

#include "Asset/UStaticMesh.h"
#include "Engine/FSceneView.h"
#include "Engine/Landscape/FLandscapeComponentSceneProxy.h"
#include "FScene.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace Renderer {

    float FLandscapeRenderSystem::ComputeLandscapeLod(const Engine::FLandscapeComponentSceneProxy& Proxy, const Engine::FSceneView& View) const {
        const auto* GridLods{Proxy.GetGridLods()};
        if (GridLods == nullptr || GridLods->size() <= 1u) {
            return 0.0f;
        }

        const float MaxLod{static_cast<float>(GridLods->size() - 1u)};
        const FBox& Bounds{Proxy.mBounds};
        const FVector Center{(Bounds.mMinimum + Bounds.mMaximum) * 0.5f};
        const float Radius{(Bounds.mMaximum - Center).Length()};
        const float ProjectionScale{std::max(View.mProjection(0, 0), View.mProjection(1, 1))};

        // 원근 뷰에서는 거리가 멀수록 작게 보입니다. 정사영 뷰는 투영 행렬로 크기를 결정합니다.
        const float Distance{View.mOrthographic ? 1.0f : std::max((Center - View.mLocation).Length(), 1.0f)};
        const float ScreenSize{std::max(Radius * ProjectionScale / Distance, 0.000001f)};

        // 화면 크기가 절반으로 줄 때마다 LOD가 한 단계 증가합니다.
        constexpr float Lod0ScreenSize{0.5f};
        const float Lod{std::log2(Lod0ScreenSize / ScreenSize)};
        return std::clamp(Lod, 0.0f, MaxLod);
    }

    FLandscapeViewLods FLandscapeRenderSystem::PrepareView(const FScene& Scene, const Engine::FSceneView& View, ID3D11Device* Device) {
        FLandscapeViewLods Result{};
        Core::TMap<Core::FGuid, Index_t, Core::FGuidHash> CasterLods{};

        // 카메라 컬링 전에 계산해 화면 밖에서 그림자를 만드는 타일도 포함합니다.
        for (const auto& Primitive : Scene.GetPrimitives()) {
            const auto& Proxy{*Primitive.mProxy};
            if (Proxy.GetVertexFactoryType() != Engine::EVertexFactoryType::Landscape) {
                continue;
            }

            const auto& Landscape{static_cast<const Engine::FLandscapeComponentSceneProxy&>(Proxy)};
            FLandscapeTileLod TileLod{ComputeLandscapeLod(Landscape, View)};

            if (const Index_t MeshLod{TileLod.GetMeshLod()}; MeshLod > 0u) {
                const auto& Mesh{(*Landscape.GetGridLods())[MeshLod].mMesh};
                if (Mesh == nullptr || (!Mesh->HasResources() && !Mesh->CreateResources(Device))) {
                    TileLod.mInteriorLod = 0.0f;
                }
            }

            Result.mByComponent.emplace(Proxy.mId, TileLod);
            if (Proxy.mCastShadow) {
                CasterLods.emplace(Proxy.mId, TileLod.GetMeshLod());
            }
        }

        // 이 단계에서 소수부는 지오메트리를 바꾸지 않으므로 정수 LOD만 비교합니다.
        if (CasterLods != mPreviousCasterLods) {
            mPreviousCasterLods = std::move(CasterLods);
            mShadowRevision = Core::FRevision::Next();
        }

        Result.mShadowRevision = mShadowRevision;
        return Result;
    }

}
