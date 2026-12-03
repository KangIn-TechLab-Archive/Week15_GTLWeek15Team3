#include "Engine/Landscape/FLandscapeHeightEdit.h"
#include "FLandscapeHeightmapSource.h"

#include "Engine/Landscape/ALandscape.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Engine {
    FLandscapeHeightEdit::FLandscapeHeightEdit(Engine::ALandscape& Landscape, const Engine::FLandscapeHeightmapSource* Source, Int32 SizeX, Int32 SizeY, bool FlipY)
        : mLandscape{Landscape},
          mSource{Source},
          mEncoding{Landscape.GetSculptHeightEncoding(Source)},
          mSizeX{SizeX},
          mSizeY{SizeY},
          mFlipY{FlipY},
          mMinX{SizeX - 1},
          mMinY{SizeY - 1} {
    }

    Int32 FLandscapeHeightEdit::GetSizeX() const {
        return mSizeX;
    }

    Int32 FLandscapeHeightEdit::GetSizeY() const {
        return mSizeY;
    }

    float FLandscapeHeightEdit::ReadHeight(std::int64_t X, std::int64_t Y) const {
        return mLandscape.SampleHeight(mSource, X, Y, mSizeX - 1, mSizeY - 1, mFlipY);
    }

    void FLandscapeHeightEdit::AddHeight(Int32 X, Int32 Y, double Delta) {
        ModifyHeight(X, Y, Delta, nullptr);
    }

    void FLandscapeHeightEdit::BlendHeight(Int32 X, Int32 Y, double TargetHeight, double Alpha) {
        ModifyHeight(X, Y, Alpha, &TargetHeight);
    }

    void FLandscapeHeightEdit::ModifyHeight(Int32 X, Int32 Y, double Amount, const double* TargetHeight) {
        if (X < 0 || Y < 0 || X >= mSizeX || Y >= mSizeY) {
            return;
        }

        constexpr Int32 BlockSide{Engine::ALandscape::mHeightEditBlockSide};
        const Int32 BlockX{X / BlockSide};
        const Int32 BlockY{Y / BlockSide};
        const Index_t Index{static_cast<Index_t>(Y % BlockSide) * BlockSide + X % BlockSide};
        const auto* Block{mLandscape.FindHeightEditBlock(BlockX, BlockY)};
        const float Previous{Block != nullptr && Index < Block->mDeltas.size() ? Block->mDeltas[Index] : 0.0f};
        const std::int64_t SourceY{mFlipY ? mSizeY - 1 - Y : Y};
        const double Base{mSource != nullptr ? mSource->Sample(X, SourceY, mSizeX - 1, mSizeY - 1) : 0.0f};
        const double Low{std::max<double>(mEncoding.mMinimum - Base, std::numeric_limits<float>::lowest())};
        const double High{std::min<double>(mEncoding.mMaximum - Base, std::numeric_limits<float>::max())};
        const double Delta{TargetHeight != nullptr ? Amount * (*TargetHeight - (Base + Previous)) : Amount};
        if (!std::isfinite(Delta)) {
            return;
        }

        const float Next{static_cast<float>(std::clamp(Previous + Delta, Low, High))};
        if (Previous == Next) {
            return;
        }

        mLandscape.AddHeightEditBlock(BlockX, BlockY).mDeltas[Index] = Next;
        mMinX = std::min(mMinX, X);
        mMinY = std::min(mMinY, Y);
        mMaxX = std::max(mMaxX, X);
        mMaxY = std::max(mMaxY, Y);
    }

    bool FLandscapeHeightEdit::Flush() {
        if (mMaxX < mMinX) {
            return false;
        }

        mLandscape.RefreshSculptHeight(mSource, mMinX, mMinY, mMaxX, mMaxY);
        return true;
    }
}
