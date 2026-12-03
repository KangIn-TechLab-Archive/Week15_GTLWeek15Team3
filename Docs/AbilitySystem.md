# Macaw 로컬 GAS로 스킬 만들기

> **목표**  ThirdPerson 예제에서 검 공격을 실행해 보고, 같은 구조로 새 스킬을 만든다. 아래 C++ 블록은 `KangIn/GAS`에서 빌드한 소스 일부다. 파일 경로는 저장소 루트 기준이다.

## 1 · 먼저 검 공격을 실행해 보기
1. Debug x64로 Macaw를 빌드하고 갱신된 **ThirdPerson 템플릿**에서 프로젝트를 만든다. 에디터에서 테스트용 씬을 열어 `ATestCharacter` 두 명을 마주 보게 배치한다. 입력을 받는 캐릭터의 정면 약 1.2 월드 단위에 다른 캐릭터를 둔다.
2. PIE를 시작하고 게임 뷰에 포커스를 준 뒤 **F**를 누른다. 마나가 30에서 20으로 줄고 약 0.38초에 상대 체력이 100에서 80으로 줄어든다. 적중 위치에서 파티클과 소리가 한 번 재생된다.
3. 시퀀스가 끝나기 전에 F를 다시 누르면 `AlreadyActive`, 종료 후 쿨다운이 남아 있으면 `OnCooldown`이다. 비용 확정 후 3초가 지나면 다시 사용할 수 있다.
4. Debug에서 **T**는 자신에게 1초 기절, **Y**는 5초 동안 공격력 +10이다. F 직후 T를 누르면 타격이 취소된다. 지불한 마나와 쿨다운은 유지된다. 그래프는 클립이 끝나면 이동으로 돌아온다.

**기존 프로젝트**에는 템플릿 수정이 자동 반영되지 않는다. 프로젝트의 `Content` 아래에 다음 파일이 필요하다. 그래프를 직접 편집한 프로젝트라면 5절의 상태·전이·Notify를 병합한다. 다른 사람이 바꾼 그래프나 씬을 통째로 덮어쓰지 않는다.
- `Animation/AG_ThirdPerson.masset`
- `Characters/UAL1_Standard/Animations/UAL1_Standard_Anim_Armature_Sword_Attack.masset`
- `Particles/P_HitSlash.masset`, `Particles/P_Stun.masset`, `Audio/HitSlash.wav`

## 2 · 무엇을 새로 만들까?
| 바꾸고 싶은 것 | 수정할 곳 |
|---|---|
| 다른 비용·쿨다운·버프 | `UGameplayEffect` 하위 클래스의 생성자 |
| 다른 행동·타격 조건 | `UGameplayAbility` 하위 클래스 |
| 타격 시점 | 공격 시퀀스의 Notify |
| 다른 적중음·이펙트 | `GC_` 클래스와 Cue 등록 함수 |
| 새 자원이나 능력치 | `UAttributeSet` 하위 클래스 |
| 플레이어·AI가 쓸 수 있는 스킬 | 해당 액터 ASC의 `GiveAbility`와 실행 요청 |

**최소 변경으로 새 기술 만들기**  기존 검 공격과 같은 모션을 쓰는 강공격이라면 `GA_MeleeSlash.h/.cpp`를 새 `GA_HeavySlash.h/.cpp`로 복사한다. 클래스·생성자·콜백과 generated 헤더의 이름을 함께 바꾼다. `Ability.Attack.Heavy` 태그를 등록하고, `AbilityTags`를 그 태그로 교체한다. 타격 시 `Data.Damage`에 전달하는 값을 바꾸면 기존 `GE_Damage`와 적중 Cue를 그대로 쓸 수 있다. 아래 6절에서 새 클래스도 부여하고 새 키에 정확한 태그를 연결한다. `GA_HeavySlash`는 이 절차에서 새로 만들 이름이다.

`GE_SlashCooldown`을 재사용하면 두 스킬이 쿨다운을 공유한다. 독립적으로 쓰려면 새 쿨다운 GE와 전용 부여 태그를 함께 만든다. 같은 그래프와 이벤트를 쓰는 공격끼리는 `BlockAbilitiesWithTag`로 동시 실행을 막는다.

