#pragma once

#include "Engine/Subsystem/UWorldSubsystem.h"
#include "UAudioSubsystem.generated.h"

namespace Engine {
    struct FSoundHandle {
        Uint64 mId{};
        bool IsValid() const { return mId != 0; }
        bool operator==(const FSoundHandle&) const = default;
    };

    // Owns this world's MCI sound effects only. Lua owns the music channel.
    UCLASS()
    class UAudioSubsystem final : public Engine::UWorldSubsystem {
        GENERATED_BODY()
    public:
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
        };
        // In insertion order so overflow can evict the oldest one-shot.
        Core::TArray<FSound> mSounds;
    };
}
