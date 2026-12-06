#include "Audio/FLoopingMusic.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <xaudio2.h>

#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "xaudio2.lib")

namespace Engine::FLoopingMusic {
    namespace {
        using Microsoft::WRL::ComPtr;
        constexpr DWORD FirstAudioStream{static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM)};

        // 구운 PCM과 그 기준이 된 파일·루프 구간. 같은 곡을 다시 틀면 디코딩 없이 재사용
        struct FTrack {
            std::filesystem::path File;
            float LoopStart{}, LoopEnd{}, Crossfade{};
            WAVEFORMATEX Format{};
            std::vector<BYTE> Samples;
            UINT32 LoopBeginFrame{}, LoopEndFrame{};
        };

        // 프로세스 종료 시 정적 소멸 순서와 무관하도록 장치와 트랙은 해제하지 않음
        struct FState {
            ComPtr<IXAudio2> Device;
            IXAudio2MasteringVoice* Master{};
            IXAudio2SourceVoice* Source{};
            FTrack Track;
            bool MediaFoundation{};
        };

        FState& State() {
            static auto* Instance{new FState{}};
            return *Instance;
        }

        bool EnsureDevice() {
            auto& S{State()};
            if (!S.Device) {
                const HRESULT Com{CoInitializeEx(nullptr, COINIT_MULTITHREADED)};
                if (FAILED(Com) && Com != RPC_E_CHANGED_MODE) {
                    return false;
                }
                if (FAILED(XAudio2Create(S.Device.GetAddressOf()))) {
                    return false;
                }
            }
            return S.Master != nullptr || SUCCEEDED(S.Device->CreateMasteringVoice(&S.Master));
        }

