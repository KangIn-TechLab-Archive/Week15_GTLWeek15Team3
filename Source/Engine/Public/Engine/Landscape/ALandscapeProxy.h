#pragma once

#include "CoreUObject/TObjectRef.h"
#include "Engine/APartitionActor.h"
#include "Engine/Landscape/ULandscapeComponent.h"
#include "ALandscapeProxy.generated.h"

namespace Engine {

    UCLASS(Abstract)
    class ALandscapeProxy : public Engine::APartitionActor {
        GENERATED_BODY()

    private:
        struct FHeightmapTexture {
            std::shared_ptr<Asset::UTexture2D> mTexture{};
            std::int64_t mGlobalOriginX{};
            std::int64_t mGlobalOriginY{};
            Engine::FLandscapeHeightEncoding mHeightEncoding{};
        };

    public:
        bool InitializeDefaultComponents() override;

        Core::TArray<CoreUObject::TObjectRef<Engine::ULandscapeComponent>> GetLandscapeComponents() const;

    private:
        friend class ALandscapeStreamingProxy;
        friend class ULandscapeComponent;

        Engine::FLandscapeHeightmapRegion AcquireHeightmapRegion(Uint32 TileX, Uint32 TileY, Uint32 Quads);
        void ReleaseUnusedHeightmap(CoreUObject::TObjectRef<Asset::UTexture2D> Texture);
        std::shared_ptr<Asset::UTexture2D> RetainHeightmap(CoreUObject::TObjectRef<Asset::UTexture2D> Texture) const;

    private:
        Core::TArray<FHeightmapTexture> mHeightmaps{};
    };

}
