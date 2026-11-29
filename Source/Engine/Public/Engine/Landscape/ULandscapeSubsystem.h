#pragma once

#include "Engine/Landscape/FLandscapeInfo.h"
#include "Engine/Subsystem/UWorldSubsystem.h"
#include "ULandscapeSubsystem.generated.h"

namespace Engine {

    class ALandscape;
    class ALandscapeStreamingProxy;

    UCLASS()
    class ULandscapeSubsystem final : public Engine::UWorldSubsystem {
        GENERATED_BODY()

    public:
        const Engine::FLandscapeInfo* FindLandscapeInfo(const Engine::ALandscape& Landscape) const;

    private:
        friend class ALandscapeStreamingProxy;

        void RegisterLandscapeProxy(Engine::ALandscapeStreamingProxy& Proxy);
        void UnregisterLandscapeProxy(Engine::ALandscapeStreamingProxy& Proxy);

    private:
        CoreUObject::ObjectHashMap<CoreUObject::FObjectHandle, Engine::FLandscapeInfo> mLandscapeInfos{};
    };

}
