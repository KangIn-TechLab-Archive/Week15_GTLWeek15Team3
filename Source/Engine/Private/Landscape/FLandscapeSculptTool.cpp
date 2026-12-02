#include "Engine/Landscape/FLandscapeSculptTool.h"

#include "Engine/Landscape/FLandscapeBrush.h"
#include "Engine/Landscape/FLandscapeHeightEdit.h"

#include <cmath>

namespace Engine {
    namespace {
        float GetBlendAmount(float Strength, float Seconds, Index_t DabCount) {
            const float StrengthPerDab{Strength * Seconds / static_cast<float>(DabCount)};
            constexpr float BlendRate{12.0f};

            return -std::expm1(-BlendRate * StrengthPerDab);
        }
    }

    FLandscapeSculptTool::FLandscapeSculptTool(float Strength)
        : mStrength{Strength} {
    }

    float FLandscapeSculptTool::GetStrength() const {
        return mStrength;
    }

    void FLandscapeSculptTool::SetStrength(float Strength) {
        if (std::isfinite(Strength) && Strength >= 0.0f) {
            mStrength = Strength;
        }
    }

    void FLandscapeSculptTool::BeginStroke(float) {
    }

    void FLandscapeSculptTool::EndStroke() {
    }

    bool FLandscapeSculptTool::SupportsInversion() const {
        return false;
    }

    FLandscapeRaiseLowerTool::FLandscapeRaiseLowerTool()
        : Engine::FLandscapeSculptTool{8.0f} {
    }

    bool FLandscapeRaiseLowerTool::SupportsInversion() const {
        return true;
    }

    void FLandscapeRaiseLowerTool::Apply(Engine::FLandscapeHeightEdit& Edit, const Engine::FLandscapeBrush& Brush, std::span<const FVector2> Centers, float Seconds, bool Lower) const {
        const float StrengthPerDab{GetStrength() * Seconds / static_cast<float>(Centers.size())};
        const double Amount{Lower ? -StrengthPerDab : StrengthPerDab};
        if (Amount == 0.0) {
            return;
        }

        for (const FVector2& Center : Centers) {
            Brush.VisitSamples(Center, Edit.GetSizeX(), Edit.GetSizeY(), [&](Int32 X, Int32 Y, float Weight) {
                Edit.AddHeight(X, Y, Amount * Weight);
            });
        }
    }

    FLandscapeSmoothTool::FLandscapeSmoothTool()
        : Engine::FLandscapeSculptTool{0.35f} {
    }

    void FLandscapeSmoothTool::Apply(Engine::FLandscapeHeightEdit& Edit, const Engine::FLandscapeBrush& Brush, std::span<const FVector2> Centers, float Seconds, bool) const {
        const double Amount{GetBlendAmount(GetStrength(), Seconds, Centers.size())};
        if (Amount == 0.0) {
            return;
        }

        Core::TArray<float> Heights{};
        for (const FVector2& Center : Centers) {
            const auto Bounds{Brush.GetSampleBounds(Center, Edit.GetSizeX(), Edit.GetSizeY())};
            if (Bounds.mMinX > Bounds.mMaxX || Bounds.mMinY > Bounds.mMaxY) {
                continue;
            }

            const Index_t Width{static_cast<Index_t>(Bounds.mMaxX - Bounds.mMinX) + 3};
            const Index_t Height{static_cast<Index_t>(Bounds.mMaxY - Bounds.mMinY) + 3};
            Heights.resize(Width * Height);
            for (Index_t Y{}; Y < Height; ++Y) {
                for (Index_t X{}; X < Width; ++X) {
                    Heights[Y * Width + X] = Edit.ReadHeight(Bounds.mMinX - 1 + static_cast<std::int64_t>(X), Bounds.mMinY - 1 + static_cast<std::int64_t>(Y));
                }
            }

            Brush.VisitSamples(Center, Edit.GetSizeX(), Edit.GetSizeY(), [&](Int32 X, Int32 Y, float Weight) {
                const Index_t Corner{static_cast<Index_t>(Y - Bounds.mMinY) * Width + static_cast<Index_t>(X - Bounds.mMinX)};
                double Sum{};
                for (Index_t Row{}; Row < 3; ++Row) {
                    const float* Samples{Heights.data() + Corner + Row * Width};
                    Sum += static_cast<double>(Samples[0]) + Samples[1] + Samples[2];
                }

                Edit.BlendHeight(X, Y, Sum / 9.0, Amount * Weight);
            });
        }
    }

    FLandscapeFlattenTool::FLandscapeFlattenTool()
        : Engine::FLandscapeSculptTool{0.5f} {
    }

    void FLandscapeFlattenTool::BeginStroke(float Height) {
        mTargetHeight = std::isfinite(Height) ? std::optional<float>{Height} : std::nullopt;
    }

    void FLandscapeFlattenTool::EndStroke() {
        mTargetHeight.reset();
    }

    void FLandscapeFlattenTool::Apply(Engine::FLandscapeHeightEdit& Edit, const Engine::FLandscapeBrush& Brush, std::span<const FVector2> Centers, float Seconds, bool) const {
        const double Amount{GetBlendAmount(GetStrength(), Seconds, Centers.size())};
        if (!mTargetHeight || Amount == 0.0) {
            return;
        }

        for (const FVector2& Center : Centers) {
            Brush.VisitSamples(Center, Edit.GetSizeX(), Edit.GetSizeY(), [&](Int32 X, Int32 Y, float Weight) {
                Edit.BlendHeight(X, Y, *mTargetHeight, Amount * Weight);
            });
        }
    }
}
