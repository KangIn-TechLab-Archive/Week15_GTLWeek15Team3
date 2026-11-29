#include "Engine/Landscape/ULandscapeSubsystem.h"
#include "Engine/Landscape/ALandscape.h"
#include "Engine/Landscape/ALandscapeStreamingProxy.h"

namespace Engine {

    const Engine::FLandscapeInfo* ULandscapeSubsystem::FindLandscapeInfo(const Engine::ALandscape& Landscape) const {
        const auto Info{mLandscapeInfos.find(Landscape.GetHandle())};

        return Info != mLandscapeInfos.end() ? &Info->second : nullptr;
    }

    void ULandscapeSubsystem::RegisterLandscapeProxy(Engine::ALandscapeStreamingProxy& Proxy) {
        const auto* Landscape{Proxy.GetLandscapeActor().Get()};

        if (Landscape != nullptr && !Landscape->IsPendingDestroy() && (Landscape->GetWorld() == nullptr || Landscape->GetWorld() == GetWorld())) {
            mLandscapeInfos[Landscape->GetHandle()].RegisterProxy(CoreUObject::MakeObjectRef(&Proxy));
        }
    }

    void ULandscapeSubsystem::UnregisterLandscapeProxy(Engine::ALandscapeStreamingProxy& Proxy) {
        const auto Info{mLandscapeInfos.find(Proxy.GetLandscapeActor().GetHandle())};

        if (Info == mLandscapeInfos.end()) {
            return;
        }

        Info->second.UnregisterProxy(CoreUObject::MakeObjectRef(&Proxy));

        if (Info->second.GetStreamingProxies().empty()) {
            mLandscapeInfos.erase(Info);
        }
    }

}
