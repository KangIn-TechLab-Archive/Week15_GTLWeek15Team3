#include "Engine/Landscape/FLandscapeInfo.h"
#include "Engine/Landscape/ALandscapeStreamingProxy.h"
#include "Engine/Landscape/ULandscapeComponent.h"

#include <algorithm>

namespace Engine {

    namespace {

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
