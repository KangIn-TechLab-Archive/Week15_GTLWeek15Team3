#include "Engine/Component/UOssuaryWraithBrainComponent.h"
#include "AI/FOssuaryWraithChaseTask.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/ACharacter.h"
#include "Engine/Component/ULuaScriptComponent.h"
#include "Engine/Component/UPathFollowingComponent.h"

namespace Engine {
    UOssuaryWraithBrainComponent::UOssuaryWraithBrainComponent()
        : mChase{std::make_unique<FOssuaryWraithChaseTask>(*this)} {
        // 실행 시마다 같은 자식을 중복 등록하지 않도록 트리 구성은 인스턴스 생성 시 한 번
        mSequence.AddChild(*mChase);
        mTree.SetRootNode(&mSequence);
        SetDefaultBehaviorTreeAsset(&mTree);
    }

    UOssuaryWraithBrainComponent::~UOssuaryWraithBrainComponent() = default;

    void UOssuaryWraithBrainComponent::BeginPlay() {
        UBehaviorTreeComponent::BeginPlay();
        auto* Character = CoreUObject::Cast<ACharacter>(GetOwner());
        if (!Character || !Character->GetCapsuleComponent() || !Character->GetMesh() || !Character->GetCharacterMovement()) {
            return;
        }
        // 같은 액터의 여러 Lua 중 맵에 붙인 컴포넌트 이름으로 추적 스크립트 식별
        // 외부 구동 설정으로 월드와 BT의 이중 Tick 방지. 경로 컴포넌트까지 준비된 경우에만 추적 시작
        ULuaScriptComponent* Script = nullptr;
        for (const auto& Component : Character->GetComponents()) {
            if (Component && Component->GetName() == "OssuaryWraithChase") {
                Script = CoreUObject::Cast<ULuaScriptComponent>(Component.get());
                break;
            }
        }
        if (!Script || !Script->IsExternallyDriven() || !Script->IsEnabled() ||
            !Character->GetComponentByClass<UPathFollowingComponent>()) {
            return;
        }
        mChaseScript = Script;
        mCharacter = Character;
        // 석관 아래에서 대기하는 동안 중력과 캡슐 접촉을 끄고 원래 맵 설정 보관
        auto* Capsule = Character->GetCapsuleComponent();
        auto* Movement = Character->GetCharacterMovement();
        mOriginalCollision = Capsule->GetCollisionEnabled();
        mOriginalMovement = Movement->GetMovementMode();
        Movement->SetMovementMode(EMovementMode::None);
        Capsule->SetCollisionEnabled(PhysicsRuntime::ECollisionEnabled::NoCollision);
        mWaitingForRise = true;
        StartLogic();
    }

    bool UOssuaryWraithBrainComponent::FinishRise(ACharacter& Character) {
        if (mWaitingForRise) {
            // 석관별로 다른 등장 시점을 고려해 해당 망령의 클립이 끝날 때까지 첫 보행 입력 보류
            // 복원할 때 대기 플래그를 내려 이후 추적 틱에서 클립의 재생 상태 검사 생략
            const auto* Mesh = Character.GetMesh();
            if (!Mesh || !Mesh->IsAnimGraphPlayerFinished("Wraith Rise")) {
                return false;
            }
            RestoreMovement(Character);
        }
        return true;
    }

    void UOssuaryWraithBrainComponent::RestoreMovement(ACharacter& Character) {
        // 맵에서 설정한 원래 캡슐 충돌 모드와 이동 모드로 복귀
        if (auto* Capsule = Character.GetCapsuleComponent()) {
            Capsule->SetCollisionEnabled(mOriginalCollision);
        }
        if (auto* Movement = Character.GetCharacterMovement()) {
            Movement->SetMovementMode(mOriginalMovement);
        }
        mWaitingForRise = false;
    }

    void UOssuaryWraithBrainComponent::StopLogic() {
        // 기본 BT의 스택 정리에는 Lua 종료 처리가 없으므로 먼저 EndPlay를 호출해 남은 이동 입력과 포위 자리 반납
        // 이 순서를 통해 다음 망령의 자리 선택에 이미 정지한 망령의 예약이 남는 현상 방지
        if (auto* Script = mChaseScript.Get()) {
            Script->StopScript();
        }
        UBehaviorTreeComponent::StopLogic();
    }

    void UOssuaryWraithBrainComponent::EndPlay() {
        // 상위 EndPlay에서 가상 StopLogic을 호출하므로 스크립트가 종료된 뒤 물리 설정 복원
        UBehaviorTreeComponent::EndPlay();
        if (auto* Character = mCharacter.Get(); Character && mWaitingForRise) {
            RestoreMovement(*Character);
        }
        mCharacter.Reset();
        mChaseScript.Reset();
    }
}