## 3 · 태그와 속성
### 태그 등록
공통 선언과 정의를 한 쌍으로 추가한다. 변수 이름은 `TAG_` 뒤에 점을 밑줄로 바꾼 형태다. 이벤트처럼 문자열로만 쓰는 태그도 같은 파일에 등록한다.

`Source/Engine/Public/Engine/AbilitySystem/GameplayTags.h`

```cpp
    DECLARE_GAMEPLAY_TAG(TAG_Ability_Attack_Melee);
```

`Source/Engine/Private/AbilitySystem/GameplayTags.cpp`

```cpp
    DEFINE_GAMEPLAY_TAG(TAG_Ability_Attack_Melee, "Ability.Attack.Melee");
```

`Ability.Attack`으로 조회하면 `Ability.Attack.Melee`도 일치한다. `TryActivateAbilityByTag`는 처음 일치한 스킬을 택하므로 입력에는 구체적인 태그를 권한다. 스킬 분류용 `AbilityTags`와 실행 중 액터에게 붙는 `ActivationOwnedTags`를 구분한다. 이벤트를 보냈다고 태그를 보유하게 되지는 않는다.

### 기존 속성 재사용
예제에는 Health·MaxHealth·Mana·MaxMana·AttackPower·Damage가 있다. 새로운 수치가 필요할 때만 `UCombatAttributeSet`에 멤버와 접근자를 추가한다. 반사 멤버에 별도 Getter·Setter를 지정하지 않는다.

`Source/Engine/Public/Engine/AbilitySystem/Examples/UCombatAttributeSet.h`

```cpp
        ATTRIBUTE_ACCESSORS(UCombatAttributeSet, Health)
```

`Source/Engine/Public/Engine/AbilitySystem/Examples/UCombatAttributeSet.h`

```cpp
        UPROPERTY(Edit, Serialize)
        FGameplayAttributeData mHealth{100.f};
```

| 생성되는 API | 용도 |
|---|---|
| `GetHealthAttribute()` | GE가 사용할 속성 식별자 |
| `GetHealth()` | 지속 보정까지 반영한 현재값 읽기 |
| `SetHealth(Value)` | ASC로 기본값을 바꾸고 현재값·알림 갱신 |
| `InitHealth(Value)` | 기본값과 현재값을 직접 초기화. 플레이 중 일반 변경에는 사용하지 않음 |

`Damage`는 피해를 전달하는 임시 속성이다. `PostGameplayEffectExecute`가 읽고 0으로 되돌린 뒤 체력을 줄인다. 사망 이벤트는 이 경로에서 발생한다. 체력을 직접 0으로 설정하는 것만으로는 예제의 사망 스킬이 시작되지 않는다.

## 4 · 효과 정의
공유 객체인 GE에는 설정만 담는다. 매번 바뀌는 수치와 적중 위치는 `FGameplayEffectSpec`에 넣는다. 새 클래스의 헤더에는 `UCLASS()`와 `GENERATED_BODY()`가 필요하다.

`Source/Engine/Public/Engine/AbilitySystem/Examples/GE_Combat.h`

```cpp
    UCLASS()
    class GE_Damage : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Damage();
    };
```

`Source/Engine/Private/AbilitySystem/Examples/GE_Combat.cpp`

```cpp
    GE_Damage::GE_Damage() {
        Modifiers.push_back({UCombatAttributeSet::GetDamageAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::SetByCaller(TAG_Data_Damage)});
        GameplayCues.push_back(TAG_GameplayCue_Hit_Slash);
    }

    GE_SlashCost::GE_SlashCost() {
        Modifiers.push_back({UCombatAttributeSet::GetManaAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::Constant(-10.0f)});
    }

    GE_SlashCooldown::GE_SlashCooldown() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        DurationMagnitude = FGameplayEffectMagnitude::Constant(3.0f);
        GrantedTags.AddTag(TAG_Cooldown_Attack_Slash);
    }
```

