#include "Engine/Landscape/FLandscapeHeightmapRegion.h"
#include "Asset/UTexture2D.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Engine {

    namespace {

        constexpr double MaxPackedHeight{65535.0};

        float ReadHeightSample(const Core::TArray<Uint8>& Pixels, Index_t Index, const Engine::FLandscapeHeightEncoding& Encoding) {
            const auto* Sample{Pixels.data() + Index * Engine::LandscapeHeightmapBytesPerTexel};
            const auto PackedHeight{static_cast<std::uint16_t>((static_cast<Uint32>(Sample[0]) << 8) | Sample[1])};

            return Encoding.Decode(PackedHeight);
        }

    }

    std::uint16_t FLandscapeHeightEncoding::Encode(float Height) const {
        if (mMinimum == mMaximum) {
            return 0;
        }

        const double Weight{(static_cast<double>(Height) - mMinimum) / (static_cast<double>(mMaximum) - mMinimum)};

        return static_cast<std::uint16_t>(std::round(std::clamp(Weight, 0.0, 1.0) * MaxPackedHeight));
    }

    float FLandscapeHeightEncoding::Decode(std::uint16_t PackedHeight) const {
        const float Weight{static_cast<float>(PackedHeight) / static_cast<float>(MaxPackedHeight)};

        return (1.0f - Weight) * mMinimum + Weight * mMaximum;
    }

    FBox FLandscapeHeightmapRegion::GetBounds(const Asset::UTexture2D& Texture, const FBox& GridBounds) const {
        const auto& Pixels{Texture.GetPixels()};
        const Uint32 Width{Texture.GetSizeX()};
        float Minimum{std::numeric_limits<float>::max()};
        float Maximum{std::numeric_limits<float>::lowest()};

        for (Uint32 Y{}; Y < mSamplesPerSide; ++Y) {
            const Index_t Row{static_cast<Index_t>(mOriginY + Y) * Width};

            for (Uint32 X{}; X < mSamplesPerSide; ++X) {
                const float Sample{ReadHeightSample(Pixels, Row + mOriginX + X, mHeightEncoding)};
                Minimum = std::min(Minimum, Sample);
                Maximum = std::max(Maximum, Sample);
            }
        }

        FBox Bounds{GridBounds};
        Bounds.mMinimum.z = Minimum;
        Bounds.mMaximum.z = Maximum;

        return Bounds;
    }

    float FLandscapeHeightmapRegion::ReadHeight(const Asset::UTexture2D& Texture, Uint32 X, Uint32 Y) const {
        const Uint32 Width{Texture.GetSizeX()};
        const Index_t Index{static_cast<Index_t>(mOriginY + Y) * Width + mOriginX + X};

        return ReadHeightSample(Texture.GetPixels(), Index, mHeightEncoding);
    }

}
