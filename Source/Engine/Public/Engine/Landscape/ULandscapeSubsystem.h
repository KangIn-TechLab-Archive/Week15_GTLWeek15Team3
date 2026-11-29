#pragma once

#include "Engine/Landscape/FLandscapeInfo.h"
#include "Engine/Subsystem/UWorldSubsystem.h"
#include "ULandscapeSubsystem.generated.h"

namespace Engine {

    class ALandscape;
    class ALandscapeStreamingProxy;
    class ULandscapeComponent;

    UCLASS()
    class ULandscapeSubsystem final : public Engine::UWorldSubsystem {
        GENERATED_BODY()

    public:
        const Engine::FLandscapeInfo* FindLandscapeInfo(const Engine::ALandscape& Landscape) const;

    private:
        friend class ALandscapeStreamingProxy;
        friend class ULandscapeComponent;

        Engine::FLandscapeInfo* FindOrAddLandscapeInfo(const Engine::ALandscape* Landscape);
        void RegisterLandscapeProxy(Engine::ALandscapeStreamingProxy& Proxy);
        void UnregisterLandscapeProxy(Engine::ALandscapeStreamingProxy& Proxy);
        void RegisterLandscapeComponent(Engine::ULandscapeComponent& Component);
        void UnregisterLandscapeComponent(const Engine::ULandscapeComponent& Component);

    private:
        CoreUObject::ObjectHashMap<CoreUObject::FObjectHandle, Engine::FLandscapeInfo> mLandscapeInfos{};
    };

}
