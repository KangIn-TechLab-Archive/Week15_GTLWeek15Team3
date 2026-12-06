#include "Engine/Audio/UAudioSubsystem.h"
#include "Asset/FAssetManager.h"
#include "Core/FilePath.h"
#include <cstring>
#include <xaudio2.h>
#ifdef PlaySound
#undef PlaySound
#endif
#pragma comment(lib, "xaudio2.lib")
#include "Core/Log/Log.h"
#include "Engine/UWorld.h"
#include <algorithm>
#include <cmath>
#include <string_view>

// Match FLuaBindings.cpp without importing Windows macros into Engine headers.
struct HWND__;
extern "C" __declspec(dllimport) unsigned long __stdcall mciSendStringW(const wchar_t*, wchar_t*, unsigned int, HWND__*);
#pragma comment(lib, "winmm.lib")

namespace Engine {
    namespace {
        DEFINE_LOG_CATEGORY_STATIC(LogAudio, Log, All);
        constexpr Int32 MaxSounds = 16;

        std::wstring Alias(FSoundHandle Handle) {
            return L"macaw_sfx_" + std::to_wstring(Handle.mId);
        }

        unsigned long Send(const std::wstring& Command) {
            return mciSendStringW(Command.c_str(), nullptr, 0, nullptr);
        }

        bool PlayingFile(FSoundHandle Handle) {
            wchar_t Mode[32]{};
            return mciSendStringW((L"status " + Alias(Handle) + L" mode").c_str(), Mode, 32, nullptr) == 0 &&
                std::wstring_view(Mode) == L"playing";
        }

    }

    bool UAudioSubsystem::OpenNativeVoice(FSound& Sound, float Volume) {
        WAVEFORMATEXTENSIBLE Format{};
        XAUDIO2_BUFFER Buffer{};
        for (std::size_t Offset = 12; Sound.Wave.size() - Offset >= 8;) {
            const Uint8* Header = Sound.Wave.data() + Offset;
            Uint32 Size = 0;
            std::memcpy(&Size, Header + 4, sizeof(Size));
            Offset += 8;
            if (!std::memcmp(Header, "fmt ", 4)) {
                if (Size < 16) return false;
                std::memcpy(&Format, Sound.Wave.data() + Offset, std::min<std::size_t>(Size, sizeof(Format)));
            } else if (!std::memcmp(Header, "data", 4)) {
                Buffer.pAudioData = Sound.Wave.data() + Offset;
                Buffer.AudioBytes = Size;
            }
            Offset += static_cast<std::size_t>(Size) + (Size & 1u);
        }

        WAVEFORMATEX& WaveFormat = Format.Format;
        if (!Buffer.pAudioData || !WaveFormat.nBlockAlign || !WaveFormat.nSamplesPerSec) return false;
        if (WaveFormat.wFormatTag == WAVE_FORMAT_EXTENSIBLE) {
            if (WaveFormat.cbSize != 22) return false;
        } else {
            WaveFormat.cbSize = 0;
        }
        const Uint64 StartFrame = Uint64{Sound.StartMilliseconds} * WaveFormat.nSamplesPerSec / 1000;
        if (StartFrame >= Buffer.AudioBytes / WaveFormat.nBlockAlign || Buffer.AudioBytes % WaveFormat.nBlockAlign) return false;
        const Uint64 Skip = StartFrame * WaveFormat.nBlockAlign;
        Buffer.pAudioData += static_cast<std::size_t>(Skip);
        Buffer.AudioBytes -= static_cast<Uint32>(Skip);
        Buffer.Flags = XAUDIO2_END_OF_STREAM;
        Buffer.LoopCount = Sound.bLoop ? XAUDIO2_LOOP_INFINITE : 0;

        if (mNativeAudio == nullptr) {
            if (FAILED(XAudio2Create(&mNativeAudio))) return false;
            if (FAILED(mNativeAudio->CreateMasteringVoice(&mMasterVoice))) {
                mNativeAudio->Release();
                mNativeAudio = nullptr;
                return false;
            }
        }

        if (FAILED(mNativeAudio->CreateSourceVoice(&Sound.Voice, &WaveFormat))) return false;
        if (FAILED(Sound.Voice->SetVolume(Volume)) || FAILED(Sound.Voice->SubmitSourceBuffer(&Buffer)) || FAILED(Sound.Voice->Start())) {
            Sound.Voice->DestroyVoice();
            Sound.Voice = nullptr;
            return false;
        }
        Sound.SampleRate = WaveFormat.nSamplesPerSec;
        return true;
    }

    bool UAudioSubsystem::Playing(const FSound& Sound) {
        if (!Sound.Voice) return PlayingFile(Sound.Handle);
        XAUDIO2_VOICE_STATE State{};
        Sound.Voice->GetState(&State, XAUDIO2_VOICE_NOSAMPLESPLAYED);
        return State.BuffersQueued != 0;
    }

