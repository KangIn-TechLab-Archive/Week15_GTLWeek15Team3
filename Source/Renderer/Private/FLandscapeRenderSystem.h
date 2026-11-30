#pragma once

#include "FLandscapeViewLods.h"

struct ID3D11Device;

namespace Engine {
    class FLandscapeComponentSceneProxy;
    struct FSceneView;
}

namespace Renderer {

    class FScene;

    class FLandscapeRenderSystem {
    public:
        FLandscapeViewLods PrepareView(const FScene& Scene, const Engine::FSceneView& View, ID3D11Device* Device);

    private:
        float ComputeLandscapeLod(const Engine::FLandscapeComponentSceneProxy& Proxy, const Engine::FSceneView& View) const;

        // 그림자 캐시는 실제로 그릴 정수 LOD가 달라졌을 때 갱신합니다.
        Core::TMap<Core::FGuid, Index_t, Core::FGuidHash> mPreviousCasterLods{};
        Core::FRevision mShadowRevision{};
    };

}