- `GE_Damage`는 호출자가 전달한 양수 피해를 사용한다. `Data.Damage` 값을 빠뜨리면 적용이 거절된다.
- `GE_SlashCost`는 Mana에 −10을 더한다. 비용 검사는 AddBase 항목마다 현재값을 대조한다. 같은 자원의 비용을 여러 항목에 나누지 않는다.
- `GE_SlashCooldown`은 3초 동안 시전자에게 태그를 준다. `GrantedTags`가 비어 있으면 태그 기반 재사용 차단이 작동하지 않는다.

### 지속·주기·스택
| 목적 | 설정 |
|---|---|
| 즉시 피해·회복 | 기본 `Instant`. 기본값을 변경한다. 성공해도 활성 핸들은 무효다. `ApplyGameplayEffectSpecToSelf/ToTarget`의 마지막 인자로 `bool* OutApplied`를 전달해 성공 여부를 읽는다. |
| 일정 시간 보정 | `HasDuration`과 양수 `DurationMagnitude`. 반환된 핸들을 보관하면 `RemoveActiveGameplayEffect`로 조기 해제할 수 있다. |
| 무기한 버프 | `Infinite`. 직접 제거하거나 대상 플레이가 끝날 때까지 유지한다. |
| 독·재생 | 지속형에 양수 `Period`를 설정한다. `bExecutePeriodicEffectOnApplication`이 기본 true다. 각 주기에 기본값을 변경하며 만료 시각 자체의 실행은 제외한다. |
| 독립 적용 | 기본 `None`. 효과마다 별도 핸들·만료 시각·태그 기여분을 갖는다. |
| 합쳐서 적용 | `AggregateByTarget`과 `StackLimitCount`. 같은 정의를 다시 적용하면 기존 핸들을 유지하고 시간을 갱신한다. 최초 Spec과 지속 시간을 유지한다. |

지속 보정은 `AddBase → MultiplyAdditive / DivideAdditive → MultiplyCompound → AddFinal` 순으로 집계한다. `Override`가 있으면 마지막에 추가한 값이 우선한다. 1.5배 두 개는 가산 배율이면 2배, 복리 배율이면 2.25배다. 적용 전 조건에는 `ApplicationTagRequirements`, 스킬 차단과 취소에는 `BlockAbilityTags`와 `CancelAbilityTags`를 쓴다.

## 5 · 스킬과 그래프
### 실행 규칙과 구독
스킬 인스턴스는 액터별로 재사용한다. 타격 여부 같은 실행 상태는 `ActivateAbility` 맨 앞에서 초기화한다.

`Source/Engine/Public/Engine/AbilitySystem/Examples/GA_MeleeSlash.h`

```cpp
#pragma once

#include "Engine/AbilitySystem/UGameplayAbility.h"
#include "GA_MeleeSlash.generated.h"

namespace Engine {
    UCLASS()
    class GA_MeleeSlash : public UGameplayAbility {
        GENERATED_BODY()
    public:
        GA_MeleeSlash();
        void ActivateAbility(const FGameplayEventData* TriggerEventData) override;

    private:
        void OnAttackStart(const FGameplayEventData&);
        void OnAttackHit(const FGameplayEventData&);
        void OnAttackEnd(const FGameplayEventData&);
        Core::TArray<CoreUObject::TObjectRef<AActor>> FindMeleeTargets(float Range, float HalfAngleDegrees) const;

        float mRange{1.5f};
        float mHalfAngleDegrees{60.f};
        bool mStarted{};
        bool mHitDone{};
    };
}
```

`Source/Engine/Private/AbilitySystem/Examples/GA_MeleeSlash.cpp`

