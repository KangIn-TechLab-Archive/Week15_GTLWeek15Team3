#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include <functional>
#include "FGameplayAttribute.generated.h"

namespace CoreUObject {
    class FProperty;
    class UClass;
}

namespace Engine {
    class UAttributeSet;

    USTRUCT()
    struct FGameplayAttributeData {
        GENERATED_BODY()

    public:
        FGameplayAttributeData() = default;
        FGameplayAttributeData(float Default) : mBaseValue{Default}, mCurrentValue{Default} {}
        float GetBaseValue() const { return mBaseValue; }
        float GetCurrentValue() const { return mCurrentValue; }
        void SetBaseValue(float Value) { mBaseValue = Value; }
        void SetCurrentValue(float Value) { mCurrentValue = Value; }

    private:
        UPROPERTY(Edit, Serialize)
        float mBaseValue{};
        UPROPERTY(Transient)
        float mCurrentValue{};
    };

    // 속성 식별자는 인스턴스가 아니라 클래스의 반사 프로퍼티를 가리킨다.
    struct FGameplayAttribute {
        FGameplayAttribute() = default;
        FGameplayAttribute(const CoreUObject::FProperty* Property, const CoreUObject::UClass* SetClass);
        static FGameplayAttribute Find(const CoreUObject::UClass* SetClass, const Core::FString& Name);
        bool IsValid() const { return mProperty != nullptr; }
        const Core::FString& GetName() const;
        const CoreUObject::UClass* GetAttributeSetClass() const { return mAttributeSetClass; }
        FGameplayAttributeData* GetGameplayAttributeData(UAttributeSet& Set) const;
        const FGameplayAttributeData* GetGameplayAttributeData(const UAttributeSet& Set) const;
        bool operator==(const FGameplayAttribute&) const = default;

    private:
        friend struct std::hash<FGameplayAttribute>;
        const CoreUObject::FProperty* mProperty{};
        const CoreUObject::UClass* mAttributeSetClass{};
    };
}

template <>
struct std::hash<Engine::FGameplayAttribute> {
    std::size_t operator()(const Engine::FGameplayAttribute& Attribute) const noexcept {
        return std::hash<const CoreUObject::FProperty*>{}(Attribute.mProperty);
    }
};

#define ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
    static Engine::FGameplayAttribute Get##PropertyName##Attribute() { \
        static const auto Attribute = Engine::FGameplayAttribute::Find(ClassName::StaticClass(), #PropertyName); \
        return Attribute; \
    } \
    float Get##PropertyName() const { return m##PropertyName.GetCurrentValue(); } \
    void Set##PropertyName(float NewValue) { \
        if (GetOwningAbilitySystemComponent()) { \
            SetAttributeBase(Get##PropertyName##Attribute(), NewValue); \
        } else { \
            Init##PropertyName(NewValue); \
        } \
    } \
    void Init##PropertyName(float NewValue) { \
        m##PropertyName.SetBaseValue(NewValue); \
        m##PropertyName.SetCurrentValue(NewValue); \
    }
