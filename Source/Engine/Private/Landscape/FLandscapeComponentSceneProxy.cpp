#include "Engine/Landscape/FLandscapeComponentSceneProxy.h"
#include "Engine/Landscape/ULandscapeComponent.h"
#include "Asset/UStaticMesh.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "PhysicsRuntime/UBodySetup.h"

#include <mutex>
#include <utility>

using namespace Engine;

/** @brief 프록시가 공유할 타일 격자 메시를 생성하는 내부 구현입니다. */
namespace {

    /**
     * @brief 원점을 첫 모서리로 하는 타일용 평면 격자와 UV를 만듭니다.
     * @param[in] Quads 한 변의 쿼드 수입니다.
     * @return 각 쿼드를 위쪽을 향하는 삼각형 두 개로 나눈 메시 데이터입니다.
     */
    Asset::FMeshData BuildGrid(Uint32 Quads, bool SetTessFlag, std::span<const Uint8> QuadHoleMasks) {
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
                const Uint32 A{Y * Side + X};
                const Uint32 B{A + 1};
                const Uint32 D{A + Side};
                const Uint32 C{D + 1};
                const Uint8 HoleMask{QuadHoleMasks.empty() ? Uint8{0} : QuadHoleMasks[Y * Quads + X]};
                if (HoleMask == 0) {
                    Indices.insert(Indices.end(), {A, B, C, A, C, D});
                } else if (HoleMask == PhysicsRuntime::HeightFieldTriangle0Hole) {
                    if (SetTessFlag) {
                        Indices.insert(Indices.end(), {A, B, C});
                    } else {
                        Indices.insert(Indices.end(), {B, C, D});
                    }
                } else if (HoleMask == PhysicsRuntime::HeightFieldTriangle1Hole) {
                    if (SetTessFlag) {
                        Indices.insert(Indices.end(), {A, C, D});
                    } else {
                        Indices.insert(Indices.end(), {A, B, D});
                    }
                }
            }
        }

        return Mesh;
    }

    std::shared_ptr<Asset::UStaticMesh> CreateGrid(Uint32 Quads, bool SetTessFlag, std::span<const Uint8> QuadHoleMasks) {
        auto Data{BuildGrid(Quads, SetTessFlag, QuadHoleMasks)};
        if (Data.GetIndices().empty()) {
            return {};
        }

        std::shared_ptr<Asset::UStaticMesh> Mesh{CoreUObject::NewObject<Asset::UStaticMesh>()};
        if (Mesh == nullptr || !Mesh->SetMeshData(std::move(Data))) {
            return {};
        }

        return Mesh;
    }
}

std::shared_ptr<Asset::UStaticMesh> Engine::AcquireLandscapeGrid(Uint32 Quads, bool SetTessFlag, std::span<const Uint8> QuadHoleMasks) {
    constexpr Uint32 MaxQuads{1024};
    if (Quads == 0 || Quads > MaxQuads) {
        return {};
    }
    if (!QuadHoleMasks.empty()) {
        return QuadHoleMasks.size() == static_cast<Index_t>(Quads) * Quads ? CreateGrid(Quads, SetTessFlag, QuadHoleMasks) : nullptr;
    }

    // 타일 위치를 별도로 적용하므로 Quad 수가 같으면 격자를 공유할 수 있습니다.
    // 캐시는 약한 참조만 보관하고 컴포넌트와 씬 프록시가 리소스의 수명을 유지합니다.
    static Core::TMap<Uint32, std::weak_ptr<Asset::UStaticMesh>> Grids{};
    static std::mutex Mutex{};
    const std::lock_guard Lock{Mutex};
    auto& Grid{Grids[Quads]};

    if (auto Existing{Grid.lock()}; Existing != nullptr) {
        return Existing;
    }

    auto Mesh{CreateGrid(Quads, true, {})};
    Grid = Mesh;

    return Mesh;
}

FLandscapeComponentSceneProxy::FLandscapeComponentSceneProxy(std::shared_ptr<Asset::UStaticMesh> Grid, std::shared_ptr<Asset::UTexture2D> Heightmap, const FVector2& HeightmapOrigin, const Engine::FLandscapeHeightEncoding& HeightEncoding)
    : mGrid{std::move(Grid)},
      mHeightmap{std::move(Heightmap)},
      mHeightmapOrigin{HeightmapOrigin},
      mHeightEncoding{HeightEncoding} {
}

EVertexFactoryType FLandscapeComponentSceneProxy::GetVertexFactoryType() const {
    return EVertexFactoryType::Landscape;
}

Asset::UTexture2D* FLandscapeComponentSceneProxy::GetHeightmap() const {
    return mHeightmap.get();
}

const FVector2& FLandscapeComponentSceneProxy::GetHeightmapOrigin() const {
    return mHeightmapOrigin;
}

const Engine::FLandscapeHeightEncoding& FLandscapeComponentSceneProxy::GetHeightEncoding() const {
    return mHeightEncoding;
}
