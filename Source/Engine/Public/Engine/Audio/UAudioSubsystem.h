#pragma once

#include "Engine/Subsystem/UWorldSubsystem.h"
#include <memory>
#include "UAudioSubsystem.generated.h"

namespace Engine {
    class FPreloadedWaveBank;
    struct FWavePlaybackVoice;

    struct FSoundHandle {
        Uint64 mId{};
        bool IsValid() const { return mId != 0; }
        bool operator==(const FSoundHandle&) const = default;
    };

    // 월드별 효과음 핸들·동시 재생 수 관리. 미리 준비한 WAV의 PCM과 재생 채널은 월드 수명에 귀속
    UCLASS()
    class UAudioSubsystem final : public Engine::UWorldSubsystem {
        GENERATED_BODY()
    public:
        UAudioSubsystem();
        ~UAudioSubsystem() override;
        bool PreloadSound(const Core::FString& ContentPath);
        FSoundHandle PlaySound(const Core::FString& ContentPath, float Volume = 1.f, bool bLoop = false);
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
            bool IsPlaying() const;
            void Stop() const;
        };
        // In insertion order so overflow can evict the oldest one-shot.
        Core::TArray<FSound> mSounds;
        std::unique_ptr<FPreloadedWaveBank> mWaveBank;
    };
}
