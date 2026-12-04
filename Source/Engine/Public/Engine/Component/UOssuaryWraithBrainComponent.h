#pragma once

#include "Asset/AI/UBTComposite_Sequence.h"
#include "Asset/AI/UBehaviorTree.h"
#include "Engine/Component/UBehaviorTreeComponent.h"
#include "Engine/EMovementMode.h"
#include "PhysicsRuntime/CollisionTypes.h"
#include <memory>

#include "UOssuaryWraithBrainComponent.generated.h"

namespace Engine {
    class ACharacter;
    class FOssuaryWraithChaseTask;
    class ULuaScriptComponent;

    /** @brief 석관 망령 한 기의 등장 중 물리 잠금, 등장 완료 후 추적 Lua 실행, 행동 트리 종료 시 자원 반납 관리 */
    UCLASS()
    class UOssuaryWraithBrainComponent final : public Engine::UBehaviorTreeComponent {
        GENERATED_BODY()

    public:
        UOssuaryWraithBrainComponent();
        ~UOssuaryWraithBrainComponent() override;

        /** @brief 캐릭터·추적 Lua·경로 컴포넌트를 확인한 뒤 현재 이동 설정을 보관하고 등장 대기 시작 */
        void BeginPlay() override;
        /** @brief 추적 Lua의 EndPlay를 통해 경로와 자리 예약을 반납한 뒤 BT 실행 중단 */
        void StopLogic() override;
        /** @brief 월드 종료 시 BT를 중단하고 등장 도중 남은 물리 잠금 해제 */
        void EndPlay() override;

    private:
        friend class FOssuaryWraithChaseTask;

        /**
         * @brief 이름이 Wraith Rise인 그래프 플레이어의 재생 완료를 기준으로 추적 시작 시점 판정
         * @return 재생 확인 중이면 false, 원래 충돌·이동 모드를 복원했거나 이미 복원한 상태면 true 반환
         */
        bool FinishRise(ACharacter& Character);
        void RestoreMovement(ACharacter& Character);

        // 트리와 시퀀스는 자식 노드를 참조만 하므로 브레인이 루트와 태스크를 함께 소유
        // 태스크마다 따로 보관하는 직전 실행 시각을 통해 여러 망령이 같은 프레임에 움직여도 시간 계산 분리
        Asset::UBehaviorTree mTree;
        Asset::UBTComposite_Sequence mSequence;
        std::unique_ptr<FOssuaryWraithChaseTask> mChase;
        CoreUObject::TObjectRef<ACharacter> mCharacter;
        CoreUObject::TObjectRef<ULuaScriptComponent> mChaseScript;
        PhysicsRuntime::ECollisionEnabled mOriginalCollision{};
        EMovementMode mOriginalMovement{};
        bool mWaitingForRise{};
    };
}
