#pragma once

#include "Engine/FPrimitiveSceneProxy.h"

namespace Asset {
    class UTexture2D;
}

namespace Engine {
    class FLandscapeRenderResources {
    public:
        FLandscapeRenderResources(std::unique_ptr<Asset::UStaticMesh> Mesh, std::unique_ptr<Asset::UTexture2D> Heightmap);
        ~FLandscapeRenderResources();

    public:
        static std::shared_ptr<const Engine::FLandscapeRenderResources> Acquire(Uint32 Quads);

        Asset::UStaticMesh* GetMesh() const;
        Asset::UTexture2D* GetHeightmap() const;
        FVector2 GetHeightmapOrigin(Uint32 TileX, Uint32 TileY, Uint32 Quads) const;
        FBox GetTileBounds(const FVector2& HeightmapOrigin, Uint32 Quads) const;
        float ReadHeight(Uint32 X, Uint32 Y) const;

    private:
        FBox CalculateBounds(Uint32 OriginX, Uint32 OriginY, Uint32 SampleWidth, Uint32 SampleHeight) const;

    private:
        std::unique_ptr<Asset::UStaticMesh> mMesh{};
        std::unique_ptr<Asset::UTexture2D> mHeightmap{};
        FBox mBounds{};
    };

    class FLandscapeComponentSceneProxy final : public Engine::FPrimitiveSceneProxy {
    public:
        FLandscapeComponentSceneProxy(std::shared_ptr<const Engine::FLandscapeRenderResources> Resources, const FVector2& HeightmapOrigin);

    public:
        Engine::EVertexFactoryType GetVertexFactoryType() const override;
        Asset::UTexture2D* GetHeightmap() const;
        const FVector2& GetHeightmapOrigin() const;

    private:
        std::shared_ptr<const Engine::FLandscapeRenderResources> mResources{};
        FVector2 mHeightmapOrigin{};
    };
}
