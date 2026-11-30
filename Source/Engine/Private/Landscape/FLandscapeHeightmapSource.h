#pragma once

#include "Engine/Landscape/FLandscapeHeightmapRegion.h"
#include <memory>

namespace Asset {
    class FAssetManager;
}

namespace Engine {
    class FLandscapeHeightmapSource {
    public:
        static std::shared_ptr<Engine::FLandscapeHeightmapSource> Load(Asset::FAssetManager& Assets, const Core::FString& Path, Core::FString& Error);

        float Sample(std::int64_t X, std::int64_t Y, Uint64 QuadsX, Uint64 QuadsY) const;
        const Engine::FLandscapeHeightEncoding& GetHeightEncoding() const;

    private:
        Uint32 mWidth{};
        Uint32 mHeight{};
        Core::TArray<float> mSamples{};
        Engine::FLandscapeHeightEncoding mHeightEncoding{};
    };
}