```cpp
    GA_MeleeSlash::GA_MeleeSlash() {
        AbilityTags.AddTag(TAG_Ability_Attack_Melee);
        ActivationOwnedTags.AddTag(TAG_State_Attacking);
        ActivationBlockedTags.AddTag(TAG_State_Stunned);
        ActivationBlockedTags.AddTag(TAG_State_Dead);
        BlockAbilitiesWithTag.AddTag(TAG_Ability_Attack);
        CostGameplayEffectClass = GE_SlashCost::StaticClass();
        CooldownGameplayEffectClass = GE_SlashCooldown::StaticClass();
    }

    void GA_MeleeSlash::ActivateAbility(const FGameplayEventData*) {
        mStarted = false;
        mHitDone = false;
        const Uint64 Serial = GetActivationSerial();
        if (!CommitAbility()) {
            if (GetActivationSerial() == Serial) EndAbility();
            return;
        }
        ListenForGameplayEvent(TAG_Event_Attack_Start, &GA_MeleeSlash::OnAttackStart);
        ListenForGameplayEvent(TAG_Event_Attack_Hit, &GA_MeleeSlash::OnAttackHit);
        ListenForGameplayEvent(TAG_Event_Attack_End, &GA_MeleeSlash::OnAttackEnd);
        if (!SetAnimationStateBool("WantsAttack", true)) {
            MACAW_LOG(LogSlash, Warning, "GA_MeleeSlash requires an animation graph with WantsAttack.");
            EndAbility();
        }
    }
```

`CommitAbility()`는 호출할 때마다 비용과 쿨다운을 다시 검사하고 쿨다운 GE, 비용 GE 순으로 적용한다. 자동 환불이나 일괄 롤백은 없다. 예제는 그래프 실행 전에 확정하므로 그래프 변수가 없어 실패해도 이미 적용한 효과는 남는다.

**애니메이션 없는 스킬**은 Commit 성공 후 `ApplyGameplayEffectToOwner`로 자신에게 효과를 적용하거나, 대상에 Spec을 보내고 `EndAbility()`를 호출하면 된다. 실패 경로에서도 종료한다. 즉시 종료 예제는 `Source/Engine/Private/AbilitySystem/GASChecks.cpp`의 `GA_CheckInstantSlash`에서 확인할 수 있다.

### Attack 상태와 Notify
`AG_ThirdPerson`에 Bool `WantsAttack`을 두고 Movement·Dance에서 Attack으로 진입한다. Attack은 `SequencePlayer`로 검 시퀀스를 한 번 재생한다. 진입할 때 초기화하고, 재생이 끝나면 Movement로 돌아간다. Death·Hit Reaction 전이도 둔다. `BlendSpacePlayer`는 이 Notify를 전달하지 않는다.

| 시각 | Notify 이름 | 스킬 동작 |
|---|---|---|
| 0.02초 | `Event.Attack.Start` | 시작 확인. WantsAttack을 꺼서 재진입 방지 |
| 0.38초 | `Event.Attack.Hit` | 시작 후 첫 Hit에서만 판정 |
| 약 1.483초 | `Event.Attack.End` | 시작한 공격만 종료 |

`Source/Engine/Private/AbilitySystem/Examples/GA_MeleeSlash.cpp`

```cpp
    void GA_MeleeSlash::OnAttackStart(const FGameplayEventData&) {
        mStarted = true;
        SetAnimationStateBool("WantsAttack", false);
    }

    void GA_MeleeSlash::OnAttackHit(const FGameplayEventData&) {
        if (!mStarted || mHitDone) return;
        mHitDone = true;
        auto* ASC = GetAbilitySystemComponent();
        const Uint64 Serial = GetActivationSerial();
        const float Power = ASC->GetNumericAttribute(UCombatAttributeSet::GetAttackPowerAttribute());
        for (const auto& Ref : FindMeleeTargets(mRange, mHalfAngleDegrees)) {
            // A target's damage callbacks may cancel us or destroy another target.
            if (!IsActive() || !ASC->IsPlaying() || GetActivationSerial() != Serial) break;
            auto* Target = Ref.Get();
            auto* TargetASC = UAbilitySystemComponent::Find(Target);
            if (!TargetASC || !TargetASC->IsPlaying()) continue;
            auto Spec = MakeOutgoingGameplayEffectSpec(GE_Damage::StaticClass());
            Spec.SetSetByCallerMagnitude(TAG_Data_Damage, Power);
            Spec.HitLocation = Target->GetActorLocation();
            Spec.bHasHitLocation = true;
            ASC->ApplyGameplayEffectSpecToTarget(Spec, TargetASC);
        }
    }

    void GA_MeleeSlash::OnAttackEnd(const FGameplayEventData&) {
        if (mStarted) EndAbility();
    }
```

