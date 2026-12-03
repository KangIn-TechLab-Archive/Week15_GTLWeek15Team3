# Macaw 로컬 GAS로 스킬 만들기

> **목표**  ThirdPerson 예제에서 검 공격을 실행해 보고, 같은 구조로 새 스킬을 만든다. 아래 C++ 블록은 `KangIn/GAS`에서 빌드한 소스 일부다. 파일 경로는 저장소 루트 기준이다.

## 검 공격 한 번의 전체 흐름

**읽는 법**　실행 순서는 아래 표를, 개발 순서는 표 다음의 8단계를 따른다. **공통**은 다른 스킬에도 쓰는 GAS 규칙, **검 공격 예제**는 엔진에 들어 있는 전투 코드와 수치, **씬 전용**은 ThirdPerson 템플릿의 Player Lab 배치와 에셋이다. 소스 링크는 실습에 사용한 `2c0de771`에 고정했다.

입력은 시전자의 ASC(Ability System Component)로 들어간다. 타격이 확정되면 대상의 ASC가 피해와 연출을 처리한다. 마지막 End는 시전자의 스킬을 종료한다.

| 순서 | 실행되는 일 | 담당 파일 |
|---|---|---|
| 1 | F 입력 → `TryActivateAbilityByTag` → 사용 조건 검사 | `ATestCharacter.cpp`, `UAbilitySystemComponent_Abilities.cpp` |
| 2 | `ActivateAbility` → `CommitAbility` → 쿨다운 GE와 비용 GE를 시전자에게 적용 | `GA_MeleeSlash.cpp`, `UGameplayAbility.cpp`, `GE_Combat.cpp` |
| 3 | 공격 제한 시간 설정 → `WantsAttack` 켜기 → Attack 상태로 전이 | `GA_MeleeSlash.cpp`, `AG_ThirdPerson.masset` |
| 4 | 시퀀스의 Start·Hit·End Notify가 각 시점에 Gameplay Event로 전달됨 | `UAL1_Standard_Anim_Armature_Sword_Attack.masset`, `UAbilitySystemComponent_Events.cpp` |
| 5 | Start에서 `WantsAttack` 끄기 → Hit에서 `OnAttackHit` → 대상마다 `GE_Damage` 적용 | `GA_MeleeSlash.cpp`, `UAbilitySystemComponent_Effects.cpp` |
| 6 | `UCombatAttributeSet`이 Damage를 읽어 0으로 되돌린 뒤 그만큼 Health를 줄임 | `GE_Combat.cpp`, `UCombatAttributeSet.cpp` |
| 7 | `GameplayCue.Hit.Slash` → 적중 위치에 파티클·소리 재생 | `UAbilitySystemComponent_Cues.cpp`, `GameplayCueRegistry.cpp`, `GC_Combat.cpp` |
| 8 | End → 제한 시간 GE 제거 → `EndAbility` → 구독·실행 태그 정리 | `GA_MeleeSlash.cpp`, `UGameplayAbility.cpp` |

