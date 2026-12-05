#include "Engine/Component/UOssuaryWraithBrainComponent.h"
#include "AI/FOssuaryWraithChaseTask.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/ACharacter.h"
#include "Engine/AbilitySystem/CharacterBase/UCharacterBaseAttributeSet.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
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
        mCharacter = Character;
        auto* Capsule = Character->GetCapsuleComponent();
        auto* Movement = Character->GetCharacterMovement();
        // 추적 Lua가 비활성인 망령도 전투 Lua에서 사망할 수 있으므로 추적 설정 검사 전에 복원값 보관
        mOriginalCollision = Capsule->GetCollisionEnabled();
        mOriginalMovement = Movement->GetMovementMode();
        mAbilitySystem = UAbilitySystemComponent::Find(Character);
        // 공통 Health를 이미 제공하는 파생 세트도 사용 가능. 실제 최대 체력과 초기 체력 부여는 전투 Lua의 초기화 효과 소관
        if (auto* ASC = mAbilitySystem.Get(); ASC && !ASC->FindAttributeSetFor(UCharacterBaseAttributeSet::GetHealthAttribute())) {
            ASC->InitAttributeSet<UCharacterBaseAttributeSet>();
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
        // 석관 아래 대기 중 중력과 캡슐 접촉 중단
        Movement->SetMovementMode(EMovementMode::None);
        Capsule->SetCollisionEnabled(PhysicsRuntime::ECollisionEnabled::NoCollision);
        mWaitingForRise = true;
        StartLogic();
    }

    void UOssuaryWraithBrainComponent::Tick(float DeltaTime) {
        auto* Character = mCharacter.Get();
        if (!Character) {
            return;
        }
        const auto* ASC = mAbilitySystem.Get();
        const bool Dead = ASC && ASC->HasMatchingGameplayTag(TAG_State_Dead);
        if (mDeathLocked) {
            // 사체에 외부에서 StartLogic을 호출해도 추적·공격 재개 방지
            if (IsRunning()) {
                StopLogic();
            }
            if (Dead || !ASC || ASC->GetNumericAttribute(UCharacterBaseAttributeSet::GetHealthAttribute()) <= 0.0f) {
                return;
            }
            // GAS 체력 복구와 사망 태그 해제를 모두 확인한 시점이 새 생명의 시작
            // 그래프가 Death → Rise 전이를 평가하기 전에 직전 생명의 Rise 완료 표시부터 해제
            auto* Mesh = Character->GetMesh();
            Mesh->RestartAnimGraphPlayer("Wraith Rise");
            Mesh->SetAnimGraphBool("Dead", false);
            mDeathLocked = false;
            mWaitingForRise = true;
            if (mChaseScript.Get()) {
                StartLogic();
            }
        } else if (Dead) {
            // GAS의 동기 사망 콜백에서 Lua 실행 인스턴스를 해제하지 않도록 브레인 틱에서 추적 중단
            // 사망 모션 시작과 캡슐 충돌 해제는 전투 Lua 소관. 브레인은 추적 BT와 캐릭터 이동 모드만 정지
            mDeathLocked = true;
            StopLogic();
            if (auto* Movement = Character->GetCharacterMovement()) {
                Movement->SetMovementMode(EMovementMode::None);
            }
            return;
        }
        // 첫 등장과 재등장 모두 클립 종료 후 물리 복구. 추적 Lua가 비활성인 망령도 같은 시점에 통행·피격 참여
        if (mWaitingForRise && !FinishRise(*Character)) {
            return;
        }
        UBehaviorTreeComponent::Tick(DeltaTime);
    }

    bool UOssuaryWraithBrainComponent::FinishRise(ACharacter& Character) {
        const auto* Mesh = Character.GetMesh();
        if (!Mesh || !Mesh->IsAnimGraphPlayerFinished("Wraith Rise")) {
            return false;
        }
        RestoreMovement(Character);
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
        const auto* ASC = mAbilitySystem.Get();
        // 사망 이벤트 직후 브레인 틱 없이 월드가 종료되면 잠금은 아직 false. GAS 태그도 확인해 원래 캡슐 모드 복원
        if (auto* Character = mCharacter.Get(); Character && (mWaitingForRise || mDeathLocked ||
            (ASC && ASC->HasMatchingGameplayTag(TAG_State_Dead)))) {
            RestoreMovement(*Character);
        }
        mDeathLocked = false;
        mCharacter.Reset();
        mAbilitySystem.Reset();
        mChaseScript.Reset();
    }
}
