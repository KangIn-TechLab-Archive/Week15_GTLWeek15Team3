#include "Asset/Animation/UBlendSpace2D.h"

#include "Asset/Animation/UAnimSequence.h"

#include <limits>

namespace Asset {

    void UBlendSpace2D::GetSamplesToBlend(const FVector& Input, Core::TArray<Asset::FBlendSampleWeight>& OutWeights) const {
        OutWeights.clear();
        const FVector Point = ClampInput(Input);
        const Core::TArray<Asset::FBlendSample>& Samples = GetSamples();
        float LowerX = -std::numeric_limits<float>::infinity();
        float UpperX = std::numeric_limits<float>::infinity();

        const auto IsUsable = [](const Asset::FBlendSample& Sample) {
            return Sample.mAnimation != nullptr && Sample.mAnimation->IsValid();
        };
        for (const Asset::FBlendSample& Sample : Samples) {
            if (!IsUsable(Sample)) {
                continue;
            }
            const float X = Sample.mSampleValue.x;
            if (X <= Point.x && X > LowerX) LowerX = X;
            if (X >= Point.x && X < UpperX) UpperX = X;
        }

        const bool HasLower = LowerX != -std::numeric_limits<float>::infinity();
        const bool HasUpper = UpperX != std::numeric_limits<float>::infinity();
        if (!HasLower && !HasUpper) {
            return;
        }

        if (!HasLower) LowerX = UpperX;
        if (!HasUpper) UpperX = LowerX;

        // Each populated X column interpolates along Y before blending between columns.
        const auto AddColumn = [&](float X, float Weight) {
            Index_t Below = InvalidIndex;
            Index_t Above = InvalidIndex;
            for (Index_t Index = 0; Index < Samples.size(); ++Index) {
                const Asset::FBlendSample& Sample = Samples[Index];
                if (Sample.mSampleValue.x != X || !IsUsable(Sample)) continue;

                const float Y = Sample.mSampleValue.y;
                if (Y <= Point.y && (Below == InvalidIndex || Y > Samples[Below].mSampleValue.y)) Below = Index;
                if (Y >= Point.y && (Above == InvalidIndex || Y < Samples[Above].mSampleValue.y)) Above = Index;
            }

            if (Below == InvalidIndex) Below = Above;
            if (Above == InvalidIndex) Above = Below;
            const float LowY = Samples[Below].mSampleValue.y;
            const float HighY = Samples[Above].mSampleValue.y;
            const float Alpha = LowY < HighY ? (Point.y - LowY) / (HighY - LowY) : 0.0f;
            if (Alpha < 1.0f) OutWeights.push_back({Below, Weight * (1.0f - Alpha)});
            if (Alpha > 0.0f) OutWeights.push_back({Above, Weight * Alpha});
        };

        const float Alpha = LowerX < UpperX ? (Point.x - LowerX) / (UpperX - LowerX) : 0.0f;
        if (Alpha < 1.0f) AddColumn(LowerX, 1.0f - Alpha);
        if (Alpha > 0.0f) AddColumn(UpperX, Alpha);
    }

}
