#ifdef _DEBUG

#include "Asset/FAssetManager.h"
#include "Engine/ATestCharacter.h"
#include "Engine/AbilitySystem/Examples/GE_Demo.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/UGameplayCueManager.h"
#include "Engine/Audio/UAudioSubsystem.h"
#include "Engine/FWorldContext.h"
#include "Engine/Particles/ParticleAssets.h"
#include "Engine/UWorld.h"
#include <chrono>
#include <cstdio>
#include <thread>

struct HWND__;
extern "C" __declspec(dllimport) unsigned long __stdcall mciSendStringW(const wchar_t*, wchar_t*, unsigned int, HWND__*);

#define AUDIO_CHECK(Expr) do { if (!(Expr)) { std::printf("[GAS] audio FAIL %d: %s\n", __LINE__, #Expr); return false; } } while (false)

namespace Engine {
    namespace {
        constexpr auto Clip = "Audio/HitSlash.wav";
        using Clock = std::chrono::steady_clock;

        std::wstring Mode(const std::wstring& Name) {
            wchar_t Buffer[32]{};
            if (mciSendStringW((L"status " + Name + L" mode").c_str(), Buffer, 32, nullptr)) return {};
            return Buffer;
        }

        bool Command(const std::wstring& Text) {
            const auto Error = mciSendStringW(Text.c_str(), nullptr, 0, nullptr);
            if (Error) std::printf("[GAS] MCI error %lu\n", Error);
            return !Error;
        }

        // Use the same alias as Lua, inside the isolated console runner. Never replace existing music.
        struct FTestMusic {
            bool bOpened{};
            bool Start(const std::filesystem::path& Path) {
                if (!Mode(L"macaw_bgm").empty()) return false;
                bOpened = Command(L"open \"" + Path.wstring() + L"\" type mpegvideo alias macaw_bgm");
                return bOpened && Command(L"setaudio macaw_bgm volume to 0") && Command(L"play macaw_bgm repeat");
            }
            ~FTestMusic() {
                if (bOpened) Command(L"close macaw_bgm");
            }
        };

        bool CheckConcurrentPlayback(Asset::FAssetManager& Assets, UAudioSubsystem& Audio, UAbilitySystemComponent& ASC,
                                     UGameplayCueManager& Cues) {
            Core::FString Error;
            FTestMusic Music;
            AUDIO_CHECK(Music.Start(Assets.ResolvePath(Clip, Error)));
            const auto Start = Clock::now();
            const auto First = Audio.PlaySound(Clip, 0.f, true);
            const auto Latency = std::chrono::duration<double, std::milli>(Clock::now() - Start).count();
            const auto Second = Audio.PlaySound(Clip, 0.f, true);
            AUDIO_CHECK(Audio.IsPlaying(First) && Audio.IsPlaying(Second) && First != Second);
            const auto Spec = ASC.MakeOutgoingSpec(GE_Demo_Stun::StaticClass());
            const auto StunA = ASC.ApplyGameplayEffectSpecToSelf(Spec);
            const auto StunB = ASC.ApplyGameplayEffectSpecToSelf(Spec);
            AUDIO_CHECK(StunA.IsValid() && StunB.IsValid() && Cues.GetActiveLoopCount() == 2);
            AUDIO_CHECK(ASC.RemoveActiveGameplayEffect(StunA) && Cues.GetActiveLoopCount() == 1);
            AUDIO_CHECK(Audio.StopSound(First) && !Audio.StopSound(First));
            const auto Count = Audio.GetActiveSoundCount();
            AUDIO_CHECK(!Audio.PlaySound("Audio/GAS_Test_Missing.wav").IsValid());
            AUDIO_CHECK(Audio.GetActiveSoundCount() == Count && Audio.IsPlaying(Second));
            AUDIO_CHECK(Mode(L"macaw_bgm") == L"playing" && ASC.RemoveActiveGameplayEffect(StunB));
            AUDIO_CHECK(Audio.StopSound(Second) && Cues.GetActiveLoopCount() == 0);
            std::printf("[GAS] T9 MCI PASS stun cues 2->1, SFX loops 2->1, BGM playing, missing file rejected. PlaySound call %.2f ms\n", Latency);
            return true;
        }
    }

    bool RunGASAudioChecks() {
        Asset::FAssetManager Assets{"Templates/ThirdPerson/Content"};
        AUDIO_CHECK(RegisterParticleAssetTypes(Assets));
        FWorldContext Context{EWorldType::PIE};
        auto* World = Context.GetWorld();
        AUDIO_CHECK(World);
        World->SetAssets(&Assets);
        auto* Target = World->SpawnActor(ATestCharacter::StaticClass());
        AUDIO_CHECK(Target && World->BeginPlay());
        auto* ASC = UAbilitySystemComponent::Find(Target);
        auto* Cues = World->GetSubsystem<UGameplayCueManager>();
        auto* Audio = World->GetSubsystem<UAudioSubsystem>();
        AUDIO_CHECK(ASC && Cues && Audio && CheckConcurrentPlayback(Assets, *Audio, *ASC, *Cues));

        // MCI completion follows wall time, not simulated world time.
        const auto OneShot = Audio->PlaySound(Clip, 0.f);
        AUDIO_CHECK(OneShot.IsValid());
        const auto Deadline = Clock::now() + std::chrono::seconds(3);
        while (Audio->GetActiveSoundCount() && Clock::now() < Deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            World->Tick(Core::FTime::FromBase(.02f));
        }
        AUDIO_CHECK(Audio->GetActiveSoundCount() == 0 && !Audio->StopSound(OneShot));

        Core::TArray<FSoundHandle> Loops;
        for (int I = 0; I < 14; ++I) Loops.push_back(Audio->PlaySound(Clip, 0.f, true));
        const auto Oldest = Audio->PlaySound(Clip, 0.f);
        const auto Newer = Audio->PlaySound(Clip, 0.f);
        AUDIO_CHECK(Oldest.IsValid() && Newer.IsValid() && Audio->GetActiveSoundCount() == 16);
        Loops.push_back(Audio->PlaySound(Clip, 0.f, true));
        AUDIO_CHECK(!Audio->StopSound(Oldest) && Audio->StopSound(Newer));
        Loops.push_back(Audio->PlaySound(Clip, 0.f, true));
        AUDIO_CHECK(Audio->GetActiveSoundCount() == 16 && !Audio->PlaySound(Clip, 0.f).IsValid());
        for (auto Handle : Loops) AUDIO_CHECK(Audio->IsPlaying(Handle));
        World->Shutdown();
        for (auto Handle : Loops) AUDIO_CHECK(Mode(L"macaw_sfx_" + std::to_wstring(Handle.mId)).empty());
        std::puts("[GAS] T9 MCI PASS one-shot reclaimed, oldest evicted, 16 loops protected, aliases after Shutdown=0");
        return true;
    }
}
#endif
