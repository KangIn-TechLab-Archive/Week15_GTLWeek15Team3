#pragma once

#include "CoreUObject/TObjectRef.h"

namespace Engine {

    class ALandscapeStreamingProxy;
    class ULandscapeComponent;
    class ULandscapeSubsystem;

    class FLandscapeInfo {
    public:
        const Core::TArray<CoreUObject::TObjectRef<Engine::ALandscapeStreamingProxy>>& GetStreamingProxies() const;
        CoreUObject::TObjectRef<Engine::ULandscapeComponent> FindLandscapeComponent(Int32 X, Int32 Y) const;

    private:
        friend class ULandscapeSubsystem;

        void RegisterProxy(CoreUObject::TObjectRef<Engine::ALandscapeStreamingProxy> Proxy);
        void UnregisterProxy(CoreUObject::TObjectRef<Engine::ALandscapeStreamingProxy> Proxy);
        void RegisterComponent(Engine::ULandscapeComponent& Component);
        void UnregisterComponent(const Engine::ULandscapeComponent& Component);
        bool IsEmpty() const;

    private:
        Core::TArray<CoreUObject::TObjectRef<Engine::ALandscapeStreamingProxy>> mStreamingProxies{};
        Core::TMap<Uint64, Core::TArray<CoreUObject::TObjectRef<Engine::ULandscapeComponent>>> mComponentsByTile{};
    };

}
