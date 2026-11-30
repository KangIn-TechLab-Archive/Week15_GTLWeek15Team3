#pragma once

#include "Core/Math/FBox.h"
#include "CoreUObject/TObjectRef.h"

namespace Asset {
    class UTexture2D;
}

namespace Engine {

    inline constexpr Index_t LandscapeHeightmapBytesPerTexel{4};

    struct FLandscapeHeightEncoding {
        std::uint16_t Encode(float Height) const;
        float Decode(std::uint16_t PackedHeight) const;

        float mMinimum{};
        float mMaximum{};
    };

    struct FLandscapeHeightmapRegion {
        FBox GetBounds(const Asset::UTexture2D& Texture, const FBox& GridBounds) const;
        float ReadHeight(const Asset::UTexture2D& Texture, Uint32 X, Uint32 Y) const;

        CoreUObject::TObjectRef<Asset::UTexture2D> mTexture{};
        Uint32 mOriginX{};
        Uint32 mOriginY{};
        Uint32 mSamplesPerSide{};
        Engine::FLandscapeHeightEncoding mHeightEncoding{};
    };

}
