#include "Engine/Component/UBlackboardComponent.h"
#include "Asset/AI/UBlackboardData.h"

namespace Engine {

    void UBlackboardComponent::InitializeBlackboard(const Asset::UBlackboardData& Data) {
        Core::TMap<Core::FName, bool, Core::FNameHash> Values;
        Values.reserve(Data.GetBoolKeys().size());
        for (const Core::FName& Key : Data.GetBoolKeys()) {
            Values.emplace(Key, false);
        }

        mBoolValues.swap(Values);
        mHasKeyDefinitions = true;
    }

    void UBlackboardComponent::SetValueAsBool(const Core::FName& Key, bool Value) {
        if (mHasKeyDefinitions && !mBoolValues.contains(Key)) {
            return;
        }

        mBoolValues.insert_or_assign(Key, Value);
    }

    bool UBlackboardComponent::TryGetValueAsBool(const Core::FName& Key, bool& OutValue) const {
        const auto Found{mBoolValues.find(Key)};
        if (Found == mBoolValues.end()) {
            return false;
        }

        OutValue = Found->second;
        return true;
    }

}
