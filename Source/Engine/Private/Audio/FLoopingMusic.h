#pragma once

#include <filesystem>

namespace Engine {
    // 도입부를 한 번 재생한 뒤 [LoopStart, LoopEnd) 구간만 끊김 없이 반복하는 배경 음악. MCI는 구간 반복을 지원하지 않아
    // Media Foundation으로 PCM을 풀고 XAudio2 버퍼 루프로 재생. 루프 끝 CrossfadeSeconds 동안 LoopStart 직전 소리를 섞어
    // LoopEnd에서 LoopStart로 넘어갈 때 파형이 이어지도록 구움
    namespace FLoopingMusic {
        bool Play(const std::filesystem::path& File, float Volume, float StartSeconds, float LoopStart, float LoopEnd,
                  float CrossfadeSeconds);
        // 디코딩과 교차 굽기를 미리 수행. 전투 시작 프레임에 수백 ms 멈추지 않도록 맵 시작 시 호출
        bool Preload(const std::filesystem::path& File, float LoopStart, float LoopEnd, float CrossfadeSeconds);
        void SetVolume(float Volume);
        void Stop();
    }
}