`FindMeleeTargets`는 액터 정면 반각 60°와 거리 1.5 안의 ASC 보유 액터를 모두 찾는다. 장애물·팀 구분은 없다. `GetActivationSerial()`과 약한 참조로 피해 콜백에서 공격이 취소·재시작되거나 대상이 사라진 경우를 거른다.

종료·취소 시 ASC가 구독을 해제하고 실행 태그·차단 태그·자기가 켠 Bool을 회수한다. 일반 스킬은 반드시 종료 경로를 둔다. 현재 예제에는 시간 초과 종료가 없어서 Start 또는 End가 누락되면 공격 중 상태가 남을 수 있다. Notify 자체에는 재생 ID가 없으므로 다른 클립의 이벤트가 새 Start 이후에 섞이지 않도록 그래프를 구성한다.

## 6 · 부여와 입력
캐릭터의 `BeginPlay`에서 ASC를 찾거나 추가한다. AttributeSet을 준비한 후 스킬을 부여한다. 같은 클래스를 다시 부여하면 기존 핸들을 돌려준다.

`Source/Engine/Private/ATestCharacter.cpp`

```cpp
		auto* ASC = UAbilitySystemComponent::Find(this);
		if (!ASC && AddComponent(CoreUObject::NewObject<UAbilitySystemComponent>())) {
			ASC = UAbilitySystemComponent::Find(this);
		}
		if (ASC && ASC->InitAttributeSet<UCombatAttributeSet>()) {
			ASC->GiveAbility(GA_MeleeSlash::StaticClass());
			ASC->GiveAbility(GA_Death::StaticClass());
		}
```

`Input`의 ASC 확인 분기 안에서 실행을 요청한다. AI도 같은 API를 쓸 수 있다.

`Source/Engine/Private/ATestCharacter.cpp`

```cpp
			if (Input.WasPressed(Core::EKey::F, Core::EInputRoute::Game)) {
				const auto Result = ASC->TryActivateAbilityByTag(TAG_Ability_Attack_Melee);
				MACAW_LOG(LogCharacterAbilities, Log, "GA_MeleeSlash: {}", ToString(Result));
			}
```

`Success`는 활성화가 시작됐다는 뜻이다. 명중 여부나 이후의 Commit 성공을 뜻하지 않는다. UI는 `GetGameplayAttributeValueChangeDelegate`나 `RegisterGameplayTagEvent`로 변화를 구독할 수 있다. 외부에서 직접 구독했다면 수명이 끝날 때 해제한다.

## 7 · 이벤트로 다른 스킬 시작하기
`ListenForGameplayEvent`는 실행 중인 스킬이 정확히 같은 태그를 기다릴 때 쓴다. `AbilityTriggers`는 이벤트를 받아 스킬을 새로 시작할 때 쓴다. ASC는 이벤트 태그부터 부모 순서로 트리거를 시도한 후 정확히 일치하는 구독자에게 방송한다.

`Source/Engine/Private/AbilitySystem/Examples/UCombatAttributeSet.cpp`

```cpp
            FGameplayEventData Event;
            Event.Instigator = Data.EffectSpec.Instigator;
            Event.Target = CoreUObject::MakeObjectRef(GetOwningActor());
            Event.EventMagnitude = Damage;
            Data.Target.HandleGameplayEvent(TAG_Event_Death, Event);
```

`Source/Engine/Private/AbilitySystem/Examples/GA_Death.cpp`

```cpp
    GA_Death::GA_Death() {
        AbilityTags.AddTag(TAG_Ability_Death);
        AbilityTriggers.push_back(TAG_Event_Death);
        ActivationOwnedTags.AddTag(TAG_State_Dead);
        CancelAbilitiesWithTag.AddTag(TAG_Ability_Attack);
    }
```

`GA_Death`는 의도적으로 종료하지 않는다. 활성 상태로 `State.Dead`를 유지하며 공격을 취소한다. `ATestCharacter::UpdateAnimationParameters`가 태그를 읽어 `IsDead`를 갱신한다. `WantsAttack`은 스킬에서만 바꾼다.

## 8 · Cue 연결
GE의 `GameplayCues`에 태그를 넣고, 같은 태그를 가진 처리 클래스를 월드 매니저에 등록한다. 파일 경로는 프로젝트 `Content` 기준이다.

