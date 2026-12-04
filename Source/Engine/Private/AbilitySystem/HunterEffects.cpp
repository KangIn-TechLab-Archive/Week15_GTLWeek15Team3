#include "Engine/AbilitySystem/HunterEffects.h"

#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/UGameplayCueManager.h"
#include "Engine/Audio/UAudioSubsystem.h"
#include "Engine/HunterPose.h"
#include "Engine/UWorld.h"
#include "Core/Log/Log.h"

#include <algorithm>
#include <cmath>

namespace Engine {
    namespace {
        DEFINE_LOG_CATEGORY_STATIC(LogHunterCue, Log, All);
        DEFINE_GAMEPLAY_TAG(SpiritDelta, "Data.Hunter.Spirit");
        DEFINE_GAMEPLAY_TAG(SpiritLevelDelta, "Data.Hunter.SpiritLevel");
        DEFINE_GAMEPLAY_TAG(SwingTag, "GameplayCue.Hunter.Swing");
        DEFINE_GAMEPLAY_TAG(SpiritSwingTag, "GameplayCue.Hunter.SpiritSwing");
        DEFINE_GAMEPLAY_TAG(SheatheTag, "GameplayCue.Hunter.Sheathe");
        DEFINE_GAMEPLAY_TAG(ContactTag, "GameplayCue.Hunter.Contact");
        DEFINE_GAMEPLAY_TAG(CounterTag, "GameplayCue.Hunter.Counter");
        DEFINE_GAMEPLAY_TAG(GlintTag, "GameplayCue.Hunter.Glint");
    }

    void UHunterAttributeSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& Value) const {
        if (Attribute == GetSpiritAttribute()) Value = std::clamp(Value, 0.f, 100.f);
        if (Attribute == GetSpiritLevelAttribute()) Value = std::round(std::clamp(Value, 0.f, 3.f));
    }

    void UHunterAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& Value) {
        PreAttributeBaseChange(Attribute, Value);
    }

    GE_HunterSpirit::GE_HunterSpirit() {
        Modifiers.push_back({UHunterAttributeSet::GetSpiritAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::SetByCaller(SpiritDelta)});
        Modifiers.push_back({UHunterAttributeSet::GetSpiritLevelAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::SetByCaller(SpiritLevelDelta)});
    }

    GC_HunterSwing::GC_HunterSwing() {
        GameplayCueTag = SwingTag;
        BurstEffects.SoundPath = FHunterPose::AssetFolder() + "701037100.wav";
    }

    GC_HunterSpiritSwing::GC_HunterSpiritSwing() {
        GameplayCueTag = SpiritSwingTag;
        BurstEffects.SoundPath = FHunterPose::AssetFolder() + "428524109.wav";
    }

    GC_HunterSheathe::GC_HunterSheathe() {
        GameplayCueTag = SheatheTag;
        BurstEffects.SoundPath = FHunterPose::AssetFolder() + "428658826.wav";
    }

    GC_HunterContact::GC_HunterContact() {
        GameplayCueTag = ContactTag;
        BurstEffects.SoundPath = FHunterPose::AssetFolder() + "121212951.wav";
        BurstEffects.ParticleTemplatePath = FHunterPose::AssetFolder() + "P_Contact.masset";
    }

    GC_HunterCounter::GC_HunterCounter() {
        GameplayCueTag = CounterTag;
        BurstEffects.ParticleTemplatePath = FHunterPose::AssetFolder() + "P_Counter.masset";
    }

    GC_HunterGlint::GC_HunterGlint() {
        GameplayCueTag = GlintTag;
        BurstEffects.ParticleTemplatePath = FHunterPose::AssetFolder() + "P_Glint.masset";
    }

    namespace HunterEffects {
        bool Init(UAbilitySystemComponent& ASC) {
            auto* Manager = ASC.GetWorld()->GetSubsystem<UGameplayCueManager>();
            if (!Manager) return false;
            Manager->RegisterBurst(GC_HunterSwing::StaticClass());
            Manager->RegisterBurst(GC_HunterSpiritSwing::StaticClass());
            Manager->RegisterBurst(GC_HunterSheathe::StaticClass());
            Manager->RegisterBurst(GC_HunterContact::StaticClass());
            Manager->RegisterBurst(GC_HunterCounter::StaticClass());
            Manager->RegisterBurst(GC_HunterGlint::StaticClass());
            return ASC.InitAttributeSet<UHunterAttributeSet>() != nullptr;
        }

        float Spirit(const UAbilitySystemComponent& ASC) {
            return ASC.GetNumericAttribute(UHunterAttributeSet::GetSpiritAttribute());
        }

        int Level(const UAbilitySystemComponent& ASC) {
            return static_cast<int>(ASC.GetNumericAttribute(UHunterAttributeSet::GetSpiritLevelAttribute()));
        }

        void Change(UAbilitySystemComponent& ASC, float GaugeDelta, int LevelDelta) {
            if (GaugeDelta == 0.f && LevelDelta == 0) return;
            auto Spec = ASC.MakeOutgoingSpec(GE_HunterSpirit::StaticClass());
            Spec.SetSetByCallerMagnitude(SpiritDelta, GaugeDelta);
            Spec.SetSetByCallerMagnitude(SpiritLevelDelta, static_cast<float>(LevelDelta));
            ASC.ApplyGameplayEffectSpecToSelf(Spec);
        }

        void Cue(UAbilitySystemComponent& ASC, const Core::FString& Event, FVector Position) {
            static const bool Trace = [] {
                size_t Length{};
                return getenv_s(&Length, nullptr, 0, "MACAW_REPLAY") == 0 && Length > 1;
            }();
            auto* World = Trace ? ASC.GetWorld() : nullptr;
            auto* Manager = World ? World->GetSubsystem<UGameplayCueManager>() : nullptr;
            auto* Audio = World ? World->GetSubsystem<UAudioSubsystem>() : nullptr;
            const auto Before = Manager ? Manager->GetBurstParticleCount() : 0;
            const auto Voices = Audio ? Audio->GetActiveSoundCount() : 0;
            FGameplayCueParameters Params;
            Params.Location = Position;
            Params.bHasLocation = true;
            // Match only known Hunter events. The caller gates Contact and Counter on combat results.
            if (Event == "Hunter.Swing") ASC.ExecuteGameplayCue(SwingTag, Params);
            else if (Event == "Hunter.SpiritSwing") ASC.ExecuteGameplayCue(SpiritSwingTag, Params);
            else if (Event == "Hunter.Sheathe") ASC.ExecuteGameplayCue(SheatheTag, Params);
            else if (Event == "Hunter.Contact") ASC.ExecuteGameplayCue(ContactTag, Params);
            else if (Event == "Hunter.Counter") ASC.ExecuteGameplayCue(CounterTag, Params);
            else if (Event == "Hunter.Glint") ASC.ExecuteGameplayCue(GlintTag, Params);
            else return;
            if (Manager && Audio)
                MACAW_LOG(LogHunterCue, Log, "f={} {} burst={} voices={}->{} loops={}",
                    std::lround(World->GetTimeSeconds() * 60.f), Event,
                    Manager->GetBurstParticleCount() - Before, Voices,
                    Audio->GetActiveSoundCount(), Manager->GetActiveLoopCount());
        }
    }
}
