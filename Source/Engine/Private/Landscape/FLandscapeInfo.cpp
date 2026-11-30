#include "Engine/Landscape/FLandscapeInfo.h"
#include "Engine/Landscape/ALandscapeStreamingProxy.h"
#include "Engine/Landscape/ULandscapeComponent.h"

#include <algorithm>

namespace Engine {

    /** @brief 부호 있는 두 타일 좌표를 인덱스 키로 결합하는 내부 구현입니다. */
    namespace {

        /**
         * @brief 두 타일 좌표의 비트 패턴을 하나의 키로 결합합니다.
         * @param[in] X 상위 32비트에 저장할 X 좌표입니다.
         * @param[in] Y 하위 32비트에 저장할 Y 좌표입니다.
         * @return 좌표 쌍을 식별하는 64비트 키입니다.
         */
        Uint64 MakeTileKey(Int32 X, Int32 Y) {
            return (static_cast<Uint64>(static_cast<Uint32>(X)) << 32) | static_cast<Uint32>(Y);
        }

    }

    const Core::TArray<CoreUObject::TObjectRef<Engine::ALandscapeStreamingProxy>>& FLandscapeInfo::GetStreamingProxies() const {
        return mStreamingProxies;
    }

    CoreUObject::TObjectRef<Engine::ULandscapeComponent> FLandscapeInfo::FindLandscapeComponent(Int32 X, Int32 Y) const {
        const auto Entry{mComponentsByTile.find(MakeTileKey(X, Y))};

        if (Entry != mComponentsByTile.end()) {
            for (const auto& Component : Entry->second) {
                if (auto* Tile{Component.Get()}; Tile != nullptr && Tile->GetOwner() != nullptr && !Tile->GetOwner()->IsPendingDestroy()) {
                    return Component;
                }
            }
        }

        return {};
    }

    void FLandscapeInfo::RegisterProxy(CoreUObject::TObjectRef<Engine::ALandscapeStreamingProxy> Proxy) {
        if (std::find(mStreamingProxies.begin(), mStreamingProxies.end(), Proxy) == mStreamingProxies.end()) {
            mStreamingProxies.push_back(Proxy);
        }
    }

    void FLandscapeInfo::UnregisterProxy(CoreUObject::TObjectRef<Engine::ALandscapeStreamingProxy> Proxy) {
        std::erase(mStreamingProxies, Proxy);
    }

    void FLandscapeInfo::RegisterComponent(Engine::ULandscapeComponent& Component) {
        auto& Components{mComponentsByTile[MakeTileKey(Component.GetTileX(), Component.GetTileY())]};
        const auto Handle{CoreUObject::MakeObjectRef(&Component)};

        if (std::find(Components.begin(), Components.end(), Handle) == Components.end()) {
            Components.push_back(Handle);
        }
    }

    void FLandscapeInfo::UnregisterComponent(const Engine::ULandscapeComponent& Component) {
        const auto Entry{mComponentsByTile.find(MakeTileKey(Component.GetTileX(), Component.GetTileY()))};

        if (Entry == mComponentsByTile.end()) {
            return;
        }

        std::erase(Entry->second, CoreUObject::MakeObjectRef(&Component));

        if (Entry->second.empty()) {
            mComponentsByTile.erase(Entry);
        }
    }

    bool FLandscapeInfo::IsEmpty() const {
        return mStreamingProxies.empty() && mComponentsByTile.empty();
    }

}
