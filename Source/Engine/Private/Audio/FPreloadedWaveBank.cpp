#include "Audio/FPreloadedWaveBank.h"
#include "Asset/FAssetManager.h"
#include "Core/FilePath.h"
#include "Core/Log/Log.h"
#include <algorithm>
#include <mmsystem.h>

#pragma comment(lib, "xaudio2.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "winmm.lib")

namespace Engine {
    DEFINE_LOG_CATEGORY_STATIC(LogPreloadedAudio, Log, All);
    constexpr DWORD WavePoolSampleRate = 48000;

    bool FPreloadedWaveBank::FWave::Read(const std::filesystem::path& Path) {
        auto Filename = Path.wstring();
        HMMIO File = mmioOpenW(Filename.data(), nullptr, MMIO_READ | MMIO_ALLOCBUF);
        if (!File) {
            return false;
        }
        // RIFF 청크 경계와 패딩 처리는 WinMM 담당. PCM 채널 수와 프레임 크기가 일치한 데이터만 재생 대상으로 채택
        MMCKINFO Riff{}, FormatChunk{}, Data{};
        Riff.fccType = mmioFOURCC('W', 'A', 'V', 'E');
        FormatChunk.ckid = mmioFOURCC('f', 'm', 't', ' ');
        Data.ckid = mmioFOURCC('d', 'a', 't', 'a');
        PCMWAVEFORMAT Format{};
        const LONG FileSize = mmioSeek(File, 0, SEEK_END);
        const bool HasFormat = FileSize > 0 && mmioSeek(File, 0, SEEK_SET) == 0
            && mmioDescend(File, &Riff, nullptr, MMIO_FINDRIFF) == MMSYSERR_NOERROR
            && mmioDescend(File, &FormatChunk, &Riff, MMIO_FINDCHUNK) == MMSYSERR_NOERROR
            && FormatChunk.cksize >= sizeof(Format)
            && mmioRead(File, reinterpret_cast<HPSTR>(&Format), sizeof(Format)) == sizeof(Format);
        const bool Supported = HasFormat && Format.wf.wFormatTag == WAVE_FORMAT_PCM && Format.wBitsPerSample == 16
            && (Format.wf.nChannels == 1 || Format.wf.nChannels == 2)
            && Format.wf.nBlockAlign == Format.wf.nChannels * sizeof(INT16)
            && Format.wf.nSamplesPerSec >= XAUDIO2_MIN_SAMPLE_RATE && Format.wf.nSamplesPerSec <= WavePoolSampleRate * 4;
        bool Loaded = Supported && mmioAscend(File, &FormatChunk, 0) == MMSYSERR_NOERROR
            && mmioDescend(File, &Data, &Riff, MMIO_FINDCHUNK) == MMSYSERR_NOERROR
            && Data.cksize > 0 && Data.cksize % Format.wf.nBlockAlign == 0
            && Data.dwDataOffset <= static_cast<DWORD>(FileSize) && Data.cksize <= static_cast<DWORD>(FileSize) - Data.dwDataOffset;
        if (Loaded) {
            Samples.resize(Data.cksize);
            Loaded = mmioRead(File, reinterpret_cast<HPSTR>(Samples.data()), static_cast<LONG>(Samples.size())) == static_cast<LONG>(Samples.size());
            SampleRate = Format.wf.nSamplesPerSec;
            Channels = Format.wf.nChannels;
        }
        mmioClose(File, 0);
        return Loaded;
    }

    bool FPreloadedWaveBank::PrepareVoices(WORD Channels) {
        auto& Pool = mPools[Channels - 1];
        if (Pool.back().Source) {
            return true;
        }
        if (!mDevice) {
            const HRESULT Com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            if (FAILED(Com) && Com != RPC_E_CHANGED_MODE) {
                return false;
            }
            // 기존 STA는 그대로 사용. 이 월드에서 증가시킨 COM 초기화 횟수만 종료 때 반납
            mOwnsComInitialization = SUCCEEDED(Com);
            if (FAILED(XAudio2Create(mDevice.GetAddressOf()))) {
                if (mOwnsComInitialization) {
                    CoUninitialize();
                    mOwnsComInitialization = false;
                }
                return false;
            }
        }
        if (!mMaster && FAILED(mDevice->CreateMasteringVoice(&mMaster))) {
            return false;
        }
        WAVEFORMATEX Format{WAVE_FORMAT_PCM, Channels, WavePoolSampleRate, WavePoolSampleRate * Channels * 2,
                            static_cast<WORD>(Channels * 2), 16, 0};
        for (auto& Voice : Pool) {
            if (!Voice.Source && FAILED(mDevice->CreateSourceVoice(&Voice.Source, &Format, 0, 4.0f))) {
                return false;
            }
        }
        return true;
    }