    void UAudioSubsystem::Close(const FSound& Sound) {
        if (Sound.Voice) {
            Sound.Voice->DestroyVoice();
            return;
        }
        const std::wstring Name = Alias(Sound.Handle);
        Send(L"stop " + Name);
        Send(L"close " + Name);
    }

    FSoundHandle UAudioSubsystem::PlaySound(const Core::FString& ContentPath, float Volume, bool bLoop, Uint32 StartMilliseconds) {
        const auto* World = GetWorld();
        const auto* Assets = World ? World->GetAssets() : nullptr;
        if (!Assets || !std::isfinite(Volume) || ContentPath.empty() ||
            ContentPath.find_first_of("\"\n\r") != Core::FString::npos || ContentPath.find('\0') != Core::FString::npos) {
            MACAW_LOG(LogAudio, Warning, "Invalid sound request: {}", ContentPath);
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

        FSoundHandle Evict;
        if (GetActiveSoundCount() >= MaxSounds) {
            const auto Oldest = std::ranges::find(mSounds, false, &FSound::bLoop);
            if (Oldest == mSounds.end()) {
                MACAW_LOG(LogAudio, Warning, "All {} sound slots are occupied by loops.", MaxSounds);
                return {};
            }
            Evict = Oldest->Handle;
        }
        // Game thread only. MCI aliases share one process-wide namespace across PIE worlds.
        static Uint64 LastId{};
        const FSoundHandle Handle{++LastId};
        FSound Sound{Handle, bLoop};
        Volume = std::clamp(Volume, 0.f, 1.f);
        if (Core::FilePath::ToLowerExtension(Path) == L".masset") {
            double Duration = 0.0;
            Sound.StartMilliseconds = StartMilliseconds;
            if (!Assets->LoadSound(Core::FilePath::FromUtf8(ContentPath), Sound.Wave, Duration, Error) || !OpenNativeVoice(Sound, Volume)) {
                MACAW_LOG(LogAudio, Warning, "Could not play sound asset '{}': {}", ContentPath, Error);
                return {};
            }
        } else {
            const std::wstring Name = Alias(Handle);
            const Int32 Level = static_cast<Int32>(Volume * 1000.f);
            unsigned long Result = Send(L"open \"" + Path.wstring() + L"\" type mpegvideo alias " + Name);
            if (!Result) Result = Send(L"setaudio " + Name + L" volume to " + std::to_wstring(Level));
            if (!Result) {
                if (Evict.IsValid()) {
                    StopSound(Evict);
                    Evict = {};
                }
                Result = Send(L"play " + Name + (bLoop ? L" repeat" : L""));
            }
            if (Result) {
                Close(Sound);
                MACAW_LOG(LogAudio, Warning, "Could not play sound '{}' (MCI error {}).", ContentPath, Result);
                return {};
            }
        }

        if (Evict.IsValid()) StopSound(Evict);
        mSounds.push_back(std::move(Sound));
        return Handle;
    }

    bool UAudioSubsystem::StopSound(FSoundHandle Handle) {
        const auto Found = std::ranges::find(mSounds, Handle, &FSound::Handle);
        if (Found == mSounds.end()) return false;
        Close(*Found);
        mSounds.erase(Found);
        return true;
    }

    Uint32 UAudioSubsystem::GetSoundPositionMilliseconds(FSoundHandle Handle) const {
        const auto Found = std::ranges::find(mSounds, Handle, &FSound::Handle);
        if (Found == mSounds.end() || !Found->Voice) return 0;
        XAUDIO2_VOICE_STATE State{};
        Found->Voice->GetState(&State);
        return Found->StartMilliseconds + static_cast<Uint32>(State.SamplesPlayed * 1000 / Found->SampleRate);
    }

    void UAudioSubsystem::SetSoundVolume(FSoundHandle Handle, float Volume) {
        const auto Found = std::ranges::find(mSounds, Handle, &FSound::Handle);
        if (Found != mSounds.end() && Found->Voice && std::isfinite(Volume)) {
            Found->Voice->SetVolume(std::clamp(Volume, 0.f, 1.f));
        }
    }

    bool UAudioSubsystem::IsPlaying(FSoundHandle Handle) const {
        const auto Found = std::ranges::find(mSounds, Handle, &FSound::Handle);
        return Found != mSounds.end() && Playing(*Found);
    }

    void UAudioSubsystem::Tick(float) {
        std::erase_if(mSounds, [](const FSound& Sound) {
            if (Sound.bLoop || Playing(Sound)) return false;
            Close(Sound);
            return true;
        });
    }

    void UAudioSubsystem::Deinitialize() {
        StopAllSounds();
        if (mMasterVoice) mMasterVoice->DestroyVoice();
        if (mNativeAudio) mNativeAudio->Release();
        mMasterVoice = nullptr;
        mNativeAudio = nullptr;
    }

    void UAudioSubsystem::StopAllSounds() {
        for (FSound& Sound : mSounds) Close(Sound);
        mSounds.clear();
    }
}
