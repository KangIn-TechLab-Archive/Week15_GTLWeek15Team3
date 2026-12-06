#pragma once

#include "Engine/Subsystem/UWorldSubsystem.h"
#include <memory>
#include "UAudioSubsystem.generated.h"

struct IXAudio2;
struct IXAudio2MasteringVoice;
struct IXAudio2SourceVoice;

namespace Engine {
    class FPreloadedWaveBank;
    struct FWavePlaybackVoice;

    struct FSoundHandle {
        Uint64 mId{};
        bool IsValid() const { return mId != 0; }
        bool operator==(const FSoundHandle&) const = default;
    };

    // 월드별 효과음 핸들과 동시 재생 수 관리. 원본 WAV 사전 로드와 사운드 에셋 미리보기 지원
    UCLASS()
    class UAudioSubsystem final : public Engine::UWorldSubsystem {
        GENERATED_BODY()
    public:
        UAudioSubsystem();
        ~UAudioSubsystem() override;
        bool PreloadSound(const Core::FString& ContentPath);
        FSoundHandle PlaySound(const Core::FString& ContentPath, float Volume = 1.f, bool bLoop = false, Uint32 StartMilliseconds = 0);
        Uint32 GetSoundPositionMilliseconds(FSoundHandle Handle) const;
        void SetSoundVolume(FSoundHandle Handle, float Volume);
        bool StopSound(FSoundHandle Handle);
        void StopAllSounds();
        bool IsPlaying(FSoundHandle Handle) const;
        // Open voices, including finished one-shots awaiting the next Tick.
        Int32 GetActiveSoundCount() const { return static_cast<Int32>(mSounds.size()); }
        void Tick(float DeltaTime) override;
        void Deinitialize() override;

    private:
        struct FSound {
            FSoundHandle Handle;
            bool bLoop;
            FWavePlaybackVoice* WaveVoice{};
            // 사운드 에셋의 전용 채널과 재생이 끝날 때까지 참조되는 PCM 버퍼
            IXAudio2SourceVoice* NativeVoice{};
            Core::TArray<Uint8> NativeWave;
            Uint32 SampleRate{};
            Uint32 StartMilliseconds{};
            bool IsPlaying() const;
            void Stop() const;
        };
        bool OpenNativeVoice(FSound& Sound, float Volume);
        // In insertion order so overflow can evict the oldest one-shot.
        Core::TArray<FSound> mSounds;
        std::unique_ptr<FPreloadedWaveBank> mWaveBank;
        IXAudio2* mNativeAudio{};
        IXAudio2MasteringVoice* mMasterVoice{};
    };
}
