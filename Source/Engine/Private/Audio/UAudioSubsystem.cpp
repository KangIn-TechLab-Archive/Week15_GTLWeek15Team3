#include "Engine/Audio/UAudioSubsystem.h"
#include "Asset/FAssetManager.h"
#include "Core/FilePath.h"
#include "Core/Log/Log.h"
#include "Engine/UWorld.h"
#include "Audio/FPreloadedWaveBank.h"
#include <algorithm>
#include <cmath>
#include <mciapi.h>
#include <string_view>

#pragma comment(lib, "winmm.lib")

namespace Engine {
    namespace {
        DEFINE_LOG_CATEGORY_STATIC(LogAudio, Log, All);

        std::wstring Alias(FSoundHandle Handle) {
            return L"macaw_sfx_" + std::to_wstring(Handle.mId);
        }

        unsigned long Send(const std::wstring& Command) {
            return mciSendStringW(Command.c_str(), nullptr, 0, nullptr);
        }

        bool Playing(FSoundHandle Handle) {
            wchar_t Mode[32]{};
            return mciSendStringW((L"status " + Alias(Handle) + L" mode").c_str(), Mode, 32, nullptr) == 0 &&
                std::wstring_view(Mode) == L"playing";
        }

        void Close(FSoundHandle Handle) {
            const auto Name = Alias(Handle);
            Send(L"stop " + Name);
            Send(L"close " + Name);
        }
    }

    UAudioSubsystem::UAudioSubsystem() = default;
    UAudioSubsystem::~UAudioSubsystem() = default;

    bool UAudioSubsystem::PreloadSound(const Core::FString& ContentPath) {
        const auto* World = GetWorld();
        const auto* Assets = World ? World->GetAssets() : nullptr;
        if (!Assets || ContentPath.empty()) {
            return false;
        }
        if (!mWaveBank) {
            mWaveBank = std::make_unique<FPreloadedWaveBank>();
            mSounds.reserve(MaxConcurrentSounds);
        }
        return mWaveBank->Preload(ContentPath, *Assets);
    }

    FSoundHandle UAudioSubsystem::PlaySound(const Core::FString& ContentPath, float Volume, bool bLoop) {
        if (!std::isfinite(Volume) || ContentPath.empty() ||
            ContentPath.find_first_of("\"\n\r") != Core::FString::npos || ContentPath.find('\0') != Core::FString::npos) {
            MACAW_LOG(LogAudio, Warning, "Invalid sound request: {}", ContentPath);
            return {};
        }
        const auto* Wave = mWaveBank ? mWaveBank->Find(ContentPath) : nullptr;
        if (Wave && Wave->Samples.empty()) {
            return {};
        }
        FSoundHandle Evict;
        if (GetActiveSoundCount() >= MaxConcurrentSounds) {
            // 준비된 소리의 공격 프레임에서 MCI 채널을 동기 종료하지 않도록 대여 가능한 가장 오래된 단발 채널 선택
            const auto Oldest = std::ranges::find_if(mSounds, [Wave](const FSound& Sound) {
                return !Sound.bLoop && (!Wave || Sound.WaveVoice);
            });
            if (Oldest == mSounds.end()) {
                return {};
            }
            Evict = Oldest->Handle;
        }
        // Game thread only. MCI aliases share one process-wide namespace across PIE worlds.
        static Uint64 LastId{};
        const FSoundHandle Handle{++LastId};
        if (Wave) {
            auto* Voice = mWaveBank->Play(*Wave, std::clamp(Volume, 0.0f, 1.0f), bLoop);
            if (!Voice) {
                return {};
            }
            // 교체할 채널 확보가 먼저. 믹서가 아직 반납 중이라 새 요청을 거절할 때는 기존 효과음 유지
            if (Evict.IsValid()) {
                StopSound(Evict);
            }
            mSounds.push_back({Handle, bLoop, Voice});
            return Handle;
        }

        const auto* World = GetWorld();
        const auto* Assets = World ? World->GetAssets() : nullptr;
        if (!Assets) {
            return {};
        }
        Core::FString Error;
        std::filesystem::path Path;
        try {
            Path = Assets->ResolvePath(Core::FilePath::FromUtf8(ContentPath), Error);
        } catch (const std::system_error& Exception) {
            Error = Exception.what();
        }
        std::error_code Code;
        if (Path.empty() || !std::filesystem::is_regular_file(Path, Code)) {
            MACAW_LOG(LogAudio, Warning, "Cannot find sound '{}'. {}", ContentPath, Error);
            return {};
        }

        const auto Name = Alias(Handle);
        const auto Level = static_cast<int>(std::clamp(Volume, 0.f, 1.f) * 1000.f);
        auto Result = Send(L"open \"" + Path.wstring() + L"\" type mpegvideo alias " + Name);
        if (!Result) Result = Send(L"setaudio " + Name + L" volume to " + std::to_wstring(Level));
        if (!Result) {
            if (Evict.IsValid()) StopSound(Evict);
            Result = Send(L"play " + Name + (bLoop ? L" repeat" : L""));
        }
        if (Result) {
            Send(L"close " + Name);
            MACAW_LOG(LogAudio, Warning, "Could not play sound '{}' (MCI error {}).", ContentPath, Result);
            return {};
        }
        mSounds.push_back({Handle, bLoop});
        return Handle;
    }

    bool UAudioSubsystem::StopSound(FSoundHandle Handle) {
        const auto Found = std::ranges::find(mSounds, Handle, &FSound::Handle);
        if (Found == mSounds.end()) {
            return false;
        }
        Found->Stop();
        mSounds.erase(Found);
        return true;
    }

    bool UAudioSubsystem::IsPlaying(FSoundHandle Handle) const {
        const auto Found = std::ranges::find(mSounds, Handle, &FSound::Handle);
        return Found != mSounds.end() && Found->IsPlaying();
    }

    bool UAudioSubsystem::FSound::IsPlaying() const {
        return WaveVoice ? WaveVoice->IsPlaying() : Playing(Handle);
    }

    void UAudioSubsystem::FSound::Stop() const {
        if (WaveVoice) {
            WaveVoice->Release();
        } else {
            Close(Handle);
        }
    }

    void UAudioSubsystem::Tick(float) {
        std::erase_if(mSounds, [](const FSound& Sound) {
            if (Sound.bLoop || Sound.IsPlaying()) {
                return false;
            }
            Sound.Stop();
            return true;
        });
    }

    void UAudioSubsystem::Deinitialize() {
        StopAllSounds();
        mWaveBank.reset();
    }

    void UAudioSubsystem::StopAllSounds() {
        for (const auto& Sound : mSounds) {
            Sound.Stop();
        }
        mSounds.clear();
    }
}
