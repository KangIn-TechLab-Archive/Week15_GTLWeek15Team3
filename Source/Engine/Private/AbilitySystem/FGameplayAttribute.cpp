#include "Engine/AbilitySystem/FGameplayAttribute.h"

#include "Core/Log/Log.h"
#include "CoreUObject/Reflection/FProperty.h"
#include "CoreUObject/Reflection/UClass.h"
#include "CoreUObject/Reflection/UScriptStruct.h"
#include "Engine/AbilitySystem/UAttributeSet.h"

namespace Engine {
    namespace {
        DEFINE_LOG_CATEGORY_STATIC(LogAttribute, Log, All);
    }

    FGameplayAttribute::FGameplayAttribute(const CoreUObject::FProperty* Property, const CoreUObject::UClass* SetClass) {
        if (!Property || !SetClass || !SetClass->IsChildOf(UAttributeSet::StaticClass())
            || Property->GetType() != CoreUObject::EPropertyType::Struct
            || Property->GetStruct() != FGameplayAttributeData::StaticStruct()) {
            return;
        }

        // 파생 클래스에서 검색해도 같은 프로퍼티는 항상 선언한 클래스와 짝을 이룬다.
        for (auto* Class = SetClass; Class; Class = Class->GetSuperClass()) {
            if (Class->FindProperty(Property->GetName()) == Property) {
                mProperty = Property;
                mAttributeSetClass = Class;
                return;
            }
        }
    }

    FGameplayAttribute FGameplayAttribute::Find(const CoreUObject::UClass* SetClass, const Core::FString& Name) {
        for (auto* Class = SetClass; Class; Class = Class->GetSuperClass()) {
            FGameplayAttribute Attribute{Class->FindProperty(Name), Class};
            if (Attribute.IsValid()) {
                return Attribute;
            }
        }
        MACAW_LOG(LogAttribute, Error, "Invalid gameplay attribute '{}.{}'.", SetClass ? SetClass->GetName() : "(null)", Name);
        return {};
    }

    const Core::FString& FGameplayAttribute::GetName() const {
        static const Core::FString Empty;
        return IsValid() ? mProperty->GetName() : Empty;
    }

    const FGameplayAttributeData* FGameplayAttribute::GetGameplayAttributeData(const UAttributeSet& Set) const {
        if (!IsValid() || !Set.IsA(mAttributeSetClass)) {
            return nullptr;
        }
        const auto Value = mProperty->ReadValue(&Set);
        const auto* Address = std::get_if<const void*>(&Value);
        return Address ? static_cast<const FGameplayAttributeData*>(*Address) : nullptr;
    }

    FGameplayAttributeData* FGameplayAttribute::GetGameplayAttributeData(UAttributeSet& Set) const {
        // Getter가 없는 구조체 프로퍼티는 가변 Set의 실제 멤버 주소를 반환한다.
        return const_cast<FGameplayAttributeData*>(GetGameplayAttributeData(static_cast<const UAttributeSet&>(Set)));
    }
}
