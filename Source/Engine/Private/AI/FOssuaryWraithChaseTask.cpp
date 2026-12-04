#include "AI/FOssuaryWraithChaseTask.h"
#include "Engine/ACharacter.h"
#include "Engine/Component/ULuaScriptComponent.h"
#include "Engine/Component/UOssuaryWraithBrainComponent.h"

namespace Engine {
    FOssuaryWraithChaseTask::FOssuaryWraithChaseTask(UOssuaryWraithBrainComponent& Brain)
        : mBrain{Brain} {}

    Asset::EBTNodeResult FOssuaryWraithChaseTask::ExecuteTask() const {
        // 트리가 태스크에 새로 진입할 때 경과 시간을 0에서 세므로 이전 실행의 마지막 시각 제거
        mPreviousElapsed = 0.0f;
        return Asset::EBTNodeResult::InProgress;
    }

    Asset::EBTNodeResult FOssuaryWraithChaseTask::TickTask(float ElapsedSeconds) const {
        // Lua의 경로 이동과 선회에는 한 프레임의 시간이 필요하므로 누적 시간에서 직전 시각을 뺀 차이 전달
        // 등장 대기 중에도 기준 시각을 먼저 갱신해 첫 추적 프레임에 석관에서 기다린 시간까지 합산되는 현상 방지
        const float DeltaTime = ElapsedSeconds - mPreviousElapsed;
        mPreviousElapsed = ElapsedSeconds;
        auto* Character = mBrain.mCharacter.Get();
        auto* Script = mBrain.mChaseScript.Get();
        if (!Character || !Script) {
            return Asset::EBTNodeResult::Failed;
        }
        if (!mBrain.FinishRise(*Character)) {
            return Asset::EBTNodeResult::InProgress;
        }
        // 포위 자리에 도착한 뒤에도 표적이 다시 움직일 수 있으므로 같은 태스크를 유지해 다음 프레임 추적 계속
        return Script->TickFromDriver(DeltaTime) ? Asset::EBTNodeResult::InProgress : Asset::EBTNodeResult::Failed;
    }
}
