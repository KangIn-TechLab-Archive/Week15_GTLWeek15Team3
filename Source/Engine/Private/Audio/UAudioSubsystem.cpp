#include "Engine/Audio/UAudioSubsystem.h"
#include "Asset/FAssetManager.h"
#include "Core/FilePath.h"
#include "Core/Log/Log.h"
#include "Engine/UWorld.h"
#include "Audio/FPreloadedWaveBank.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <mciapi.h>
#include <string_view>

#ifdef PlaySound
#undef PlaySound
#endif
#pragma comment(lib, "xaudio2.lib")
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

    bool UAudioSubsystem::OpenNativeVoice(FSound& Sound, float Volume) {
        WAVEFORMATEXTENSIBLE Format{};
        XAUDIO2_BUFFER Buffer{};
        // LoadSound에서 청크 크기와 패딩을 검사한 RIFF에서 포맷과 샘플 구간 추출
        for (std::size_t Offset = 12; Sound.NativeWave.size() - Offset >= 8;) {
            const Uint8* Header = Sound.NativeWave.data() + Offset;
            Uint32 Size{};
            std::memcpy(&Size, Header + 4, sizeof(Size));
            Offset += 8;
            if (!std::memcmp(Header, "fmt ", 4)) {
                if (Size < 16) {
                    return false;
                }
                std::memcpy(&Format, Sound.NativeWave.data() + Offset, std::min<std::size_t>(Size, sizeof(Format)));
            } else if (!std::memcmp(Header, "data", 4)) {
                Buffer.pAudioData = Sound.NativeWave.data() + Offset;
                Buffer.AudioBytes = Size;
            }
            Offset += static_cast<std::size_t>(Size) + (Size & 1u);
        }

        WAVEFORMATEX& WaveFormat = Format.Format;
        if (!Buffer.pAudioData || !WaveFormat.nBlockAlign || !WaveFormat.nSamplesPerSec) {
            return false;
        }
        if (WaveFormat.wFormatTag == WAVE_FORMAT_EXTENSIBLE) {
            if (WaveFormat.cbSize != 22) {
                return false;
            }
        } else {
            WaveFormat.cbSize = 0;
        }

        // 미리보기 탐색 위치를 샘플 프레임에 맞춰 잘라낸 뒤 남은 구간 재생
        const Uint64 StartFrame = Uint64{Sound.StartMilliseconds} * WaveFormat.nSamplesPerSec / 1000;
        if (StartFrame >= Buffer.AudioBytes / WaveFormat.nBlockAlign || Buffer.AudioBytes % WaveFormat.nBlockAlign) {
            return false;
        }
        const Uint64 Skip = StartFrame * WaveFormat.nBlockAlign;
        Buffer.pAudioData += static_cast<std::size_t>(Skip);
        Buffer.AudioBytes -= static_cast<Uint32>(Skip);
        Buffer.Flags = XAUDIO2_END_OF_STREAM;
        Buffer.LoopCount = Sound.bLoop ? XAUDIO2_LOOP_INFINITE : 0;

        if (!mNativeAudio) {
            if (FAILED(XAudio2Create(&mNativeAudio))) {
                return false;
            }
            if (FAILED(mNativeAudio->CreateMasteringVoice(&mMasterVoice))) {
                mNativeAudio->Release();
                mNativeAudio = nullptr;
                return false;
            }
        }

        if (FAILED(mNativeAudio->CreateSourceVoice(&Sound.NativeVoice, &WaveFormat))) {
            return false;
        }
        if (FAILED(Sound.NativeVoice->SetVolume(Volume)) ||
            FAILED(Sound.NativeVoice->SubmitSourceBuffer(&Buffer)) || FAILED(Sound.NativeVoice->Start())) {
            Sound.NativeVoice->DestroyVoice();
            Sound.NativeVoice = nullptr;
            return false;
        }
        Sound.SampleRate = WaveFormat.nSamplesPerSec;
        return true;
    }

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

    FSoundHandle UAudioSubsystem::PlaySound(const Core::FString& ContentPath, float Volume, bool bLoop, Uint32 StartMilliseconds) {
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
            // 사전 로드한 소리는 같은 풀의 단발 채널만 교체. 공격 프레임에서 파일 재생과 전용 채널을 동기 종료하는 비용 방지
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
        Volume = std::clamp(Volume, 0.f, 1.f);
        if (Wave) {
            auto* Voice = mWaveBank->Play(*Wave, Volume, bLoop);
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

        FSound Sound{Handle, bLoop};
        if (Core::FilePath::ToLowerExtension(Path) == L".masset") {
            // 애니메이션 알림과 에디터 미리보기에서 사용하는 사운드 에셋 재생
            double Duration{};
            Sound.StartMilliseconds = StartMilliseconds;
            if (!Assets->LoadSound(Core::FilePath::FromUtf8(ContentPath), Sound.NativeWave, Duration, Error) || !OpenNativeVoice(Sound, Volume)) {
                MACAW_LOG(LogAudio, Warning, "Could not play sound asset '{}': {}", ContentPath, Error);
                return {};
            }
        } else {
            const auto Name = Alias(Handle);
            const auto Level = static_cast<int>(Volume * 1000.f);
            auto Result = Send(L"open \"" + Path.wstring() + L"\" type mpegvideo alias " + Name);
            if (!Result) {
                Result = Send(L"setaudio " + Name + L" volume to " + std::to_wstring(Level));
            }
            if (!Result) {
                if (Evict.IsValid()) {
                    StopSound(Evict);
                    Evict = {};
                }
                Result = Send(L"play " + Name + (bLoop ? L" repeat" : L""));
            }
            if (Result) {
                Send(L"close " + Name);
                MACAW_LOG(LogAudio, Warning, "Could not play sound '{}' (MCI error {}).", ContentPath, Result);
                return {};
            }
        }

        if (Evict.IsValid()) {
            StopSound(Evict);
        }
        mSounds.push_back(std::move(Sound));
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

    Uint32 UAudioSubsystem::GetSoundPositionMilliseconds(FSoundHandle Handle) const {
        const auto Found = std::ranges::find(mSounds, Handle, &FSound::Handle);
        if (Found == mSounds.end() || !Found->NativeVoice) {
            return 0;
        }
        XAUDIO2_VOICE_STATE State{};
        Found->NativeVoice->GetState(&State);
        return Found->StartMilliseconds + static_cast<Uint32>(State.SamplesPlayed * 1000 / Found->SampleRate);
    }

    void UAudioSubsystem::SetSoundVolume(FSoundHandle Handle, float Volume) {
        const auto Found = std::ranges::find(mSounds, Handle, &FSound::Handle);
        if (Found != mSounds.end() && Found->NativeVoice && std::isfinite(Volume)) {
            Found->NativeVoice->SetVolume(std::clamp(Volume, 0.f, 1.f));
        }
    }

    bool UAudioSubsystem::FSound::IsPlaying() const {
        if (WaveVoice) {
            return WaveVoice->IsPlaying();
        }
        if (NativeVoice) {
            XAUDIO2_VOICE_STATE State{};
            NativeVoice->GetState(&State, XAUDIO2_VOICE_NOSAMPLESPLAYED);
            return State.BuffersQueued != 0;
        }
        return Playing(Handle);
    }

    void UAudioSubsystem::FSound::Stop() const {
        if (WaveVoice) {
            WaveVoice->Release();
        } else if (NativeVoice) {
            NativeVoice->DestroyVoice();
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
        // 모든 소스 채널을 종료한 뒤 전용 믹서와 사전 로드 채널 풀 해제
        if (mMasterVoice) {
            mMasterVoice->DestroyVoice();
            mMasterVoice = nullptr;
        }
        if (mNativeAudio) {
            mNativeAudio->Release();
            mNativeAudio = nullptr;
        }
        mWaveBank.reset();
    }

    void UAudioSubsystem::StopAllSounds() {
        for (const auto& Sound : mSounds) {
            Sound.Stop();
        }
        mSounds.clear();
    }
}
