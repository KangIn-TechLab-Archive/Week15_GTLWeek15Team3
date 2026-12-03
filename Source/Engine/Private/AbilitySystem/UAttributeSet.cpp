#include "Engine/AbilitySystem/UAttributeSet.h"

#include "CoreUObject/Reflection/UClass.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"

namespace Engine {
    AActor* UAttributeSet::GetOwningActor() const {
        return mOwner ? mOwner->GetOwner() : nullptr;
    }

    void UAttributeSet::SetAttributeBase(const FGameplayAttribute& Attribute, float Value) {
        mOwner->SetNumericAttributeBase(Attribute, Value);
    }

    Core::TArray<FGameplayAttribute> UAttributeSet::GetAllAttributes() const {
        Core::TArray<FGameplayAttribute> Result;
        const auto* Class = GetClass();
        for (const auto* Property : Class->GetAllProperties()) {
            FGameplayAttribute Attribute{Property, Class};
            if (Attribute.IsValid()) {
                Result.push_back(Attribute);
            }
        }
        return Result;
    }
}
