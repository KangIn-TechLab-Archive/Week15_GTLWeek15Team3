#include "Engine/AbilitySystem/UAbilitySystemComponent.h"

#include "Engine/AbilitySystem/FGameplayTagRegistry.h"
#include "Engine/UWorld.h"
#include <cmath>

namespace Engine {
    FGameplayAbilitySpecHandle UAbilitySystemComponent::GiveAbility(const CoreUObject::UClass* Class, float Level) {
        if (!IsPlaying() || !Class || !Class->IsChildOf(UGameplayAbility::StaticClass()) ||
            !Class->CanCreate() || !std::isfinite(Level)) return {};
        for (const auto& Spec : mAbilitySpecs) {
            if (!Spec.bPendingRemove && Spec.AbilityClass == Class) return Spec.Handle;
        }
        auto Object = Class->CreateInstance();
        if (!Object) return {};
        FGameplayAbilitySpec Spec;
        Spec.Instance.reset(static_cast<UGameplayAbility*>(Object.release()));
        Spec.AbilityClass = Class;
        Spec.Level = Level;
        const auto Handle = FGameplayAbilitySpecHandle::New();
        Spec.Handle = Handle;
        Spec.Instance->mHandle = Handle;
        Spec.Instance->mOwner = this;
        for (const auto& Trigger : Spec.Instance->AbilityTriggers) {
            if (!Trigger.IsValid()) continue;
            auto& Handles = mEventTriggeredAbilities[Trigger];
            if (Handles.empty() || Handles.back() != Handle) Handles.push_back(Handle);
        }
        mAbilitySpecs.push_back(std::move(Spec));
        return Handle;
    }

    FGameplayAbilitySpec* UAbilitySystemComponent::FindAbilitySpecFromHandle(FGameplayAbilitySpecHandle Handle) {
        for (auto& Spec : mAbilitySpecs) {
            if (!Spec.bPendingRemove && Spec.Handle == Handle) return &Spec;
        }
        return nullptr;
    }

    FGameplayAbilitySpec* UAbilitySystemComponent::FindAbilitySpecByTag(const FGameplayTag& Tag) {
        for (auto& Spec : mAbilitySpecs) {
            if (!Spec.bPendingRemove && Spec.Instance->AbilityTags.HasTag(Tag)) return &Spec;
        }
        return nullptr;
    }

    bool UAbilitySystemComponent::IsAbilityActive(const FGameplayTag& Tag) const {
        for (const auto& Spec : mAbilitySpecs) {
            if (!Spec.bPendingRemove && Spec.Instance->IsActive() && Spec.Instance->AbilityTags.HasTag(Tag))
                return true;
        }
        return false;
    }

    bool UAbilitySystemComponent::ClearAbility(FGameplayAbilitySpecHandle Handle) {
        auto* Spec = FindAbilitySpecFromHandle(Handle);
        if (!Spec) return false;
        UWorld::FDispatchScope Scope{GetWorld()};
        FScopedEffectLock Lock{*this};
        Spec->bPendingRemove = true;
        for (auto& [Tag, Handles] : mEventTriggeredAbilities) std::erase(Handles, Handle);
        Spec->Instance->CancelAbility();
        return true;
    }

    bool UAbilitySystemComponent::AreAbilityTagsBlocked(const FGameplayTagContainer& AbilityTags) const {
        // A block on Ability.Attack covers melee. A melee-only block must not cover ranged.
        for (const auto& Tag : AbilityTags.GetTags()) {
            if (mBlockedAbilityTags.GetExplicitTagCount(Tag)) return true;
            for (const auto& Parent : FGameplayTagRegistry::Get().GetParents(Tag)) {
                if (mBlockedAbilityTags.GetExplicitTagCount(Parent)) return true;
            }
        }
        return false;
    }

    void UAbilitySystemComponent::CancelAbilities(const FGameplayTagContainer* WithTags, UGameplayAbility* Ignore) {
        if (WithTags && WithTags->IsEmpty()) return;
        UWorld::FDispatchScope Scope{GetWorld()};
        FScopedEffectLock Lock{*this};
        Core::TArray<FGameplayAbilitySpecHandle> Handles;
        for (const auto& Spec : mAbilitySpecs) {
            auto* Ability = Spec.Instance.get();
            if (!Spec.bPendingRemove && Ability != Ignore && Ability->IsActive() &&
                (!WithTags || Ability->AbilityTags.HasAny(*WithTags))) Handles.push_back(Spec.Handle);
        }
        for (auto Handle : Handles) {
            if (auto* Spec = FindAbilitySpecFromHandle(Handle)) Spec->Instance->CancelAbility();
        }
    }

    EAbilityActivationResult UAbilitySystemComponent::TryActivateAbilityByTag(const FGameplayTag& Tag) {
        auto* Spec = FindAbilitySpecByTag(Tag);
        return TryActivateAbility(Spec ? Spec->Handle : FGameplayAbilitySpecHandle{});
    }

    EAbilityActivationResult UAbilitySystemComponent::TryActivateAbility(FGameplayAbilitySpecHandle Handle,
        const FGameplayEventData* TriggerEventData) {
        using Result = EAbilityActivationResult;
        if (!IsPlaying()) return Result::InvalidOwner;
        UWorld::FDispatchScope Scope{GetWorld()};
        FScopedEffectLock Lock{*this};
        ProcessActiveEffectTime(GetWorld()->GetTimeSeconds());
        if (!IsPlaying()) return Result::InvalidOwner;
        auto* Spec = FindAbilitySpecFromHandle(Handle);
        if (!Spec) return Result::NotGranted;
        auto* Ability = Spec->Instance.get(); // heap address stable until the outermost lock releases
        if (Ability->mActive || Ability->mEnding) return Result::AlreadyActive;
        auto Check = Ability->CanActivateForRequest(TriggerEventData);
        if (Check != Result::Success) return Check;
        if (!IsPlaying() || !FindAbilitySpecFromHandle(Handle) || Ability->mActive) return Result::Failed;

        const auto Serial = ++Ability->mActivationSerial;
        Ability->mActive = true;
        mTags.UpdateTagCountDeferred(Ability->ActivationOwnedTags, +1);
        mBlockedAbilityTags.UpdateTagCountDeferred(Ability->BlockAbilitiesWithTag, +1);
        mTags.BroadcastPendingEvents();
        mBlockedAbilityTags.BroadcastPendingEvents();
        auto StillActive = [&] {
            return IsPlaying() && Ability->mActive && Ability->mActivationSerial == Serial;
        };
        if (!StillActive()) return Result::Failed;
        CancelAbilities(&Ability->CancelAbilitiesWithTag, Ability);
        if (!StillActive()) return Result::Failed;
        Ability->ActivateAbility(TriggerEventData);
        return Result::Success;
    }
}
