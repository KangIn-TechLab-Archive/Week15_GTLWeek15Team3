#include "Engine/Landscape/ALandscapeProxy.h"
#include "FLandscapeHeightmapSource.h"

#include "Asset/UTexture2D.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/Component/USceneComponent.h"
#include "Engine/Landscape/ALandscape.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace Engine {

    namespace {

        struct FHeightmapAxis {
            std::int64_t mGlobalOrigin{};
            Uint32 mSize{};
        };

        FHeightmapAxis MakeHeightmapAxis(Uint32 Tile, Uint32 RegionStart, Uint32 RegionSize, Uint32 Quads) {
            constexpr Uint32 TargetTextureSize{1024};
            const Uint32 TilesPerTexture{std::max(1u, (TargetTextureSize - 1) / Quads)};
            const Uint32 PageStart{((Tile - RegionStart) / TilesPerTexture) * TilesPerTexture};
            const Uint32 TileCount{std::min(TilesPerTexture, RegionSize - PageStart)};
            const std::int64_t Origin{static_cast<std::int64_t>(RegionStart + PageStart) * Quads};

            return {Origin, TileCount * Quads + 1};
        }

        bool ContainsHeightmapSpan(std::int64_t Origin, Uint32 Size, Uint32 Quads) {
            return Origin >= 0 && Origin + Quads < Size;
        }

        Core::TArray<Uint8> BakeHeightmap(const FHeightmapAxis& X, const FHeightmapAxis& Y, const Engine::FLandscapeHeightmapSource* Source, Uint64 QuadsX, Uint64 QuadsY, const Engine::FLandscapeHeightEncoding& Encoding) {
            constexpr Uint8 FlatNormal{128};
            Core::TArray<Uint8> Pixels{};
            Pixels.resize(static_cast<Index_t>(X.mSize) * Y.mSize * Engine::LandscapeHeightmapBytesPerTexel);

            if (Source == nullptr || Encoding.mMinimum == Encoding.mMaximum) {
                for (Index_t Index{}; Index < Pixels.size(); Index += Engine::LandscapeHeightmapBytesPerTexel) {
                    Pixels[Index + 2] = FlatNormal;
                    Pixels[Index + 3] = FlatNormal;
                }

                return Pixels;
            }

            const Uint32 Stride{X.mSize + 2};
            Core::TArray<std::uint16_t> Heights{};
            Heights.resize(static_cast<Index_t>(Stride) * (Y.mSize + 2));

            for (Uint32 Row{}; Row < Y.mSize + 2; ++Row) {
                for (Uint32 Column{}; Column < Stride; ++Column) {
                    const float Height{Source->Sample(X.mGlobalOrigin + Column - 1, Y.mGlobalOrigin + Row - 1, QuadsX, QuadsY)};
                    Heights[static_cast<Index_t>(Row) * Stride + Column] = Encoding.Encode(Height);
                }
            }

            constexpr double HalfQuadsPerMeter{0.5 / Engine::LandscapeQuadSize.GetBase()};
            constexpr double NormalScale{127.0};

            for (Uint32 Row{}; Row < Y.mSize; ++Row) {
                for (Uint32 Column{}; Column < X.mSize; ++Column) {
                    const Index_t Center{static_cast<Index_t>(Row + 1) * Stride + Column + 1};
                    const std::uint16_t Height{Heights[Center]};
                    const double NormalX{(static_cast<double>(Encoding.Decode(Heights[Center - 1])) - Encoding.Decode(Heights[Center + 1])) * HalfQuadsPerMeter};
                    const double NormalY{(static_cast<double>(Encoding.Decode(Heights[Center - Stride])) - Encoding.Decode(Heights[Center + Stride])) * HalfQuadsPerMeter};
                    const double Scale{NormalScale / std::sqrt(NormalX * NormalX + NormalY * NormalY + 1.0)};
                    auto* Pixel{Pixels.data() + (static_cast<Index_t>(Row) * X.mSize + Column) * Engine::LandscapeHeightmapBytesPerTexel};

                    Pixel[0] = static_cast<Uint8>(Height >> 8);
                    Pixel[1] = static_cast<Uint8>(Height & 0xffu);
                    Pixel[2] = static_cast<Uint8>(FlatNormal + std::lround(NormalX * Scale));
                    Pixel[3] = static_cast<Uint8>(FlatNormal + std::lround(NormalY * Scale));
                }
            }

            return Pixels;
        }

    }

    bool ALandscapeProxy::InitializeDefaultComponents() {
        if (!GetComponents().empty()) {
            return false;
        }

        auto Root{ CoreUObject::NewObject<Engine::USceneComponent>() };
        Root->SetName("SceneComponent");

        return AddComponent(std::move(Root));
    }

    Core::TArray<CoreUObject::TObjectRef<Engine::ULandscapeComponent>> ALandscapeProxy::GetLandscapeComponents() const {
        Core::TArray<CoreUObject::TObjectRef<Engine::ULandscapeComponent>> LandscapeComponents{};

        for (const auto& Component : GetComponents()) {
            if (auto* LandscapeComponent{ CoreUObject::Cast<Engine::ULandscapeComponent>(Component.get()) }; LandscapeComponent != nullptr) {
                LandscapeComponents.push_back(CoreUObject::MakeObjectRef(LandscapeComponent));
            }
        }

        return LandscapeComponents;
    }

    Engine::FLandscapeHeightmapRegion ALandscapeProxy::AcquireHeightmapRegion(Uint32 TileX, Uint32 TileY, Uint32 Quads) {
        const std::int64_t GlobalX{static_cast<std::int64_t>(TileX) * Quads};
        const std::int64_t GlobalY{static_cast<std::int64_t>(TileY) * Quads};

        for (const auto& Heightmap : mHeightmaps) {
            const std::int64_t X{GlobalX - Heightmap.mGlobalOriginX};
            const std::int64_t Y{GlobalY - Heightmap.mGlobalOriginY};

            if (ContainsHeightmapSpan(X, Heightmap.mTexture->GetSizeX(), Quads) && ContainsHeightmapSpan(Y, Heightmap.mTexture->GetSizeY(), Quads)) {
                return {CoreUObject::MakeObjectRef(Heightmap.mTexture), static_cast<Uint32>(X), static_cast<Uint32>(Y), Quads + 1, Heightmap.mHeightEncoding};
            }
        }

        Uint32 StartX{TileX};
        Uint32 StartY{TileY};
        Uint32 CountX{1};
        Uint32 CountY{1};

        const auto* Proxy{CoreUObject::Cast<Engine::ALandscapeStreamingProxy>(this)};
        if (Proxy != nullptr) {
            const Uint32 RegionStartX{static_cast<Uint32>(Proxy->GetRegionStartX())};
            const Uint32 RegionStartY{static_cast<Uint32>(Proxy->GetRegionStartY())};
            const Uint32 RegionSizeX{static_cast<Uint32>(Proxy->GetRegionSizeX())};
            const Uint32 RegionSizeY{static_cast<Uint32>(Proxy->GetRegionSizeY())};

            if (TileX >= RegionStartX && TileY >= RegionStartY && TileX - RegionStartX < RegionSizeX && TileY - RegionStartY < RegionSizeY) {
                StartX = RegionStartX;
                StartY = RegionStartY;
                CountX = RegionSizeX;
                CountY = RegionSizeY;
            }
        }

        const auto X{MakeHeightmapAxis(TileX, StartX, CountX, Quads)};
        const auto Y{MakeHeightmapAxis(TileY, StartY, CountY, Quads)};
        std::shared_ptr<Asset::UTexture2D> Texture{CoreUObject::NewObject<Asset::UTexture2D>()};
        auto* Landscape{Proxy != nullptr ? Proxy->GetLandscapeActor().Get() : CoreUObject::Cast<Engine::ALandscape>(this)};
        auto* World{GetWorld()};
        const Uint64 QuadsX{Proxy != nullptr ? Proxy->mHeightmapQuadsX : (Landscape != nullptr ? Landscape->GetSizeXInQuads() : 0)};
        const Uint64 QuadsY{Proxy != nullptr ? Proxy->mHeightmapQuadsY : (Landscape != nullptr ? Landscape->GetSizeYInQuads() : 0)};
        const auto* Source{Landscape != nullptr && World != nullptr && QuadsX != 0 && QuadsY != 0 ? Landscape->ResolveHeightmapSource(World->GetAssets()) : nullptr};
        const Engine::FLandscapeHeightEncoding Encoding{Source != nullptr ? Source->GetHeightEncoding() : Engine::FLandscapeHeightEncoding{}};

        if (!Texture->SetOuter(this) || !Texture->SetSRGB(false) || !Texture->SetPixels(X.mSize, Y.mSize, Asset::ETextureFormat::RGBA8, BakeHeightmap(X, Y, Source, QuadsX, QuadsY, Encoding))) {
            return {};
        }

        const auto Reference{CoreUObject::MakeObjectRef(Texture)};
        mHeightmaps.push_back({std::move(Texture), X.mGlobalOrigin, Y.mGlobalOrigin, Encoding});

        return {Reference, static_cast<Uint32>(GlobalX - X.mGlobalOrigin), static_cast<Uint32>(GlobalY - Y.mGlobalOrigin), Quads + 1, Encoding};
    }

    void ALandscapeProxy::ReleaseUnusedHeightmap(CoreUObject::TObjectRef<Asset::UTexture2D> Texture) {
        const auto* Object{Texture.Get()};
        if (Object == nullptr || std::ranges::any_of(GetComponents(), [Texture](const auto& Component) {
            const auto* Tile{CoreUObject::Cast<Engine::ULandscapeComponent>(Component.get())};

            return Tile != nullptr && Tile->GetHeightmapRegion().mTexture == Texture;
        })) {
            return;
        }

        std::erase_if(mHeightmaps, [Object](const FHeightmapTexture& Heightmap) {
            return Heightmap.mTexture.get() == Object;
        });
    }

    std::shared_ptr<Asset::UTexture2D> ALandscapeProxy::RetainHeightmap(CoreUObject::TObjectRef<Asset::UTexture2D> Texture) const {
        const auto* Object{Texture.Get()};
        const auto Found{std::ranges::find_if(mHeightmaps, [Object](const FHeightmapTexture& Heightmap) {
            return Heightmap.mTexture.get() == Object;
        })};

        return Found != mHeightmaps.end() ? Found->mTexture : nullptr;
    }

}
