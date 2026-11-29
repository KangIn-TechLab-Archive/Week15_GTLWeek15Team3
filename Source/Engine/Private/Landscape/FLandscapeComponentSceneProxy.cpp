#include "Engine/Landscape/FLandscapeComponentSceneProxy.h"
#include "Engine/Landscape/ULandscapeComponent.h"
#include "Asset/UStaticMesh.h"
#include "Asset/UTexture2D.h"
#include "CoreUObject/Reflection/NewObject.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <mutex>
#include <numbers>
#include <utility>

using namespace Engine;

namespace {
    constexpr Uint32 HeightmapSide{512};
    static_assert(std::has_single_bit(HeightmapSide));

    constexpr float HillHeight{24.0f};
    constexpr float RidgeHeight{10.0f};
    constexpr float DetailHeight{5.0f};

    float ReadHeightSample(const Core::TArray<Uint8>& Pixels, Index_t Index) {
        float Sample{};
        std::memcpy(&Sample, Pixels.data() + Index * sizeof(Sample), sizeof(Sample));

        return Sample;
    }

    Core::TArray<Uint8> BuildHeightmap() {
        constexpr float PhaseStep{2.0f * std::numbers::pi_v<float> / HeightmapSide};
        Core::TArray<Uint8> Pixels{};
        Pixels.resize(HeightmapSide * HeightmapSide * sizeof(float));

        for (Uint32 Y{}; Y < HeightmapSide; ++Y) {
            const float PhaseY{PhaseStep * Y};

            for (Uint32 X{}; X < HeightmapSide; ++X) {
                const float PhaseX{PhaseStep * X};
                const float Height{HillHeight * std::sin(PhaseX) * std::sin(PhaseY) + RidgeHeight * std::sin(2.0f * PhaseX + PhaseY) + DetailHeight * std::sin(PhaseX - 3.0f * PhaseY)};
                const Index_t Offset{(Y * HeightmapSide + X) * sizeof(Height)};
                std::memcpy(Pixels.data() + Offset, &Height, sizeof(Height));
            }
        }

        return Pixels;
    }

    Asset::FMeshData BuildGrid(Uint32 Quads) {
        constexpr float QuadSize{Engine::LandscapeQuadSize.GetBase()};
        // 격자 양 끝을 포함하므로 한 변의 정점 수는 Quad 수보다 하나 많습니다.
        const Uint32 Side{Quads + 1};
        const Uint32 Vertices{Side * Side};
        const float UVScale{1.0f / static_cast<float>(Quads)};
        Asset::FMeshData Mesh{};
        auto& Positions{Mesh.GetPositions()};
        auto& Indices{Mesh.GetIndices()};
        auto& UVs{Mesh.GetUVChannels().emplace_back()};

        Positions.reserve(Vertices);
        UVs.reserve(Vertices);
        Indices.reserve(6 * Quads * Quads);
        Mesh.GetNormals().assign(Vertices, {0.0f, 0.0f, 1.0f});
        Mesh.GetTangents().assign(Vertices, {1.0f, 0.0f, 0.0f, 1.0f});

        for (Uint32 Y{}; Y < Side; ++Y) {
            for (Uint32 X{}; X < Side; ++X) {
                Positions.emplace_back(QuadSize * X, QuadSize * Y, 0.0f);
                UVs.emplace_back(UVScale * X, UVScale * Y);
            }
        }

        // 기본 Plane과 같은 정점 순서로 각 Quad를 위쪽을 향하는 삼각형 두 개로 나눕니다.
        for (Uint32 Y{}; Y < Quads; ++Y) {
            for (Uint32 X{}; X < Quads; ++X) {
                const Uint32 Start{Y * Side + X};
                Indices.insert(Indices.end(), {Start, Start + 1, Start + Side + 1, Start, Start + Side + 1, Start + Side});
            }
        }

        return Mesh;
    }
}

FLandscapeRenderResources::FLandscapeRenderResources(std::unique_ptr<Asset::UStaticMesh> Mesh, std::unique_ptr<Asset::UTexture2D> Heightmap)
    : mMesh{std::move(Mesh)},
      mHeightmap{std::move(Heightmap)},
      mBounds{CalculateBounds(0, 0, mHeightmap->GetSizeX(), mHeightmap->GetSizeY())} {
}

FLandscapeRenderResources::~FLandscapeRenderResources() = default;