        // 16비트 PCM으로 LoopEnd까지만 디코딩. 루프 뒤 구간은 재생되지 않으므로 읽지 않음
        bool Decode(const std::filesystem::path& File, float LoopEnd, WAVEFORMATEX& Format, std::vector<BYTE>& Samples) {
            auto& S{State()};
            const HRESULT Com{CoInitializeEx(nullptr, COINIT_MULTITHREADED)};
            if (FAILED(Com) && Com != RPC_E_CHANGED_MODE) {
                return false;
            }
            if (!S.MediaFoundation) {
                S.MediaFoundation = SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE));
                if (!S.MediaFoundation) {
                    return false;
                }
            }

            ComPtr<IMFSourceReader> Reader;
            ComPtr<IMFMediaType> Request, Current;
            if (FAILED(MFCreateSourceReaderFromURL(File.c_str(), nullptr, Reader.GetAddressOf())) ||
                FAILED(MFCreateMediaType(Request.GetAddressOf()))) {
                return false;
            }
            Request->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            Request->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
            Request->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
            if (FAILED(Reader->SetCurrentMediaType(FirstAudioStream, nullptr, Request.Get())) ||
                FAILED(Reader->GetCurrentMediaType(FirstAudioStream, Current.GetAddressOf()))) {
                return false;
            }
            WAVEFORMATEX* Wave{};
            UINT32 WaveSize{};
            if (FAILED(MFCreateWaveFormatExFromMFMediaType(Current.Get(), &Wave, &WaveSize))) {
                return false;
            }
            Format = *Wave;
            Format.wFormatTag = WAVE_FORMAT_PCM;
            Format.cbSize = 0;
            CoTaskMemFree(Wave);
            if (Format.wBitsPerSample != 16 || Format.nBlockAlign == 0) {
                return false;
            }

            const auto Needed{static_cast<std::size_t>(std::ceil(LoopEnd * Format.nSamplesPerSec)) * Format.nBlockAlign};
            Samples.clear();
            Samples.reserve(Needed);
            while (Samples.size() < Needed) {
                DWORD Flags{};
                ComPtr<IMFSample> Sample;
                if (FAILED(Reader->ReadSample(FirstAudioStream, 0, nullptr, &Flags, nullptr, Sample.GetAddressOf()))) {
                    return false;
                }
                if (Flags & MF_SOURCE_READERF_ENDOFSTREAM) {
                    break;
                }
                ComPtr<IMFMediaBuffer> Buffer;
                if (!Sample || FAILED(Sample->ConvertToContiguousBuffer(Buffer.GetAddressOf()))) {
                    continue;
                }
                BYTE* Data{};
                DWORD Length{};
                if (SUCCEEDED(Buffer->Lock(&Data, nullptr, &Length))) {
                    Samples.insert(Samples.end(), Data, Data + Length);
                    Buffer->Unlock();
                }
            }
            return !Samples.empty();
        }

        // 루프 끝 직전 구간을 LoopStart 직전 구간과 등전력 교차로 섞음. LoopEnd 지점의 파형이 LoopStart 직전과 같아져 점프가 이어짐
        void BakeCrossfade(FTrack& Track) {
            const UINT32 Channels{Track.Format.nChannels};
            const UINT32 Fade{std::min({static_cast<UINT32>(Track.Crossfade * Track.Format.nSamplesPerSec), Track.LoopBeginFrame,
                                        Track.LoopEndFrame - Track.LoopBeginFrame})};
            auto* Pcm{reinterpret_cast<int16_t*>(Track.Samples.data())};
            for (UINT32 Index = 0; Index < Fade; ++Index) {
                const float T{(Index + 0.5f) / static_cast<float>(Fade)};
                const float Out{std::cos(T * std::numbers::pi_v<float> * 0.5f)};
                const float In{std::sin(T * std::numbers::pi_v<float> * 0.5f)};
                const std::size_t Tail{static_cast<std::size_t>(Track.LoopEndFrame - Fade + Index) * Channels};
                const std::size_t Lead{static_cast<std::size_t>(Track.LoopBeginFrame - Fade + Index) * Channels};
                for (UINT32 Channel = 0; Channel < Channels; ++Channel) {
                    const float Mixed{Pcm[Tail + Channel] * Out + Pcm[Lead + Channel] * In};
                    Pcm[Tail + Channel] = static_cast<int16_t>(std::clamp(Mixed, -32768.0f, 32767.0f));
                }
            }
        }

        bool Prepare(const std::filesystem::path& File, float LoopStart, float LoopEnd, float Crossfade) {
            auto& Track{State().Track};
            if (Track.File == File && Track.LoopStart == LoopStart && Track.LoopEnd == LoopEnd && Track.Crossfade == Crossfade &&
                !Track.Samples.empty()) {
                return true;
            }
            FTrack Next{File, LoopStart, LoopEnd, Crossfade};
            if (!Decode(File, LoopEnd, Next.Format, Next.Samples)) {
                return false;
            }
            const UINT32 Frames{static_cast<UINT32>(Next.Samples.size() / Next.Format.nBlockAlign)};
            Next.LoopEndFrame = std::min(Frames, static_cast<UINT32>(LoopEnd * Next.Format.nSamplesPerSec));
            Next.LoopBeginFrame = std::min(static_cast<UINT32>(LoopStart * Next.Format.nSamplesPerSec), Next.LoopEndFrame);
            if (Next.LoopEndFrame <= Next.LoopBeginFrame) {
                return false;
            }
            Next.Samples.resize(static_cast<std::size_t>(Next.LoopEndFrame) * Next.Format.nBlockAlign);
            BakeCrossfade(Next);
            Track = std::move(Next);
            return true;
        }
    }

    bool Play(const std::filesystem::path& File, float Volume, float StartSeconds, float LoopStart, float LoopEnd, float CrossfadeSeconds) {
        Stop();
        auto& S{State()};
        if (!EnsureDevice() || !Prepare(File, LoopStart, LoopEnd, CrossfadeSeconds)) {
            return false;
        }
        const auto& Track{S.Track};
        if (FAILED(S.Device->CreateSourceVoice(&S.Source, &Track.Format))) {
            S.Source = nullptr;
            return false;
        }

        UINT32 Start{static_cast<UINT32>(std::max(StartSeconds, 0.0f) * Track.Format.nSamplesPerSec)};
        if (Start >= Track.LoopEndFrame) {
            Start = Track.LoopBeginFrame;
        }
        XAUDIO2_BUFFER Buffer{};
        Buffer.pAudioData = Track.Samples.data();
        Buffer.AudioBytes = static_cast<UINT32>(Track.Samples.size());
        Buffer.PlayBegin = Start;
        Buffer.LoopBegin = Track.LoopBeginFrame;
        Buffer.LoopLength = Track.LoopEndFrame - Track.LoopBeginFrame;
        Buffer.LoopCount = XAUDIO2_LOOP_INFINITE;
        SetVolume(Volume);
        if (FAILED(S.Source->SubmitSourceBuffer(&Buffer)) || FAILED(S.Source->Start())) {
            Stop();
            return false;
        }
        return true;
    }

    bool Preload(const std::filesystem::path& File, float LoopStart, float LoopEnd, float CrossfadeSeconds) {
        return Prepare(File, LoopStart, LoopEnd, CrossfadeSeconds);
    }

    void SetVolume(float Volume) {
        if (auto* Source{State().Source}) {
            Source->SetVolume(std::clamp(Volume, 0.0f, 1.0f));
        }
    }

    void Stop() {
        auto& S{State()};
        if (S.Source != nullptr) {
            S.Source->Stop();
            S.Source->DestroyVoice();
            S.Source = nullptr;
        }
    }
}
