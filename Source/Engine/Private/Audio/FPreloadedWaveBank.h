#pragma once

#include "Core/Types.h"
#include <array>
#include <filesystem>
#include <unordered_map>
#include <vector>
#include <wrl/client.h>
#include <xaudio2.h>

namespace Asset { class FAssetManager; }

namespace Engine {
    inline constexpr Int32 MaxConcurrentSounds = 16;

    // 한 핸들이 대여한 채널. 재생 완료와 핸들 반납을 구별해 이전 핸들로 다음 소리를 끄는 현상 방지
    struct FWavePlaybackVoice {
        IXAudio2SourceVoice* Source{};
        bool Leased{};

        bool IsPlaying() const;
        void Release();
    };

    // 월드 시작 때 읽은 PCM과 채널을 보관. 재생 중에는 파일 접근이나 재생 장치 생성 없이 버퍼 제출만 수행
    class FPreloadedWaveBank {
    public:
        struct FWave {
            std::vector<BYTE> Samples;
            DWORD SampleRate{};
            WORD Channels{};
            bool Read(const std::filesystem::path& Path);
        };

        ~FPreloadedWaveBank();
        bool Preload(const Core::FString& ContentPath, const Asset::FAssetManager& Assets);
        const FWave* Find(const Core::FString& ContentPath) const;
        FWavePlaybackVoice* Play(const FWave& Wave, float Volume, bool Loop);

    private:
        bool PrepareVoices(WORD Channels);
        std::unordered_map<Core::FString, FWave> mWaves;
        Microsoft::WRL::ComPtr<IXAudio2> mDevice;
        IXAudio2MasteringVoice* mMaster{};
        // 같은 채널 수의 WAV는 샘플레이트가 달라도 한 풀 공유. 사용한 채널 구성만 실제 장치에 생성
        // 출력 중인 16개를 한 번에 교체해도 이전 버퍼의 비동기 반납을 기다리지 않도록 교체용 한 벌 확보
        std::array<std::array<FWavePlaybackVoice, MaxConcurrentSounds * 2>, 2> mPools{};
        bool mOwnsComInitialization{};
    };
}
