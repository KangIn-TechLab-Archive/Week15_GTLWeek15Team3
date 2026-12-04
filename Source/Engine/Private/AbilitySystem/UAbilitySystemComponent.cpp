#include "Engine/AbilitySystem/UAbilitySystemComponent.h"

#include "Engine/APawn.h"
#include "Engine/APlayerState.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/AbilitySystem/UGameplayCueManager.h"
#include "Engine/Audio/UAudioSubsystem.h"
#include "Engine/UWorld.h"
#include <cmath>

namespace Engine {
    UAbilitySystemComponent::UAbilitySystemComponent() {
        SetTickGroup(ETickingGroup::PrePhysics);
        GetPrimaryComponentTick().SetTickEnabled(true);
        SetEditorTickable(false);
    }

    UAbilitySystemComponent* UAbilitySystemComponent::Find(const AActor* Actor) {
        if (!Actor || Actor->IsPendingDestroy()) return nullptr;
        // Spatial queries must not hit the state actor as a second combatant.
        if (Actor->IsA<APlayerState>()) return nullptr;
        if (auto* Pawn = CoreUObject::Cast<APawn>(Actor))
            if (auto* State = Pawn->GetPlayerState()) return State->GetAbilitySystemComponent();
        for (const auto& Component : Actor->GetComponents()) {
            if (Component->IsA<UAbilitySystemComponent>()) return static_cast<UAbilitySystemComponent*>(Component.get());
        }
        return nullptr;
    }

    AActor* UAbilitySystemComponent::GetAvatarActor() const {
        return mExplicitAvatar ? mAvatar.Get() : GetOwner();
    }

    void UAbilitySystemComponent::SetAvatarActor(AActor* Avatar) {
        if (Avatar && (Avatar->IsPendingDestroy() || Avatar->GetWorld() != GetWorld())) return;
        auto* Old = GetAvatarActor();
        if (Old == Avatar && mExplicitAvatar) return;
        UWorld::FDispatchScope Scope{GetWorld()};
        FScopedEffectLock Lock{*this};
        auto Relay = [&](EGameplayCueEvent Event) {
            const auto Snapshot = mActiveEffects;
            for (const auto& Effect : Snapshot)
                if (!Effect.bPendingRemove && FindActiveEffect(Effect.Handle))
                    InvokeGameplayCues(Effect.Spec, Effect.Handle, Event);
        };
        if (Old && IsPlaying()) {
            CancelAbilities();
            Old->GetOnAnimNotify().RemoveAll(this);
            Relay(EGameplayCueEvent::Removed);
        }
        ++mAvatarRevision;
        OnAvatarDetached.Broadcast();
        mExplicitAvatar = true;
        mAvatar = CoreUObject::MakeObjectRef(Avatar);
        if (Avatar && IsPlaying()) {
            Avatar->GetOnAnimNotify().AddDynamic(this, &UAbilitySystemComponent::HandleAnimNotify);
            Relay(EGameplayCueEvent::WhileActive);
        }
    }

    bool UAbilitySystemComponent::IsPlaying() const {
        return mState == EState::Playing && GetOwner() && !GetOwner()->IsPendingDestroy();
    }

    void UAbilitySystemComponent::BeginPlay() {
        if (mState == EState::Playing) return;
        mState = EState::Playing;
        if (auto* Avatar = GetAvatarActor()) Avatar->GetOnAnimNotify().AddDynamic(this, &UAbilitySystemComponent::HandleAnimNotify);
        for (auto& Set : mAttributeSets) InitializeSet(*Set);
    }

    void UAbilitySystemComponent::EndPlay() {
        if (mState != EState::Playing) return;
        mState = EState::EndingPlay;
        ++mAvatarRevision;
        OnAvatarDetached.Broadcast();
        OnAvatarDetached.Clear();
        CancelAbilities();
        {
            FScopedEffectLock Lock{*this};
            for (size_t I = 0; I < mActiveEffects.size(); ++I) {
                RemoveActiveGameplayEffect(mActiveEffects[I].Handle);
            }
        }
        if (auto* Avatar = GetAvatarActor()) Avatar->GetOnAnimNotify().RemoveAll(this);
        mEventTriggeredAbilities.clear();
        mAbilitySpecs.clear();
        mAnimatingAbility.clear();
        mGameplayEventDelegates.clear();
        mOnAbilityEnded.Clear();
        OnActiveEffectAdded.Clear();
        OnActiveEffectRemoved.Clear();
        mTags.Reset();
        mBlockedAbilityTags.Reset();
        mLooseCounts.clear();
        mAttributeChangeDelegates.clear();
        mAttributeSets.clear();
        // World subsystems survive EndPlay until Shutdown. Drop presentation state on Stop too.
        if (GetWorld() && GetWorld()->GetPlayState() == EWorldPlayState::Stopping) {
            if (auto* Cues = GetWorld()->GetSubsystem<UGameplayCueManager>()) Cues->ClearActiveCues();
            if (auto* Audio = GetWorld()->GetSubsystem<UAudioSubsystem>()) Audio->StopAllSounds();
        }
        mState = EState::Inactive;
    }