`Source/Engine/Private/AbilitySystem/Examples/GC_Combat.cpp`

```cpp
#include "Engine/AbilitySystem/Examples/GC_Combat.h"
#include "Engine/AbilitySystem/GameplayTags.h"

namespace Engine {
    GC_Hit_Slash::GC_Hit_Slash() {
        GameplayCueTag = TAG_GameplayCue_Hit_Slash;
        BurstEffects.ParticleTemplatePath = "Particles/P_HitSlash.masset";
        BurstEffects.SoundPath = "Audio/HitSlash.wav";
    }

    GC_Status_Stun::GC_Status_Stun() {
        GameplayCueTag = TAG_GameplayCue_Status_Stun;
        LoopingEffects.ParticleTemplatePath = "Particles/P_Stun.masset";
        LoopingEffects.bAttachToTarget = true;
    }
}
```

`Source/Engine/Private/AbilitySystem/Examples/GameplayCueRegistry.cpp`

```cpp
#include "Engine/AbilitySystem/UGameplayCueManager.h"
#include "Engine/AbilitySystem/Examples/GC_Combat.h"

namespace Engine {
    void RegisterNativeGameplayCues(UGameplayCueManager& Manager) {
        Manager.RegisterBurst(GC_Hit_Slash::StaticClass());
        Manager.RegisterLooping(GC_Status_Stun::StaticClass());
    }
}
```

단발 파티클은 수명이 끝나는 템플릿을 사용한다. 지속 Cue는 대상·효과 핸들·태그별로 독립 생성되며 제거 시 방출을 멈추고 남은 입자가 끝나면 회수한다. 즉시 연출만 필요하면 ASC의 `ExecuteGameplayCue`를 호출한다. 파일 누락은 로그로 확인하며 피해는 유지된다.

## 9 · 빌드와 문제 진단
1. 헤더는 `Source/Engine/Public/Engine/AbilitySystem/Examples`, 구현은 `Source/Engine/Private/AbilitySystem/Examples`에 둔다. `*.generated.h`는 해당 헤더의 마지막 include로 넣고 직접 작성하지 않는다.
2. 새 파일을 추가했다면 준비된 작업 트리에서 `.\.tools\premake-5.0.0-beta8\premake5.exe vs2026`으로 프로젝트를 재생성한다. 새 환경은 저장소의 `Build.bat`로 도구와 의존성을 준비한다. `Engine.vcxproj`와 `Engine.vcxproj.filters`에 새 파일이 포함됐는지 확인한다.
3. 다른 빌드가 끝난 뒤 저장소 루트에서 `.\Scripts\RunGASChecks.ps1`을 실행한다. Debug x64와 Windows MCI가 필요하다. 기존 검사 외에 새 스킬의 성공·비용 부족·취소·중복 이벤트 사례를 추가한다.

| 증상 | 확인할 곳 |
|---|---|
| `NotGranted` | 부여한 클래스와 입력 태그, 태그 등록 여부 |
| `AlreadyActive` / `TagsBlocked` | End Notify·취소 경로, 기절·사망·다른 스킬의 차단 태그 |
| `CannotAffordCost` / `OnCooldown` | 자원 현재값, 공유 쿨다운 부여 태그, 남은 시간 |
| 마나만 줄고 모션이 없음 | 프로젝트에 복사된 그래프의 WantsAttack과 상태 전이 |
| 모션은 나오는데 피해가 없음 | Start·Hit 이름과 순서, 사거리·각도, 대상 ASC, 호출자 태그와 값 |
| 피해는 들어가는데 연출이 없음 | GE의 Cue 태그, 등록 함수, 프로젝트 Content의 실제 파일, MCI 오류 로그 |

**리뷰 전 확인**  액터마다 스킬을 부여했는지, 취소 후 늦은 이벤트를 무시하는지, 이미 적용한 효과는 자기 수명대로 끝나는지, PIE 재시작 후 초기 상태인지 확인한다. 네트워크, 몽타주, Ability Task, Lua 전투 API는 이 구현 범위에 포함하지 않는다.
