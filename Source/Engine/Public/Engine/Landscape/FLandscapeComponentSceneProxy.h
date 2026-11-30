#pragma once

#include "Engine/FPrimitiveSceneProxy.h"
#include "Engine/Landscape/FLandscapeHeightmapRegion.h"

namespace Asset {
    class UTexture2D;
}

namespace Engine {
    std::shared_ptr<Asset::UStaticMesh> AcquireLandscapeGrid(Uint32 Quads);

    class FLandscapeComponentSceneProxy final : public Engine::FPrimitiveSceneProxy {
    public:
        FLandscapeComponentSceneProxy(std::shared_ptr<Asset::UStaticMesh> Grid, std::shared_ptr<Asset::UTexture2D> Heightmap, const FVector2& HeightmapOrigin, const Engine::FLandscapeHeightEncoding& HeightEncoding);

    public:
        Engine::EVertexFactoryType GetVertexFactoryType() const override;
        Asset::UTexture2D* GetHeightmap() const;
        const FVector2& GetHeightmapOrigin() const;
        const Engine::FLandscapeHeightEncoding& GetHeightEncoding() const;

    private:
        std::shared_ptr<Asset::UStaticMesh> mGrid{};
        std::shared_ptr<Asset::UTexture2D> mHeightmap{};
        FVector2 mHeightmapOrigin{};
        Engine::FLandscapeHeightEncoding mHeightEncoding{};
    };
}