    void UAbilitySystemComponent::InitializeSet(UAttributeSet& Set) {
        Set.mOwner = this;
        for (const auto& Attribute : Set.GetAllAttributes()) {
            if (auto* Data = Attribute.GetGameplayAttributeData(Set)) Data->SetCurrentValue(Data->GetBaseValue());
        }
    }

    UAttributeSet* UAbilitySystemComponent::FindAttributeSetFor(const FGameplayAttribute& Attribute) const {
        if (!Attribute.IsValid()) return nullptr;
        for (auto& Set : mAttributeSets) {
            if (Set->IsA(Attribute.GetAttributeSetClass())) return Set.get();
        }
        return nullptr;
    }

    float UAbilitySystemComponent::GetNumericAttribute(const FGameplayAttribute& Attribute) const {
        auto* Set = FindAttributeSetFor(Attribute);
        return Set ? Attribute.GetGameplayAttributeData(*Set)->GetCurrentValue() : 0;
    }

    bool UAbilitySystemComponent::HasActiveModifierFor(const FGameplayAttribute& Attribute) const {
        for (const auto& Effect : mActiveEffects) {
            if (Effect.bPendingRemove || !Effect.Spec.Def) continue;
            for (const auto& Mod : Effect.Spec.Def->Modifiers) {
                if (Mod.Attribute == Attribute) return true;
            }
        }
        return false;
    }

    float UAbilitySystemComponent::GetNumericAttributeBase(const FGameplayAttribute& Attribute) const {
        auto* Set = FindAttributeSetFor(Attribute);
        return Set ? Attribute.GetGameplayAttributeData(*Set)->GetBaseValue() : 0;
    }

    void UAbilitySystemComponent::SetNumericAttributeBase(const FGameplayAttribute& Attribute, float Value) {
        auto* Set = FindAttributeSetFor(Attribute);
        if (!Set || !IsPlaying() || !std::isfinite(Value)) return;
        UWorld::FDispatchScope Scope{GetWorld()};
        Set->PreAttributeBaseChange(Attribute, Value);
        if (!IsPlaying() || !std::isfinite(Value)) return;
        auto* Data = Attribute.GetGameplayAttributeData(*Set);
        const float Old = Data->GetBaseValue();
        Data->SetBaseValue(Value);
        if (Old != Value) Set->PostAttributeBaseChange(Attribute, Old, Value);
        if (IsPlaying()) RecalculateAttribute(Attribute);
    }

    void UAbilitySystemComponent::SetCurrentValueAndNotify(const FGameplayAttribute& Attribute, float Value) {
        auto* Set = FindAttributeSetFor(Attribute);
        if (!Set || !IsPlaying()) return;
        Set->PreAttributeChange(Attribute, Value);
        if (!IsPlaying() || !std::isfinite(Value)) return;
        auto* Data = Attribute.GetGameplayAttributeData(*Set);
        const float Old = Data->GetCurrentValue();
        if (Old == Value) return;
        Data->SetCurrentValue(Value);
        Set->PostAttributeChange(Attribute, Old, Value);
        if (auto It = mAttributeChangeDelegates.find(Attribute); IsPlaying() && It != mAttributeChangeDelegates.end()) {
            It->second->Broadcast(Attribute, Old, Value);
        }
    }

    FOnAttributeChanged& UAbilitySystemComponent::GetGameplayAttributeValueChangeDelegate(const FGameplayAttribute& Attribute) {
        auto& Delegate = mAttributeChangeDelegates[Attribute];
        if (!Delegate) Delegate = std::make_unique<FOnAttributeChanged>();
        return *Delegate;
    }

    void UAbilitySystemComponent::AddLooseGameplayTag(const FGameplayTag& Tag) {
        if (!IsPlaying() || !Tag.IsValid()) return;
        UWorld::FDispatchScope Scope{GetWorld()};
        ++mLooseCounts[Tag];
        mTags.UpdateTagCount(Tag, 1);
    }

    void UAbilitySystemComponent::RemoveLooseGameplayTag(const FGameplayTag& Tag) {
        auto It = mLooseCounts.find(Tag);
        if (!IsPlaying() || It == mLooseCounts.end()) return;
        UWorld::FDispatchScope Scope{GetWorld()};
        if (--It->second == 0) mLooseCounts.erase(It);
        mTags.UpdateTagCount(Tag, -1);
    }

    FOnGameplayTagCountChanged& UAbilitySystemComponent::RegisterGameplayTagEvent(
        const FGameplayTag& Tag, EGameplayTagEventType Type) {
        return mTags.RegisterGameplayTagEvent(Tag, Type);
    }
}