std::shared_ptr<const FLandscapeRenderResources> FLandscapeRenderResources::Acquire(Uint32 Quads) {
    constexpr Uint32 MaxQuads{1024};
    if (Quads == 0 || Quads > MaxQuads) {
        return {};
    }

    // 타일 위치를 별도로 적용하므로 Quad 수가 같으면 격자를 공유할 수 있습니다.
    // 캐시는 약한 참조만 보관하고 컴포넌트와 씬 프록시가 리소스의 수명을 유지합니다.
    static Core::TMap<Uint32, std::weak_ptr<const FLandscapeRenderResources>> Grids{};
    static std::mutex Mutex{};
    const std::lock_guard Lock{Mutex};
    auto& Grid{Grids[Quads]};

    if (auto Existing{Grid.lock()}; Existing != nullptr) {
        return Existing;
    }

    auto Mesh{CoreUObject::NewObject<Asset::UStaticMesh>()};
    auto Heightmap{CoreUObject::NewObject<Asset::UTexture2D>()};
    if (!Mesh->SetMeshData(BuildGrid(Quads)) || !Heightmap->SetPixels(HeightmapSide, HeightmapSide, Asset::ETextureFormat::R32Float, BuildHeightmap())) {
        return {};
    }

    auto Resources{std::make_shared<FLandscapeRenderResources>(std::move(Mesh), std::move(Heightmap))};
    Grid = Resources;

    return Resources;
}

Asset::UStaticMesh* FLandscapeRenderResources::GetMesh() const {
    return mMesh.get();
}

Asset::UTexture2D* FLandscapeRenderResources::GetHeightmap() const {
    return mHeightmap.get();
}

FVector2 FLandscapeRenderResources::GetHeightmapOrigin(Uint32 TileX, Uint32 TileY, Uint32 Quads) const {
    return {static_cast<float>((static_cast<Uint64>(TileX) * Quads) % mHeightmap->GetSizeX()), static_cast<float>((static_cast<Uint64>(TileY) * Quads) % mHeightmap->GetSizeY())};
}

FBox FLandscapeRenderResources::GetTileBounds(const FVector2& HeightmapOrigin, Uint32 Quads) const {
    const Uint32 Width{mHeightmap->GetSizeX()};
    const Uint32 Height{mHeightmap->GetSizeY()};
    const Uint32 SampleWidth{std::min(Quads + 1, Width)};
    const Uint32 SampleHeight{std::min(Quads + 1, Height)};

    if (SampleWidth == Width && SampleHeight == Height) {
        return mBounds;
    }

    return CalculateBounds(static_cast<Uint32>(HeightmapOrigin.x), static_cast<Uint32>(HeightmapOrigin.y), SampleWidth, SampleHeight);
}

float FLandscapeRenderResources::ReadHeight(Uint32 X, Uint32 Y) const {
    const Uint32 Width{mHeightmap->GetSizeX()};
    const Uint32 Height{mHeightmap->GetSizeY()};
    const Index_t Index{(Y & (Height - 1)) * Width + (X & (Width - 1))};

    return ReadHeightSample(mHeightmap->GetPixels(), Index);
}

FBox FLandscapeRenderResources::CalculateBounds(Uint32 OriginX, Uint32 OriginY, Uint32 SampleWidth, Uint32 SampleHeight) const {
    const auto& Pixels{mHeightmap->GetPixels()};
    const Uint32 Width{mHeightmap->GetSizeX()};
    const Uint32 MaskX{Width - 1};
    const Uint32 MaskY{mHeightmap->GetSizeY() - 1};
    float Minimum{std::numeric_limits<float>::max()};
    float Maximum{std::numeric_limits<float>::lowest()};

    for (Uint32 Y{}; Y < SampleHeight; ++Y) {
        const Index_t Row{((OriginY + Y) & MaskY) * Width};

        for (Uint32 X{}; X < SampleWidth; ++X) {
            const float Sample{ReadHeightSample(Pixels, Row + ((OriginX + X) & MaskX))};
            Minimum = std::min(Minimum, Sample);
            Maximum = std::max(Maximum, Sample);
        }
    }

    FBox Bounds{mMesh->GetMeshData().GetBounds()};
    Bounds.mMinimum.z = Minimum;
    Bounds.mMaximum.z = Maximum;

    return Bounds;
}

FLandscapeComponentSceneProxy::FLandscapeComponentSceneProxy(std::shared_ptr<const Engine::FLandscapeRenderResources> Resources, const FVector2& HeightmapOrigin)
    : mResources{std::move(Resources)},
      mHeightmapOrigin{HeightmapOrigin} {
}

EVertexFactoryType FLandscapeComponentSceneProxy::GetVertexFactoryType() const {
    return EVertexFactoryType::Landscape;
}

Asset::UTexture2D* FLandscapeComponentSceneProxy::GetHeightmap() const {
    return mResources->GetHeightmap();
}

const FVector2& FLandscapeComponentSceneProxy::GetHeightmapOrigin() const {
    return mHeightmapOrigin;
}