### 스킬 하나 만들기 순서
1. [태그 등록 · 3절](#태그-등록) — 스킬·상태·이벤트에 쓸 이름을 선언하고 정의한다.
2. [Attribute 정의 · 3절](#attribute-정의와-재사용) — 기존 수치를 쓰거나 새 집합에 속성과 변경 규칙을 둔다.
3. [Effect 정의 · 4절](#4--효과-정의) — 비용·쿨다운·피해에 필요한 GE를 만든다.
4. [Ability 정의 · 5절](#실행-규칙과-구독) — 실행 조건과 Commit, 명중·종료 콜백을 작성한다.
5. [Cue 정의와 등록 · 8절](#8--cue-연결) — GE의 Cue 태그를 파티클·소리에 연결한다.
6. [캐릭터에 스킬 부여 · 6절](#스킬-부여) — ASC에 속성 집합을 초기화하고 스킬 클래스를 부여한다.
7. [키 바인딩 · 6절](#키-바인딩) — 게임 입력으로 구체적인 스킬 태그의 활성화를 요청한다.
8. [그래프와 Notify 연결 · 5절](#attack-상태와-notify) — 상태 전이와 시퀀스에 시작·타격·종료 시점을 지정한다.

## 1 · 먼저 검 공격을 실행해 보기

### 씬 전용 · Player Lab에서 바로 플레이하기
Debug x64 에디터에서 ThirdPerson 템플릿으로 새 프로젝트를 만든다. 콘텐츠 브라우저에서 `Content/Maps/GAS_PlayerLab.masset`을 열고 PIE를 시작한다. 게임 뷰를 클릭하고 움직이기 전에 **F**를 누른다. **WASD**로 이동하고 마우스로 시점을 돌린다. 별도 전투 AI나 체력 HUD는 없다.

| 구역 | 배치와 조작 |
|---|---|
| Player | 입력 대상·자동 빙의·카메라 활성화. 시작 위치에서 +X를 바라본다. |
| 01 SLASH | 정면 1.2 거리에 Target_01. 바로 F를 눌러 단일 적중을 확인한다. |
| 02 CLEAVE | Target_02·03이 나란히 서 있다. 두 표적 사이를 향해 약 1.2 거리에서 F를 누른다. |

**카메라와 입력 확인**　저장된 월드의 `ActiveCamera`는 `ACameraActor_1`의 카메라 컴포넌트다. PIE가 시작되면 `Source/Engine/Private/ATestCharacter.cpp`의 `BeginPlay`가 입력 대상인 Player의 `FollowCamera`를 활성화한다. 게임 뷰가 캐릭터를 따라오지 않으면 월드의 `InputTarget`이 Player인지, Player의 `AutoPossessPlayer`와 `AutoActivateCamera`가 켜져 있는지 확인한다. 표적 세 명은 두 옵션이 모두 꺼져 있다.

네 캐릭터는 모두 ATestCharacter다. 세 표적은 조작되지 않고 피격·사망 반응만 보여준다. 표지판은 고정 안내다. 체력 수치는 UCombatAttributeSet::PostGameplayEffectExecute에서, 공격력은 GA_MeleeSlash::OnAttackHit에서 디버거로 확인한다.

### 씬 전용 · 기존 ThirdPerson 프로젝트에 추가하기

기존 프로젝트에는 템플릿 변경이 자동 반영되지 않는다. 저장소의 `Templates/ThirdPerson/Content/`에서 아래 파일을 프로젝트의 `Content/`로 복사한다. 하위 폴더 구조는 그대로 유지한다.
- `Maps/GAS_PlayerLab.masset`
- `GASDemo/AG_Combat.masset` — 맵 캐릭터의 DefaultAnimGraphPath
- `GASDemo/AS_Slash.masset` — 기존 UAL1_Standard 검 공격의 사본. Attack Player가 참조한다.
- `Particles/P_HitSlash.masset`, `Particles/P_Stun.masset`, `Audio/HitSlash.wav` — GC_Combat.cpp와 경로 일치

동명 파일은 먼저 비교하고 동일하면 건너뛴다. 기존 Main과 시작 씬, 원본 그래프와 시퀀스는 유지한다. 복사가 끝나면 프로젝트에서 `Maps/GAS_PlayerLab.masset`을 다시 연다.

### 검 공격 예제 · 한 번에 한 조건만 바꿔 보기
각 행은 PIE를 새로 시작한다. 마나는 30이고 자동 회복이 없어 한 번의 플레이에서 비용을 세 번 지불할 수 있다.

| 조작 | 기대 결과 | 확인할 절 |
|---|---|---|
| 시작 지점에서 F | 마나 20, 표적 체력 80, 타격 연출 1회 | 3·4·8절 |
| 표적을 등지고 F | 마나 20, 피해와 타격 연출 없음 | 4·5절 |
| Y 직후 F | 공격력 30, 표적 체력 70 | 3·4절 |
| F 직후 Hit 전에 T | 체력 100, 기절 연출 1초, 비용·쿨다운 유지 | 5·8절 |
| 두 표적을 정면에 두고 F | 두 체력 모두 80, 비용은 한 번만 지불 | 5절 |

### 공통 · Player Lab 없이 ThirdPerson에서 재현하기
Player Lab을 열었다면 아래의 템플릿 배치와 그래프 복사는 생략한다.

1. Debug x64로 Macaw를 빌드하고 갱신된 **ThirdPerson 템플릿**에서 프로젝트를 만든다. 에디터에서 테스트용 씬을 열어 `ATestCharacter` 두 명을 마주 보게 배치한다. 입력을 받는 캐릭터의 정면 약 1.2 월드 단위에 다른 캐릭터를 둔다.
2. PIE를 시작하고 게임 뷰에 포커스를 준 뒤 **F**를 누른다. 마나가 30에서 20으로 줄고 약 0.38초에 상대 체력이 100에서 80으로 줄어든다. 적중 위치에서 파티클과 소리가 한 번 재생된다.
3. 시퀀스가 끝나기 전에 F를 다시 누르면 `AlreadyActive`, 종료 후 쿨다운이 남아 있으면 `OnCooldown`이다. 비용 확정 후 3초가 지나면 다시 사용할 수 있다.
4. Debug에서 **T**는 자신에게 1초 기절, **Y**는 5초 동안 공격력 +10이다. F 직후 T를 누르면 타격이 취소된다. 지불한 마나와 쿨다운은 유지된다. 그래프는 클립이 끝나면 이동으로 돌아온다.

**기존 프로젝트**에는 템플릿 수정이 자동 반영되지 않는다. 프로젝트의 `Content` 아래에 다음 파일이 필요하다. 그래프를 직접 편집한 프로젝트라면 5절의 상태·전이·Notify를 병합한다. 다른 사람이 바꾼 그래프나 씬을 통째로 덮어쓰지 않는다.
- `Animation/AG_ThirdPerson.masset`
- `Characters/UAL1_Standard/Animations/UAL1_Standard_Anim_Armature_Sword_Attack.masset`
- `Particles/P_HitSlash.masset`, `Particles/P_Stun.masset`, `Audio/HitSlash.wav`

## 2 · 무엇을 새로 만들까?

**공통 · 변경 범위**　기존 검 공격의 숫자만 바꾸면 그 설정을 공유하는 모든 캐릭터가 영향을 받는다. 플레이어 전용 기술을 추가하려면 기존 공격을 남겨 두고 새 Ability 태그와 GA를 만든 뒤, 6절에서 플레이어에게 부여하고 입력을 연결한다. 같은 피해 처리는 재사용할 수 있다.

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

**검 공격 예제 · 값의 주인 확인하기**　[GameplayTags.cpp](https://github.com/tiresomenist/GTLWeek15Team3/blob/2c0de771e36235fdb19635145dfdda08b3435570/Source/Engine/Private/AbilitySystem/GameplayTags.cpp)에서 `Event.Attack.Hit`을 찾고 [UCombatAttributeSet.h](https://github.com/tiresomenist/GTLWeek15Team3/blob/2c0de771e36235fdb19635145dfdda08b3435570/Source/Engine/Public/Engine/AbilitySystem/Examples/UCombatAttributeSet.h)에서 공격력과 체력을 찾는다. [PostGameplayEffectExecute](https://github.com/tiresomenist/GTLWeek15Team3/blob/2c0de771e36235fdb19635145dfdda08b3435570/Source/Engine/Private/AbilitySystem/Examples/UCombatAttributeSet.cpp#L23)에 중단점을 걸고 F를 누른다. 비용 처리 때는 플레이어의 Mana, 명중 때는 표적의 Damage를 관찰한다. Damage는 소비 후 0으로 돌아가므로 최종 결과는 표적의 Health에서 읽는다.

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

### Attribute 정의와 재사용
예제에는 Health·MaxHealth·Mana·MaxMana·AttackPower·Damage가 있다. 이 수치로 충분하면 `UCombatAttributeSet`을 그대로 사용한다.

**속성 하나를 더할 때**는 다음 세 규칙을 지킨다.
- 멤버 이름은 `m`과 매크로에 넘긴 이름을 붙인다. `mHealth`에 대응하는 선언은 `ATTRIBUTE_ACCESSORS(UCombatAttributeSet, Health)`다.
- 멤버는 `FGameplayAttributeData` 타입이어야 하고 `UPROPERTY`를 붙여 반사 이름으로 찾을 수 있어야 한다.
- `UPROPERTY`에 Getter·Setter를 지정하지 않는다. GAS는 `FProperty::ReadValue`로 실제 멤버의 주소를 받아 값을 쓴다.

반사 이름이 다르거나 속성이 없거나 타입이 다르면 `GetXAttribute()`가 무효 식별자를 반환하고 `Invalid gameplay attribute` 오류를 기록한다. 매크로와 멤버 이름이 아예 맞지 않으면 컴파일부터 실패할 수 있다. Getter가 임시 값의 주소를 반환하는 문제는 이 오류 검사로 잡히지 않는다.

**별도 집합을 만들 때**는 `UAttributeSet`을 상속한 `UCLASS()`에 `GENERATED_BODY()`를 넣는다. 액터의 BeginPlay에서 `ASC->InitAttributeSet<T>()`로 그 클래스를 생성한 다음 스킬을 부여한다.

`Source/Engine/Public/Engine/AbilitySystem/Examples/UCombatAttributeSet.h`

```cpp
#pragma once

#include "Engine/AbilitySystem/UAttributeSet.h"
#include "UCombatAttributeSet.generated.h"

namespace Engine {
    UCLASS()
    class UCombatAttributeSet : public Engine::UAttributeSet {
        GENERATED_BODY()

    public:
        ATTRIBUTE_ACCESSORS(UCombatAttributeSet, Health)
        ATTRIBUTE_ACCESSORS(UCombatAttributeSet, MaxHealth)
        ATTRIBUTE_ACCESSORS(UCombatAttributeSet, Mana)
        ATTRIBUTE_ACCESSORS(UCombatAttributeSet, MaxMana)
        ATTRIBUTE_ACCESSORS(UCombatAttributeSet, AttackPower)
        ATTRIBUTE_ACCESSORS(UCombatAttributeSet, Damage)

        void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
        void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
        void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

#ifdef _DEBUG
        bool DebugCheckHealthAddress() const {
            return GetHealthAttribute().GetGameplayAttributeData(*this) == &mHealth;
        }
#endif

    private:
        UPROPERTY(Edit, Serialize)
        FGameplayAttributeData mHealth{100.f};
        UPROPERTY(Edit, Serialize)
        FGameplayAttributeData mMaxHealth{100.f};
        UPROPERTY(Edit, Serialize)
        FGameplayAttributeData mMana{30.f};
        UPROPERTY(Edit, Serialize)
        FGameplayAttributeData mMaxMana{30.f};
        UPROPERTY(Edit, Serialize)
        FGameplayAttributeData mAttackPower{20.f};
        UPROPERTY(Transient)
        FGameplayAttributeData mDamage{0.f};
    };
}
```

| 생성되는 API | 용도 |
|---|---|
| `GetHealthAttribute()` | GE가 사용할 속성 식별자 |
| `GetHealth()` | 지속 보정까지 반영한 현재값 읽기 |
| `SetHealth(Value)` | ASC로 기본값을 바꾸고 현재값·알림 갱신 |
| `InitHealth(Value)` | 기본값과 현재값을 직접 초기화. 플레이 중 일반 변경에는 사용하지 않음 |

**값을 바꿀 수 있는 시점**  ASC에 연결된 집합의 `SetX`는 ASC가 플레이 중일 때만 반영된다. BeginPlay 전·EndPlay 후에는 ASC의 값 변경 요청이 무시된다. EndPlay에서 집합 자체가 파괴되므로 저장해 둔 포인터로 `SetX`를 호출하면 안 된다. 다음 플레이에서는 집합을 다시 초기화한다. ASC에 연결되지 않은 집합의 `SetX`는 `InitX`처럼 동작한다.

`PreAttributeBaseChange`는 기본값 변경 전에, `PreAttributeChange`는 현재값을 기록하기 전에 허용 범위를 적용한다. 예제는 두 경로에서 같은 규칙을 사용한다.

`Source/Engine/Private/AbilitySystem/Examples/UCombatAttributeSet.cpp`

```cpp
#include "Engine/AbilitySystem/Examples/UCombatAttributeSet.h"

#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AActor.h"
#include <algorithm>

namespace Engine {
    void UCombatAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) {
        PreAttributeBaseChange(Attribute, NewValue);
    }

    void UCombatAttributeSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const {
        if (Attribute == GetHealthAttribute()) {
            NewValue = std::clamp(NewValue, 0.f, std::max(0.f, GetMaxHealth()));
        } else if (Attribute == GetManaAttribute()) {
            NewValue = std::clamp(NewValue, 0.f, std::max(0.f, GetMaxMana()));
        } else if (Attribute == GetAttackPowerAttribute()) {
            NewValue = std::max(0.f, NewValue);
        }
    }

    void UCombatAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) {
        if (Data.EvaluatedAttribute != GetDamageAttribute()) {
            return;
        }
        const float Damage = GetDamage();
        InitDamage(0.f);
        const float Before = GetHealth();
        SetHealth(Before - Damage);
        // A Health change delegate may itself have delivered lethal damage.
        if (Before > 0 && GetHealth() <= 0 && Data.Target.IsPlaying() &&
            !Data.Target.HasMatchingGameplayTag(TAG_State_Dead)) {
            FGameplayEventData Event;
            Event.Instigator = Data.EffectSpec.Instigator;
            Event.Target = CoreUObject::MakeObjectRef(GetOwningActor());
            Event.EventMagnitude = Damage;
            Data.Target.HandleGameplayEvent(TAG_Event_Death, Event);
        }
    }
}
```

`Damage`는 피해를 전달하는 임시 속성이다. `PostGameplayEffectExecute`가 읽고 0으로 되돌린 뒤 체력을 줄인다. 사망 이벤트는 이 경로에서 발생한다. 체력을 직접 0으로 설정하는 것만으로는 예제의 사망 스킬이 시작되지 않는다.

## 4 · 효과 정의

**검 공격 예제 · 빗나가도 비용이 드는 이유**　[GE_Combat.cpp](https://github.com/tiresomenist/GTLWeek15Team3/blob/2c0de771e36235fdb19635145dfdda08b3435570/Source/Engine/Private/AbilitySystem/Examples/GE_Combat.cpp#L6)와 [CommitAbility](https://github.com/tiresomenist/GTLWeek15Team3/blob/2c0de771e36235fdb19635145dfdda08b3435570/Source/Engine/Private/AbilitySystem/UGameplayAbility.cpp#L75)를 함께 읽는다. 쿨다운과 비용은 공격을 시작할 때 시전자에게 적용한다. 피해 GE는 Hit 때 찾은 대상에게만 적용한다. Y의 강화가 Hit 전에 만료되면 원래 공격력으로 피해를 계산한다.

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

**검 공격 예제 · 판정 시점 따라가기**　[GA_MeleeSlash 생성자와 활성화](https://github.com/tiresomenist/GTLWeek15Team3/blob/2c0de771e36235fdb19635145dfdda08b3435570/Source/Engine/Private/AbilitySystem/Examples/GA_MeleeSlash.cpp#L20) → [HandleAnimNotify](https://github.com/tiresomenist/GTLWeek15Team3/blob/2c0de771e36235fdb19635145dfdda08b3435570/Source/Engine/Private/AbilitySystem/UAbilitySystemComponent_Events.cpp#L36) → [OnAttackHit와 판정 함수](https://github.com/tiresomenist/GTLWeek15Team3/blob/2c0de771e36235fdb19635145dfdda08b3435570/Source/Engine/Private/AbilitySystem/Examples/GA_MeleeSlash.cpp#L65) 순서로 중단점을 건다. 첫 Hit에서 거리 1.5·반각 60° 안의 다른 ASC마다 별도 Spec을 만든다. 벽·팀·사망 대상 필터는 없다. 사거리나 대상 규칙을 바꾸려면 이 판정 함수부터 본다.

**씬 전용 · 열어 볼 에셋**　`GASDemo/AG_Combat.masset`의 Attack 상태에서 `GASDemo/AS_Slash.masset`을 연다. Start 0.02초 → Hit 0.38초 → End 약 1.483초의 이름을 아래 이벤트 태그와 대조한다. 그래프와 시퀀스는 ThirdPerson 예제의 사본이다.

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
        void OnEndAbility(bool bWasCancelled) override;
        void OnAttackWindowChanged(const FGameplayTag&, Int32 Count);
        void RemoveAttackWindow();
        void OnAttackStart(const FGameplayEventData&);
        void OnAttackHit(const FGameplayEventData&);
        void OnAttackEnd(const FGameplayEventData&);
        Core::TArray<CoreUObject::TObjectRef<AActor>> FindMeleeTargets(float Range, float HalfAngleDegrees) const;

        float mRange{1.5f};
        float mHalfAngleDegrees{60.f};
        FActiveGameplayEffectHandle mAttackWindow;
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
        const auto Window = ApplyGameplayEffectToOwner(GE_AttackWindow::StaticClass());
        // An effect callback may already have cancelled or restarted this skill.
        if (!IsActive() || GetActivationSerial() != Serial) {
            GetAbilitySystemComponent()->RemoveActiveGameplayEffect(Window);
            return;
        }
        if (!Window.IsValid() || !GetAbilitySystemComponent()->HasMatchingGameplayTag(TAG_State_AttackWindow)) {
            CancelAbility();
            return;
        }
        mAttackWindow = Window;
        ListenForGameplayTagChanged(TAG_State_AttackWindow, EGameplayTagEventType::NewOrRemoved,
                                    &GA_MeleeSlash::OnAttackWindowChanged);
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
        if (!mStarted) return;
        const Uint64 Serial = GetActivationSerial();
        RemoveAttackWindow();
        if (IsActive() && GetActivationSerial() == Serial) EndAbility();
    }

    void GA_MeleeSlash::OnAttackWindowChanged(const FGameplayTag&, Int32 Count) {
        if (Count == 0 && IsActive() && mAttackWindow.IsValid()) CancelAbility();
    }

    void GA_MeleeSlash::RemoveAttackWindow() {
        // Removing the GE can broadcast Count == 0 synchronously. Disarm first.
        const auto Window = std::exchange(mAttackWindow, {});
        if (Window.IsValid()) GetAbilitySystemComponent()->RemoveActiveGameplayEffect(Window);
    }

    void GA_MeleeSlash::OnEndAbility(bool) {
        RemoveAttackWindow();
    }
```

`FindMeleeTargets`는 액터 정면 반각 60°와 거리 1.5 안의 ASC 보유 액터를 모두 찾는다. 장애물·팀 구분은 없다. `GetActivationSerial()`과 약한 참조로 피해 콜백에서 공격이 취소·재시작되거나 대상이 사라진 경우를 거른다.

스킬의 `EndAbility`와 `CancelAbility`는 `UGameplayAbility::EndInternal`에서 구독을 해제하고 실행 태그·차단 태그·자기가 켠 Bool을 회수한다. 일반 스킬은 반드시 종료 경로를 둔다.

### Start나 End가 오지 않을 때
검 공격은 Commit 직후 `GE_AttackWindow`를 자신에게 적용한다. 약 1.53초짜리 클립의 전이 시간을 포함해 **게임 시간 2.5초**를 허용한다. `State.AttackWindow`는 이 스킬의 제한 시간 전용 태그다. 다른 효과가 같은 태그를 유지하면 개수가 0이 되지 않으므로 공유하지 않는다.

`Source/Engine/Private/AbilitySystem/Examples/GE_Combat.cpp`

```cpp
    GE_AttackWindow::GE_AttackWindow() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        // Allow time for graph transitions around the 1.53 s attack clip.
        DurationMagnitude = FGameplayEffectMagnitude::Constant(2.5f);
        GrantedTags.AddTag(TAG_State_AttackWindow);
    }
```

- **정상 End**는 먼저 핸들을 비우고 GE를 제거한 뒤 `EndAbility()`를 호출한다. 제거 즉시 태그 개수 0을 통지하더라도 정상 종료를 취소로 처리하지 않는다.
- **진입 실패 또는 Notify 누락**으로 시간이 만료되면 `NewOrRemoved` 구독이 태그 개수 0을 받아 아직 활성인 공격을 취소한다. 기절 등으로 먼저 끝났을 때도 남은 GE는 정리한다.
- **재시도**는 비용·쿨다운 조건을 다시 만족해야 한다. 이미 준 피해와 지불한 마나는 유지된다. 그래프를 복구한 뒤 최초 Commit에서 3초가 지나면 F로 다시 공격할 수 있다.

다른 클립을 쓰면 제한 시간을 전이와 재생 길이에 맞춘다. Notify 자체에는 재생 ID가 없으므로 다른 클립의 이벤트가 새 Start 이후에 섞이지 않도록 그래프를 구성한다.

## 6 · 부여와 입력

**공통 · 부여와 조작은 별개다.** [ATestCharacter::BeginPlay](https://github.com/tiresomenist/GTLWeek15Team3/blob/2c0de771e36235fdb19635145dfdda08b3435570/Source/Engine/Private/ATestCharacter.cpp#L112)에서 스킬을 부여하고 [ATestCharacter::Input](https://github.com/tiresomenist/GTLWeek15Team3/blob/2c0de771e36235fdb19635145dfdda08b3435570/Source/Engine/Private/ATestCharacter.cpp#L142)에서 입력을 활성화 요청으로 바꾼다. **씬 전용**　표적도 같은 클래스로 스킬을 받지만 자동 빙의와 입력은 Player에만 설정했다.

### 스킬 부여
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

### 키 바인딩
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

**검 공격 예제 · 표적의 사망 확인하기**　새 PIE에서 Y를 빠르게 8회 누른 뒤 강화가 만료되기 전에 F로 명중시킨다. 공격력 100으로 체력이 0이 되면 표적의 [GA_Death](https://github.com/tiresomenist/GTLWeek15Team3/blob/2c0de771e36235fdb19635145dfdda08b3435570/Source/Engine/Private/AbilitySystem/Examples/GA_Death.cpp)가 시작된다. [UpdateAnimationParameters](https://github.com/tiresomenist/GTLWeek15Team3/blob/2c0de771e36235fdb19635145dfdda08b3435570/Source/Engine/Private/ATestCharacter.cpp#L465)에서 `State.Dead`가 `IsDead`로 전달되는지 확인한다.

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

**검 공격 예제 · 연출이 두 번 나오거나 안 나올 때**　Notify에는 이벤트 이름만 둔다. 타격음과 파티클을 시퀀스에도 넣으면 빗나가도 재생되거나 적중 시 중복될 수 있다. 체력이 줄었다면 [GameplayCueRegistry.cpp](https://github.com/tiresomenist/GTLWeek15Team3/blob/2c0de771e36235fdb19635145dfdda08b3435570/Source/Engine/Private/AbilitySystem/Examples/GameplayCueRegistry.cpp)의 등록과 [GC_Combat.cpp](https://github.com/tiresomenist/GTLWeek15Team3/blob/2c0de771e36235fdb19635145dfdda08b3435570/Source/Engine/Private/AbilitySystem/Examples/GC_Combat.cpp)의 에셋 경로를 확인한다. Player Lab에서는 1절의 파일 목록과 대조한다.

### Burst와 Looping 중 무엇을 쓸까?
| 형식 | 선택 기준 | 반응하는 이벤트 | 설정 필드 |
|---|---|---|---|
| `UGameplayCueNotify_Burst` | 타격음·섬광처럼 한 번 재생 | `Executed` 또는 `OnActive`마다 재생 | `BurstEffects` |
| `AGameplayCueNotify_Looping` | 기절 표시처럼 효과가 유지되는 동안 재생 | `OnActive` 또는 최초 `WhileActive`에서 시작, `Removed`에서 중지 | `ApplicationEffects`, `LoopingEffects`, `RemovalEffects` |

`WhileActive`는 매 프레임 호출되지 않는다. 주기 GE를 적용 즉시 실행하도록 설정하면 Burst는 `Executed`와 `OnActive`로 처음에 두 번 재생될 수 있다.

### 연결하는 세 단계
1. **GE에 태그 추가.** 4절의 `GE_Damage`처럼 `GameplayCues`에 `TAG_GameplayCue_Hit_Slash`를 넣는다. 상태를 부여하는 `GrantedTags`와 구분한다.
2. **같은 태그로 GC 정의.** 아래처럼 처리 클래스를 상속하고 생성자에서 `GameplayCueTag`와 파티클·소리 경로를 지정한다. 경로는 프로젝트 `Content` 기준이다.
3. **핸들러 등록.** `RegisterNativeGameplayCues`에서 해당 클래스를 `RegisterBurst` 또는 `RegisterLooping`으로 등록한다. 월드 매니저가 초기화할 때 이 함수를 호출한다.

`Source/Engine/Public/Engine/AbilitySystem/Examples/GC_Combat.h`

```cpp
#pragma once

#include "Engine/AbilitySystem/AGameplayCueNotify_Looping.h"
#include "Engine/AbilitySystem/UGameplayCueNotify_Burst.h"
#include "GC_Combat.generated.h"

namespace Engine {
    UCLASS()
    class GC_Hit_Slash : public UGameplayCueNotify_Burst {
        GENERATED_BODY()
    public:
        GC_Hit_Slash();
    };

    UCLASS()
    class GC_Status_Stun : public AGameplayCueNotify_Looping {
        GENERATED_BODY()
    public:
        GC_Status_Stun();
    };
}
```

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

**씬 전용 · ThirdPerson 템플릿 PIE 검증**　템플릿의 맵을 물리 런타임이 연결된 콘솔 PIE에서 열었다. D와 W 입력 중 매 프레임 Player가 카메라의 추적 대상이고 FollowCamera가 활성 상태인지 확인했다. 이동을 멈추고 카메라 지연이 해소되면 두 방향 모두 플레이어와 카메라가 같은 방향으로 2.625 월드 단위 이동했다. 액터 Notify와 ASC 이벤트를 각각 기록해 두 목록이 모두 Start → Hit → End 1회인지 검사했다. 정면 체력 80·마나 20·타격 파티클 1·음원 1을 확인했다. 기절 취소와 루프 종료, 강화 후 사망, 이동도 검사했다. 복수 적중은 플레이어 위치를 테스트에서 지정해 체력 80·80을 확인했다. 렌더 화면과 스피커 청감은 확인하지 않았다.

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

[단계별 커밋과 검증 기록](https://app.notion.com/p/42b4b0d64c34810f88e3e62555867643)
