#pragma once

#include "CoreUObject/UObject.h"
#include "Engine/AbilitySystem/FActiveGameplayEffect.h"
#include "Engine/AbilitySystem/FGameplayAbilitySpec.h"
#include "Engine/AbilitySystem/FGameplayEventData.h"
#include "Engine/AbilitySystem/FGameplayTagCountContainer.h"
#include "UGameplayAbility.generated.h"

namespace Engine {
    class UAbilitySystemComponent;

    enum class EAbilityActivationResult : Uint8 {
        Success, NotGranted, AlreadyActive, InvalidOwner, TagsBlocked, TagsMissing,
        OnCooldown, CannotAffordCost, Failed
    };
    const char* ToString(EAbilityActivationResult Result);

    // One instance per grant. Reset per-activation fields in ActivateAbility.
    UCLASS(Abstract)
    class UGameplayAbility : public CoreUObject::UObject {
        GENERATED_BODY()
    public:
        FGameplayTagContainer AbilityTags, CancelAbilitiesWithTag, BlockAbilitiesWithTag;
        FGameplayTagContainer ActivationOwnedTags, ActivationRequiredTags, ActivationBlockedTags;
        const CoreUObject::UClass* CostGameplayEffectClass{};
        const CoreUObject::UClass* CooldownGameplayEffectClass{};
        Core::TArray<FGameplayTag> AbilityTriggers;

        virtual EAbilityActivationResult CanActivateAbility() const;
        virtual EAbilityActivationResult CanActivateForRequest(const FGameplayEventData*) const {
            return CanActivateAbility();
        }
        virtual void ActivateAbility(const FGameplayEventData* TriggerEventData) = 0;
        virtual void OnEndAbility(bool /*bWasCancelled*/) {}
        bool CommitAbility();
        bool CheckCost() const;
        bool CheckCooldown() const;
        float GetCooldownTimeRemaining() const;
        const FGameplayTagContainer* GetCooldownTags() const;
        void EndAbility() { EndInternal(false); }
        void CancelAbility() { EndInternal(true); }
        bool IsActive() const { return mActive; }

    protected:
        template<class T>
        void ListenForGameplayEvent(const FGameplayTag& Tag, void (T::*Fn)(const FGameplayEventData&)) {
            if (!mActive || !Tag.IsValid()) return;
            auto& Delegate = EventDelegate(Tag);
            if (Delegate.AddDynamic(static_cast<T*>(this), Fn)) mEventSubscriptions.push_back(&Delegate);
        }
        template<class T>
        void ListenForGameplayTagChanged(const FGameplayTag& Tag, EGameplayTagEventType Type,
            void (T::*Fn)(const FGameplayTag&, Int32)) {
            if (!mActive || !Tag.IsValid()) return;
            auto& Delegate = TagDelegate(Tag, Type);
            if (Delegate.AddDynamic(static_cast<T*>(this), Fn)) mTagSubscriptions.push_back(&Delegate);
        }
        bool SetAnimationStateInt(const Core::FString& Variable, Int32 Value);
        bool SetAnimationStateBool(const Core::FString& Variable, bool Value);
        FGameplayEffectSpec MakeOutgoingGameplayEffectSpec(const CoreUObject::UClass* Class, float Level = 1) const;
        FActiveGameplayEffectHandle ApplyGameplayEffectToOwner(const CoreUObject::UClass* Class, float Level = 1);
        void SendGameplayEvent(const FGameplayTag& Tag, FGameplayEventData Data);
        UAbilitySystemComponent* GetAbilitySystemComponent() const { return mOwner; }
        AActor* GetAvatarActor() const;
        Uint64 GetActivationSerial() const { return mActivationSerial; }
        const FGameplayAbilitySpecHandle& GetSpecHandle() const { return mHandle; }

    private:
        friend class UAbilitySystemComponent;
        friend class UAnimNotifyState_MeleeHit;
        void EndInternal(bool bWasCancelled);
        FOnGameplayEvent& EventDelegate(const FGameplayTag& Tag);
        FOnGameplayTagCountChanged& TagDelegate(const FGameplayTag& Tag, EGameplayTagEventType Type);

        UAbilitySystemComponent* mOwner{};
        FGameplayAbilitySpecHandle mHandle;
        Uint64 mActivationSerial{};
        bool mActive{}, mEnding{};
        Core::TArray<Core::FString> mOwnedAnimationBools;
        Core::TArray<FOnGameplayEvent*> mEventSubscriptions;
        Core::TArray<FOnGameplayTagCountChanged*> mTagSubscriptions;
    };
}
