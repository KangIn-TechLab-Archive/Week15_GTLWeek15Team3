#pragma once

#include "Core/FName.h"
#include "Core/Math/FVector.h"
#include "Core/Types.h"
#include "Engine/Component/UActorComponent.h"

#include <optional>
#include "UBlackboardComponent.generated.h"

namespace Asset {
    class UBlackboardData;
}

namespace Engine {

    /** @brief 액터별 AI 판단에 사용하는 런타임 값을 보관합니다. */
    UCLASS()
    class UBlackboardComponent : public Engine::UActorComponent {
        GENERATED_BODY()

    public:
        /** @brief 키 정의를 적용하고 모든 bool 값을 false로 초기화합니다. */
        void InitializeBlackboard(const Asset::UBlackboardData& Data);

        /** @brief 초기화된 Blackboard는 정의에 없는 키를 무시합니다. */
        void SetValueAsBool(const Core::FName& Key, bool Value);

        /** @brief 키가 없으면 false를 반환하고 OutValue는 그대로 둡니다. */
        bool TryGetValueAsBool(const Core::FName& Key, bool& OutValue) const;
        void SetValueAsVector(const Core::FName& Key, const FVector& Value);
        bool TryGetValueAsVector(const Core::FName& Key, FVector& OutValue) const;

    private:
        Core::TMap<Core::FName, bool, Core::FNameHash> mBoolValues{};
        Core::TMap<Core::FName, std::optional<FVector>, Core::FNameHash> mVectorValues{};
        bool mHasKeyDefinitions{false};
    };

}
