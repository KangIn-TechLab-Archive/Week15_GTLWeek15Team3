#include "Engine/UGameInstance.h"
#include <algorithm>
#include "Engine/UWorld.h"
#include "Engine/APlayerState.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/CharacterBase/UCharacterBaseAttributeSet.h"
#include "Engine/AbilitySystem/HunterEffects.h"
#include "Engine/AbilitySystem/GameplayTags.h"

namespace Engine {

	// Session-local data only. No world objects, subscriptions, or live GAS handles.
	struct FPlayerTravelData {
		struct FTimedEffect {
			const CoreUObject::UClass* Class;
			float Remaining, Level;
			Int32 Stacks;
			decltype(FGameplayEffectSpec::SetByCallerMagnitudes) Values;
		};
		float Health{}, MaxHealth{}, Spirit{}, SpiritLevel{}, Stamina{}, MaxStamina{};
		float FlaskCharges{}, MaxFlaskCharges{};
		FHunterLoadout Loadout;
		bool Dead{}, CharacterDead{};
		Core::TArray<FTimedEffect> TimedEffects;
	};

	bool UGameInstance::CapturePlayerState(const APlayerState& Source) {
		auto* ASC = Source.GetAbilitySystemComponent();
		if (!ASC || !ASC->IsPlaying() || !ASC->GetAttributeSet<UHunterAttributeSet>()) return false;
		auto Data = std::make_unique<FPlayerTravelData>();
		Data->Loadout = ASC->GetAttributeSet<UHunterAttributeSet>()->Loadout;
		Data->MaxHealth = ASC->GetNumericAttributeBase(UCharacterBaseAttributeSet::GetMaxHealthAttribute());
		Data->Health = ASC->GetNumericAttributeBase(UCharacterBaseAttributeSet::GetHealthAttribute());
		Data->MaxStamina = ASC->GetNumericAttributeBase(UHunterAttributeSet::GetMaxStaminaAttribute());
		Data->Stamina = ASC->GetNumericAttributeBase(UHunterAttributeSet::GetStaminaAttribute());
		Data->Spirit = ASC->GetNumericAttributeBase(UHunterAttributeSet::GetSpiritAttribute());
		Data->SpiritLevel = ASC->GetNumericAttributeBase(UHunterAttributeSet::GetSpiritLevelAttribute());
		Data->FlaskCharges = ASC->GetNumericAttributeBase(UHunterAttributeSet::GetFlaskChargesAttribute());
		Data->MaxFlaskCharges = ASC->GetNumericAttributeBase(UHunterAttributeSet::GetMaxFlaskChargesAttribute());
		Data->Dead = ASC->HasMatchingGameplayTag(TAG_State_Dead);
		Data->CharacterDead = ASC->HasMatchingGameplayTag(TAG_Character_State_Dead);
		const float Now = Source.GetWorld()->GetTimeSeconds();
		for (const auto& Effect : ASC->mActiveEffects) {
			const auto& Spec = Effect.Spec;
			if ((!Effect.bAbilityCooldown && Spec.Def->GetClass() != GE_HunterStaminaRegenDelay::StaticClass()) || Effect.bPendingRemove || Effect.IsExpired(Now) ||
				Effect.Duration <= 0 || Spec.Def->Period > 0 ||
				Spec.Def != UGameplayEffect::GetDefault(Spec.Def->GetClass())) continue;
			Data->TimedEffects.push_back({Spec.Def->GetClass(), Effect.GetEndTime() - Now,
				Spec.Level, Effect.StackCount, Spec.SetByCallerMagnitudes});
		}
		mPlayerTravel = std::move(Data);
		return true;
	}

