#pragma once

#include "Engine/Subsystem/UWorldSubsystem.h"

struct IXAudio2;
struct IXAudio2MasteringVoice;
struct IXAudio2SourceVoice;
#include "UAudioSubsystem.generated.h"

namespace Engine {
    struct FSoundHandle {
        Uint64 mId{};
        bool IsValid() const { return mId != 0; }
        bool operator==(const FSoundHandle&) const = default;
    };

    // Owns this world's sound effects. Lua owns the music channel.
    UCLASS()
    class UAudioSubsystem final : public Engine::UWorldSubsystem {
        GENERATED_BODY()
    public:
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
            IXAudio2SourceVoice* Voice = nullptr;
            Core::TArray<Uint8> Wave;
            Uint32 SampleRate = 0;
            Uint32 StartMilliseconds = 0;
        };
        bool OpenNativeVoice(FSound& Sound, float Volume);
        static bool Playing(const FSound& Sound);
        static void Close(const FSound& Sound);
        IXAudio2* mNativeAudio = nullptr;
        IXAudio2MasteringVoice* mMasterVoice = nullptr;
        // In insertion order so overflow can evict the oldest one-shot.
        Core::TArray<FSound> mSounds;
    };
}
