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

        // 그림자에 영향을 주는 내부 LOD와 네 에지 LOD를 함께 비교합니다.
        Core::TMap<Core::FGuid, FLandscapeTileLod, Core::FGuidHash> mPreviousCasterLods{};
        Core::FRevision mShadowRevision{};
    };

}
