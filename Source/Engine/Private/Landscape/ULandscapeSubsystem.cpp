#include "Engine/Landscape/ULandscapeSubsystem.h"
#include "Engine/Landscape/ALandscape.h"
#include "Engine/Landscape/ALandscapeStreamingProxy.h"
#include "Engine/Landscape/ULandscapeComponent.h"
#include "CoreUObject/Reflection/Cast.h"

namespace Engine {

    /** @brief 타일에서 등록 대상인 루트 지형을 찾는 내부 함수입니다. */
    namespace {

        /**
         * @brief 타일의 소유 액터를 통해 루트 지형을 해석합니다.
         * @param[in] Component 루트 지형을 찾을 타일입니다.
         * @return 루트 지형의 비소유 참조입니다. 소유자를 해석할 수 없으면 빈 참조입니다.
         */
        CoreUObject::TObjectRef<Engine::ALandscape> GetComponentLandscape(const Engine::ULandscapeComponent& Component) {
            const auto* Proxy{CoreUObject::Cast<Engine::ALandscapeStreamingProxy>(Component.GetOwner())};

            return Proxy != nullptr ? Proxy->GetLandscapeActor() : CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::ALandscape>(Component.GetOwner()));
        }

    }

    const Engine::FLandscapeInfo* ULandscapeSubsystem::FindLandscapeInfo(const Engine::ALandscape& Landscape) const {
        const auto Info{mLandscapeInfos.find(Landscape.GetHandle())};

        return Info != mLandscapeInfos.end() ? &Info->second : nullptr;
    }

    Engine::FLandscapeInfo* ULandscapeSubsystem::FindOrAddLandscapeInfo(const Engine::ALandscape* Landscape) {
        if (Landscape == nullptr || Landscape->IsPendingDestroy() || (Landscape->GetWorld() != nullptr && Landscape->GetWorld() != GetWorld())) {
            return nullptr;
        }

        return &mLandscapeInfos[Landscape->GetHandle()];
    }

    void ULandscapeSubsystem::RegisterLandscapeProxy(Engine::ALandscapeStreamingProxy& Proxy) {
        auto* Info{FindOrAddLandscapeInfo(Proxy.GetLandscapeActor().Get())};

        if (Info == nullptr) {
            return;
        }

        Info->RegisterProxy(CoreUObject::MakeObjectRef(&Proxy));

        for (const auto& Component : Proxy.GetLandscapeComponents()) {
            if (auto* Tile{Component.Get()}; Tile != nullptr && Tile->IsRegistered()) {
                Info->RegisterComponent(*Tile);
            }
        }
    }

    void ULandscapeSubsystem::UnregisterLandscapeProxy(Engine::ALandscapeStreamingProxy& Proxy) {
        const auto Info{mLandscapeInfos.find(Proxy.GetLandscapeActor().GetHandle())};

        if (Info == mLandscapeInfos.end()) {
            return;
        }

        Info->second.UnregisterProxy(CoreUObject::MakeObjectRef(&Proxy));

        for (const auto& Component : Proxy.GetLandscapeComponents()) {
            if (const auto* Tile{Component.Get()}; Tile != nullptr && Tile->IsRegistered()) {
                Info->second.UnregisterComponent(*Tile);
            }
        }

        if (Info->second.IsEmpty()) {
            mLandscapeInfos.erase(Info);
        }
    }

    void ULandscapeSubsystem::RegisterLandscapeComponent(Engine::ULandscapeComponent& Component) {
        if (auto* Info{FindOrAddLandscapeInfo(GetComponentLandscape(Component).Get())}; Info != nullptr) {
            Info->RegisterComponent(Component);
        }
    }

    void ULandscapeSubsystem::UnregisterLandscapeComponent(const Engine::ULandscapeComponent& Component) {
        const auto Info{mLandscapeInfos.find(GetComponentLandscape(Component).GetHandle())};

        if (Info == mLandscapeInfos.end()) {
            return;
        }

        Info->second.UnregisterComponent(Component);

        if (Info->second.IsEmpty()) {
            mLandscapeInfos.erase(Info);
        }
    }

}
