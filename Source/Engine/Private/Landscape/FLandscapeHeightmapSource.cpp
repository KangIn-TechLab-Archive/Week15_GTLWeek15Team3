#include "FLandscapeHeightmapSource.h"

#include "Asset/FAssetManager.h"
#include "Asset/UTexture2D.h"
#include "Core/FilePath.h"

#include <DirectXPackedVector.h>
#include <DirectXTex.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace Engine {

    /** @brief 원본 높이맵이 지원하는 텍스처 포맷과 샘플 디코딩 함수입니다. */
    namespace {

        /**
         * @brief 지원하는 비압축 픽셀 형식의 크기를 조회합니다.
         * @param[in] Format 입력 텍스처 형식입니다.
         * @return 픽셀당 바이트 수입니다. 지원하지 않는 형식이면 0입니다.
         */
        Index_t GetHeightmapPixelSize(Asset::ETextureFormat Format) {
            switch (Format) {
            case Asset::ETextureFormat::RGBA8:
            case Asset::ETextureFormat::BGRA8:
            case Asset::ETextureFormat::R32Float:
                return 4;
            case Asset::ETextureFormat::RGBA16Float:
                return 8;
            case Asset::ETextureFormat::RGBA32Float:
                return 16;
            default:
                return 0;
            }
        }

        /**
         * @brief 8비트 레드 채널을 0~100 높이로 매핑하거나 부동소수점 레드 채널을 그대로 읽습니다.
         * @param[in] Pixel 입력 텍셀의 첫 바이트입니다.
         * @param[in] Format 지원하는 비압축 텍스처 형식입니다.
         * @return 픽셀에 대응하는 높이입니다.
         */
        float DecodeHeightmapSample(const Uint8* Pixel, Asset::ETextureFormat Format) {
            constexpr float ByteToHeight{100.0f / 255.0f};
            switch (Format) {
            case Asset::ETextureFormat::RGBA8:
                return Pixel[0] * ByteToHeight;
            case Asset::ETextureFormat::BGRA8:
                return Pixel[2] * ByteToHeight;
            case Asset::ETextureFormat::RGBA16Float: {
                DirectX::PackedVector::HALF Red{};
                std::memcpy(&Red, Pixel, sizeof(Red));

                return DirectX::PackedVector::XMConvertHalfToFloat(Red);
            }
            default: {
                float Red{};
                std::memcpy(&Red, Pixel, sizeof(Red));

                return Red;
            }
            }
        }

    }

    std::shared_ptr<Engine::FLandscapeHeightmapSource> FLandscapeHeightmapSource::Load(Asset::FAssetManager& Assets, const Core::FString& Path, Core::FString& Error) {
        const auto* Texture{Assets.LoadTexture(Core::FilePath::FromUtf8(Path), Error)};
        if (Texture == nullptr) {
            if (Error.empty()) {
                Error = "Texture could not be loaded.";
            }

            return {};
        }

        const Uint32 Width{Texture->GetSizeX()};
        const Uint32 Height{Texture->GetSizeY()};
        Asset::ETextureFormat Format{Texture->GetFormat()};
        const Uint8* Pixels{Texture->GetPixels().data()};
        Index_t PixelSize{GetHeightmapPixelSize(Format)};
        Index_t RowPitch{Width * PixelSize};
        DirectX::ScratchImage Decompressed{};

        if (Format == Asset::ETextureFormat::BC7) {
            const auto& DDS{Texture->GetDDSData()};
            DirectX::ScratchImage Compressed{};
            const HRESULT Result{DirectX::LoadFromDDSMemory(DDS.data(), DDS.size(), DirectX::DDS_FLAGS_NONE, nullptr, Compressed)};
            const auto* BaseImage{SUCCEEDED(Result) && Compressed.OverrideFormat(DXGI_FORMAT_BC7_UNORM) ? Compressed.GetImage(0, 0, 0) : nullptr};
            if (BaseImage == nullptr || FAILED(DirectX::Decompress(*BaseImage, DXGI_FORMAT_R8G8B8A8_UNORM, Decompressed))) {
                Error = "Compressed texture pixels could not be decoded.";

                return {};
            }

            const auto& Image{*Decompressed.GetImage(0, 0, 0)};
            Pixels = Image.pixels;
            Format = Asset::ETextureFormat::RGBA8;
            PixelSize = GetHeightmapPixelSize(Format);
            RowPitch = Image.rowPitch;
        } else if (PixelSize == 0 || Texture->GetPixels().size() < RowPitch * Height) {
            Error = "Texture does not contain supported color or floating-point pixels.";

            return {};
        }

        if (Width == 0 || Height == 0) {
            Error = "Texture has no height samples.";

            return {};
        }

        auto Source{std::make_shared<Engine::FLandscapeHeightmapSource>()};
        Source->mWidth = Width;
        Source->mHeight = Height;
        Source->mSamples.resize(static_cast<Index_t>(Width) * Height);
        float Minimum{std::numeric_limits<float>::max()};
        float Maximum{std::numeric_limits<float>::lowest()};

        for (Uint32 Y{}; Y < Height; ++Y) {
            const Uint8* Row{Pixels + Y * RowPitch};
            for (Uint32 X{}; X < Width; ++X) {
                const float Sample{DecodeHeightmapSample(Row + X * PixelSize, Format)};
                if (!std::isfinite(Sample)) {
                    Error = "Texture contains a non-finite height sample.";

                    return {};
                }

                Source->mSamples[static_cast<Index_t>(Y) * Width + X] = Sample;
                Minimum = std::min(Minimum, Sample);
                Maximum = std::max(Maximum, Sample);
            }
        }

        Source->mHeightEncoding = {Minimum, Maximum};

        return Source;
    }

    float FLandscapeHeightmapSource::Sample(std::int64_t X, std::int64_t Y, Uint64 QuadsX, Uint64 QuadsY) const {
        const double U{static_cast<double>(std::clamp<std::int64_t>(X, 0, static_cast<std::int64_t>(QuadsX))) * (mWidth - 1) / QuadsX};
        const double V{static_cast<double>(std::clamp<std::int64_t>(Y, 0, static_cast<std::int64_t>(QuadsY))) * (mHeight - 1) / QuadsY};
        const Index_t Left{static_cast<Index_t>(U)};
        const Index_t Top{static_cast<Index_t>(V)};
        const Index_t Right{std::min<Index_t>(Left + 1, mWidth - 1)};
        const Index_t Bottom{std::min<Index_t>(Top + 1, mHeight - 1)};
        const float AlphaX{static_cast<float>(U - Left)};
        const float AlphaY{static_cast<float>(V - Top)};
        const float Upper{std::lerp(mSamples[Top * mWidth + Left], mSamples[Top * mWidth + Right], AlphaX)};
        const float Lower{std::lerp(mSamples[Bottom * mWidth + Left], mSamples[Bottom * mWidth + Right], AlphaX)};

        return std::lerp(Upper, Lower, AlphaY);
    }

    const Engine::FLandscapeHeightEncoding& FLandscapeHeightmapSource::GetHeightEncoding() const {
        return mHeightEncoding;
    }

}