    bool FPreloadedWaveBank::Preload(const Core::FString& ContentPath, const Asset::FAssetManager& Assets) {
        auto [Entry, Inserted] = mWaves.try_emplace(ContentPath);
        auto& Wave = Entry->second;
        if (!Inserted) {
            return !Wave.Samples.empty();
        }
        Core::FString Error;
        std::filesystem::path Path;
        try {
            Path = Assets.ResolvePath(Core::FilePath::FromUtf8(ContentPath), Error);
        } catch (const std::system_error& Exception) {
            Error = Exception.what();
        }
        if (Path.empty() || !Wave.Read(Path) || !PrepareVoices(Wave.Channels)) {
            // 실패한 경로도 기록. 공격 알림마다 파일을 재시도하거나 느린 동기 MCI 경로로 되돌아가는 현상 방지
            Wave = {};
            MACAW_LOG(LogPreloadedAudio, Warning, "Could not prepare PCM sound '{}'. {}", ContentPath, Error);
            return false;
        }
        return true;
    }

    const FPreloadedWaveBank::FWave* FPreloadedWaveBank::Find(const Core::FString& ContentPath) const {
        const auto It = mWaves.find(ContentPath);
        return It != mWaves.end() ? &It->second : nullptr;
    }

    FWavePlaybackVoice* FPreloadedWaveBank::Play(const FWave& Wave, float Volume, bool Loop) {
        auto& Pool = mPools[Wave.Channels - 1];
        // Stop/Flush 직후에도 믹서가 마지막 버퍼를 반납하기 전까지는 해당 채널 재대여 보류
        const auto Free = std::ranges::find_if(Pool, [](const FWavePlaybackVoice& Voice) {
            return !Voice.Leased && !Voice.IsPlaying();
        });
        if (Free == Pool.end()) {
            return nullptr;
        }
        XAUDIO2_BUFFER Buffer{};
        Buffer.Flags = XAUDIO2_END_OF_STREAM;
        Buffer.AudioBytes = static_cast<UINT32>(Wave.Samples.size());
        Buffer.pAudioData = Wave.Samples.data();
        Buffer.LoopCount = Loop ? XAUDIO2_LOOP_INFINITE : 0;
        // 44.1kHz와 48kHz 원음 모두 원래 길이와 음높이로 재생. 핸들마다 대여한 채널의 볼륨만 설정
        if (FAILED(Free->Source->SetFrequencyRatio(static_cast<float>(Wave.SampleRate) / WavePoolSampleRate))
            || FAILED(Free->Source->SetVolume(Volume))
            || FAILED(Free->Source->SubmitSourceBuffer(&Buffer))
            || FAILED(Free->Source->Start())) {
            Free->Release();
            return nullptr;
        }
        Free->Leased = true;
        return &*Free;
    }

    bool FWavePlaybackVoice::IsPlaying() const {
        XAUDIO2_VOICE_STATE State{};
        Source->GetState(&State, XAUDIO2_VOICE_NOSAMPLESPLAYED);
        return State.BuffersQueued != 0;
    }

    void FWavePlaybackVoice::Release() {
        Source->Stop();
        Source->FlushSourceBuffers();
        Leased = false;
    }

    FPreloadedWaveBank::~FPreloadedWaveBank() {
        // 작업 스레드가 PCM을 참조하는 동안 저장소를 해제하지 않도록 소스 → 출력 → 장치 순으로 종료
        for (auto& Pool : mPools) {
            for (auto& Voice : Pool) {
                if (Voice.Source) {
                    Voice.Source->DestroyVoice();
                }
            }
        }
        if (mMaster) {
            mMaster->DestroyVoice();
        }
        mDevice.Reset();
        if (mOwnsComInitialization) {
            CoUninitialize();
        }
    }
}
