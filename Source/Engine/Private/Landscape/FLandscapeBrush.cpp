#include "Engine/Landscape/FLandscapeBrush.h"

#include "Engine/Landscape/ULandscapeComponent.h"

#include <algorithm>

namespace Engine {
    float FLandscapeBrush::GetRadiusInMeters() const {
        return mRadiusInMeters;
    }

    float FLandscapeBrush::GetRadiusInQuads() const {
        return mRadiusInMeters / Engine::LandscapeQuadSize.GetBase();
    }

    float FLandscapeBrush::GetInnerRadiusInQuads() const {
        return GetRadiusInQuads() * (1.0f - mFalloff);
    }

    void FLandscapeBrush::SetRadiusInMeters(float Radius) {
        if (std::isfinite(Radius) && Radius > 0.0f) {
            mRadiusInMeters = Radius;
        }
    }

    float FLandscapeBrush::GetFalloff() const {
        return mFalloff;
    }

    void FLandscapeBrush::SetFalloff(float Falloff) {
        if (std::isfinite(Falloff)) {
            mFalloff = std::clamp(Falloff, 0.0f, 1.0f);
        }
    }

    FLandscapeBrush::FSampleBounds FLandscapeBrush::GetSampleBounds(const FVector2& Center, Int32 SizeX, Int32 SizeY) const {
        if (SizeX <= 0 || SizeY <= 0 || !std::isfinite(Center.x) || !std::isfinite(Center.y)) {
            return {};
        }

        const double Radius{GetRadiusInQuads()};
        const double MinX{std::max(0.0, std::ceil(static_cast<double>(Center.x) - Radius))};
        const double MinY{std::max(0.0, std::ceil(static_cast<double>(Center.y) - Radius))};
        const double MaxX{std::min(static_cast<double>(SizeX - 1), std::floor(static_cast<double>(Center.x) + Radius))};
        const double MaxY{std::min(static_cast<double>(SizeY - 1), std::floor(static_cast<double>(Center.y) + Radius))};
        if (MinX > MaxX || MinY > MaxY) {
            return {};
        }

        return {static_cast<Int32>(MinX), static_cast<Int32>(MinY), static_cast<Int32>(MaxX), static_cast<Int32>(MaxY)};
    }
}
