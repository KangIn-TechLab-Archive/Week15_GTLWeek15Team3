#pragma once

#include "Core/Math/FVector2.h"
#include "Core/Types.h"

#include <cmath>

namespace Engine {
    class FLandscapeBrush {
    private:
        struct FSampleBounds {
            Int32 mMinX{};
            Int32 mMinY{};
            Int32 mMaxX{-1};
            Int32 mMaxY{-1};
        };

    public:
        FLandscapeBrush() = default;

    public:
        float GetRadiusInMeters() const;
        float GetRadiusInQuads() const;
        float GetInnerRadiusInQuads() const;
        void SetRadiusInMeters(float Radius);

        float GetFalloff() const;
        void SetFalloff(float Falloff);

        template <typename FVisitor>
        void VisitSamples(const FVector2& Center, Int32 SizeX, Int32 SizeY, FVisitor&& Visitor) const;

    private:
        FSampleBounds GetSampleBounds(const FVector2& Center, Int32 SizeX, Int32 SizeY) const;

    private:
        float mRadiusInMeters{12.0f};
        float mFalloff{0.6f};
    };

    template <typename FVisitor>
    void FLandscapeBrush::VisitSamples(const FVector2& Center, Int32 SizeX, Int32 SizeY, FVisitor&& Visitor) const {
        const FSampleBounds Bounds{GetSampleBounds(Center, SizeX, SizeY)};
        const float Radius{GetRadiusInQuads()};
        const float InnerRadius{GetInnerRadiusInQuads()};

        for (Int32 Y{Bounds.mMinY}; Y <= Bounds.mMaxY; ++Y) {
            for (Int32 X{Bounds.mMinX}; X <= Bounds.mMaxX; ++X) {
                const float Distance{std::hypot(static_cast<float>(X) - Center.x, static_cast<float>(Y) - Center.y)};
                if (Distance >= Radius) {
                    continue;
                }

                const float Alpha{Distance <= InnerRadius ? 1.0f : (Radius - Distance) / (Radius - InnerRadius)};
                const float Weight{Alpha * Alpha * (3.0f - 2.0f * Alpha)};
                Visitor(X, Y, Weight);
            }
        }
    }
}
