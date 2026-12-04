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
    class UAbilitySystemComponent;
    class ULuaScriptComponent;

    /** @brief 석관 망령의 등장·사망에 따른 이동 잠금과 추적 BT 수명 관리. 체력·사망 판정은 GAS 소관 */
    UCLASS()
    class UOssuaryWraithBrainComponent final : public Engine::UBehaviorTreeComponent {
        GENERATED_BODY()

    public:
        UOssuaryWraithBrainComponent();
        ~UOssuaryWraithBrainComponent() override;

        /** @brief 최초 물리 설정 보관, 공통 체력 속성 준비, 추적 구성 확인 후 등장 대기 시작 */
        void BeginPlay() override;
        /** @brief BT 진행 전에 GAS의 사망 태그를 확인하고 해당 망령의 이동·추적 재개 차단 */
        void Tick(float DeltaTime) override;
        /** @brief 추적 Lua의 EndPlay를 통해 경로와 자리 예약을 반납한 뒤 BT 실행 중단 */
        void StopLogic() override;
        /** @brief 월드 종료 시 BT를 중단하고 등장·사망으로 바뀐 충돌 및 이동 설정 복원 */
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
        CoreUObject::TObjectRef<UAbilitySystemComponent> mAbilitySystem; ///< 소유 캐릭터의 사망 태그를 읽는 비소유 참조
        CoreUObject::TObjectRef<ULuaScriptComponent> mChaseScript;
        PhysicsRuntime::ECollisionEnabled mOriginalCollision{};
        EMovementMode mOriginalMovement{};
        bool mWaitingForRise{};
        bool mDeathLocked{}; ///< 첫 사망 확인부터 EndPlay까지 같은 망령의 추적 재시작을 막는 잠금
    };
}