	bool UGameInstance::RestorePlayerState(APlayerState& Target) {
		auto* ASC = Target.GetAbilitySystemComponent();
		if (!mPlayerTravel || !ASC || !ASC->IsPlaying()) return false;
		// Automatic possession may already have installed the passive regen.
		for (const auto& Effect : ASC->mActiveEffects)
			if (Effect.Spec.Def->GetClass() != GE_HunterStaminaRegen::StaticClass()) return false;
		auto* Hunter = ASC->InitAttributeSet<UHunterAttributeSet>();
		auto* Stats = Hunter;
		if (!Stats || !Hunter) return false;

		UWorld::FDispatchScope Scope{Target.GetWorld()};
		UAbilitySystemComponent::FScopedEffectLock Lock{*ASC};
		auto Data = std::move(mPlayerTravel);
		// Restore before gameplay starts, without damage, death or cost callbacks.
		Stats->InitMaxHealth(Data->MaxHealth);
		Stats->InitHealth(std::clamp(Data->Health, 0.f, Data->MaxHealth));
		Hunter->InitMaxStamina(Data->MaxStamina);
		Hunter->InitStamina(std::clamp(Data->Stamina, 0.f, Data->MaxStamina));
		Hunter->InitSpirit(Data->Spirit);
		Hunter->InitSpiritLevel(Data->SpiritLevel);
		Hunter->InitMaxFlaskCharges(Data->MaxFlaskCharges);
		Hunter->InitFlaskCharges(std::clamp(Data->FlaskCharges, 0.f, Data->MaxFlaskCharges));
		Hunter->Loadout = Data->Loadout;
		// Restore the state with a fresh handle, without replaying Event.Death.
		if (Data->Dead && !Hunter->ApplyDeathState(*ASC)) return false;
		if (Data->CharacterDead) ASC->AddLooseGameplayTag(TAG_Character_State_Dead);
		const float Now = Target.GetWorld()->GetTimeSeconds();
		for (const auto& Saved : Data->TimedEffects) {
			auto Spec = ASC->MakeOutgoingSpec(Saved.Class, Saved.Level);
			Spec.SetByCallerMagnitudes = Saved.Values;
			const auto& Def = *Spec.Def;
			ASC->mActiveEffects.push_back({FActiveGameplayEffectHandle::New(), Spec, Now,
				Saved.Remaining, Now, Saved.Stacks, false, Saved.Class != GE_HunterStaminaRegenDelay::StaticClass()});
			ASC->mTags.UpdateTagCountDeferred(Def.GrantedTags, 1);
			ASC->mBlockedAbilityTags.UpdateTagCountDeferred(Def.BlockAbilityTags, 1);
			ASC->RecalculateModifiedAttributes(Def);
		}
		ASC->mTags.BroadcastPendingEvents();
		ASC->mBlockedAbilityTags.BroadcastPendingEvents();
		return true;
	}

	void UGameInstance::DiscardPlayerState() { mPlayerTravel.reset(); }

	UGameInstance::UGameInstance() = default;

	UGameInstance::~UGameInstance() {
		Shutdown();
	}

	void UGameInstance::Init() {
		if (mInitialized) {
			return;
		}

		mInitialized = true;
		mSubsystems.Initialize(*this, Engine::UGameInstanceSubsystem::StaticClass());
	}

	void UGameInstance::Shutdown() {
		DiscardPlayerState();
		if (!mInitialized) {
			return;
		}

		mSubsystems.Deinitialize();
		mCurrentWorld = nullptr;
		mInitialized = false;
	}

	void UGameInstance::Tick(float DeltaTime) {
		if (!mInitialized) {
			return;
		}

		mSubsystems.TickGameInstanceSubsystems(DeltaTime);
	}

	void UGameInstance::OnWorldChanged(Engine::UWorld* PreviousWorld, Engine::UWorld* NextWorld) {
		mCurrentWorld = NextWorld;

		if (!mInitialized) {
			return;
		}

		mSubsystems.NotifyWorldChanged(PreviousWorld, NextWorld);
	}

	Engine::UWorld* UGameInstance::GetWorld() const {
		return mCurrentWorld;
	}

	void UGameInstance::SetCurrentWorld(Engine::UWorld* World) {
		mCurrentWorld = World;
	}

	bool UGameInstance::IsInitialized() const {
		return mInitialized;
	}

	const Core::FString& UGameInstance::GetSelectedPlayerPawnClassName() const {
		return mSelectedPlayerPawnClassName;
	}

	bool UGameInstance::SetSelectedPlayerPawnClassName(const Core::FString& ClassName) {
		if (ClassName.find('\0') != Core::FString::npos) {
			return false;
		}

		mSelectedPlayerPawnClassName = ClassName;

		return true;
	}

	const Core::FString& UGameInstance::GetPlayerStartTagOverride() const {
		return mPlayerStartTagOverride;
	}

	bool UGameInstance::SetPlayerStartTagOverride(const Core::FString& Tag) {
		if (Tag.find('\0') != Core::FString::npos) {
			return false;
		}

		mPlayerStartTagOverride = Tag;

		return true;
	}

	const Core::FString& UGameInstance::GetLastLevelTransitionError() const {
		return mLastLevelTransitionError;
	}

	void UGameInstance::SetLastLevelTransitionError(const Core::FString& Error) {
		mLastLevelTransitionError = Error;
	}

	bool UGameInstance::SetSessionValue(const Core::FString& Key, const Core::FString& Value) {
		if (Key.empty() || Key.find('\0') != Core::FString::npos || Value.find('\0') != Core::FString::npos) {
			return false;
		}

		mSessionValues[Key] = Value;

		return true;
	}

	bool UGameInstance::TryGetSessionValue(const Core::FString& Key, Core::FString& OutValue) const {
		const Core::TMap<Core::FString, Core::FString>::const_iterator Found{mSessionValues.find(Key)};

		if (Found == mSessionValues.end()) {
			return false;
		}

		OutValue = Found->second;

		return true;
	}

	void UGameInstance::RemoveSessionValue(const Core::FString& Key) {
		mSessionValues.erase(Key);
	}

	void UGameInstance::ClearSessionValues() {
		mSessionValues.clear();
	}

}
