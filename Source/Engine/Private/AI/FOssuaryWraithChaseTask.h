#pragma once

#include "Asset/AI/UBTTaskNode.h"

namespace Engine {
    class UOssuaryWraithBrainComponent;

    /** @brief BT가 추적 태스크를 실행하는 동안 등장 완료를 기다리고 추적 Lua에 프레임 시간을 전달하는 리프 노드 */
    class FOssuaryWraithChaseTask final : public Asset::UBTTaskNode {
    public:
        explicit FOssuaryWraithChaseTask(UOssuaryWraithBrainComponent& Brain);
        /** @brief 새 실행의 누적 시간 기준을 0으로 초기화하고 다음 BT 틱까지 태스크 유지 */
        Asset::EBTNodeResult ExecuteTask() const override;
        /**
         * @param ElapsedSeconds 현재 태스크 시작 이후 BT가 누적한 시간(초)
         * @return 등장 대기 중이거나 추적 Lua를 구동했으면 InProgress, 캐릭터·스크립트 참조나 실행 인스턴스를 확보하지 못하면 Failed 반환
         */
        Asset::EBTNodeResult TickTask(float ElapsedSeconds) const override;

    private:
        UOssuaryWraithBrainComponent& mBrain;
        mutable float mPreviousElapsed{}; ///< BT 누적 시간에서 Lua 프레임 간격을 구하기 위한 직전 값
    };
}
