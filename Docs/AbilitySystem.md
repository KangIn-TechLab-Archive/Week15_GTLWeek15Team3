# Player Lab에서 전투 GAS 체험하기

**처음 읽는다면 체험 → F 실행 흐름 → [강공격 만들기](#heavy) 순서로 읽자.** 구현 1~6단계는 필요한 코드를 찾을 때 펼친다.

**[실제 게임 개발은 여기서 시작 · 04 팀 협업 규칙](#team)**　공통 기반을 연결한 뒤 파트별 전투를 설계한다.

**먼저 F로 검 공격을 해 보자.** 정면 표적을 맞히면 마나와 표적 체력이 줄고 타격음이 난다. 다음으로 Focus와 Recovery를 사용해 공격력과 마나가 바뀌는 과정을 살펴본다. 표적 세 명은 반격하지 않는다.

Player Lab에서 F를 누르면 검 공격이 시작되고, Hit Notify 때 범위 안의 표적이 피해를 받는다. Output Log에서 Mana와 표적 Health를 확인하자. 플레이어의 ASC는 PlayerState가 소유하고, 움직이고 공격하는 Pawn은 Avatar다. 표적 세 명은 각자 로컬 ASC를 쓴다.

## 씬 열기

ThirdPerson 템플릿으로 만든 프로젝트에서 `Content/Maps/GAS_PlayerLab.masset`을 열고 PIE를 시작한다. 게임 뷰를 클릭하면 WASD로 이동하고 마우스로 시점을 돌릴 수 있다. 숫자는 **키보드 윗줄** 을 사용한다.

**체력·마나·공격력은 에디터 하단 Output Log에서 확인한다.** 씬의 안내판 다섯 개에는 조작과 기능만 적혀 있다. 실습 조건과 예상 수치는 아래 실습 표와 ‘선택 실습’에서 확인한다.

| 안내판 | 조작과 기능 |
| --- | --- |
| PLAYER LAB (PlayerState ASC) | WASD 이동 / 마우스 시점 / 숫자는 윗줄 / 결과는 Output Log |
| 01 검 공격 | [F] 검 공격 / [1] 공격력 강화 / [2] 나를 기절시켜 공격 끊기 |
| 02 강화와 회복 | [4] Focus 쌓기 / [5] 마나 회복 |
| 03 수치 관찰 | [3] Modifier 연산 비교 / [0] Base·Current 변화 보기 |
| 04 해제와 차단 | [6] 회복 중지 / [7] 회복 Ability 회수·재부여 / [8] 타격 Cue만 재생 / [9] Focus 차단 단계 전환 |

예상 수치는 새 PIE에서 Focus·PowerUp 없이 체력 100인 표적을 처음 맞히는 기준이다. 각 실습을 처음부터 재현하려면 PIE를 다시 시작한다.

## 첫 실습 · F로 공격하기

시작 위치에서 **F** 를 누른다. 마나가 30 → 20으로 줄고, 공격 동작이 시작된 지 약 0.38초 뒤 표적 체력이 100 → 80이 된다. 맞은 위치에서 파티클과 소리가 한 번 나온다. `[Hit]`는 이때 자동으로 뜨는 로그다.

Hit Notify 시점에 플레이어로부터 거리 1.5 이내, 정면 기준 좌우 60° 이내의 표적을 판정한다. 각 행은 초기 상태에서 표에 적힌 키만 사용한다.

| 조작 | 확인할 결과 |
| --- | --- |
| Single Target 앞에서 F | 표적 하나의 체력이 100 → 80이 된다. |
| Multi Target 두 표적 사이를 향해 약 1.2 거리에서 F | 두 표적의 체력이 각각 100 → 80이 된다. 마나는 10만 쓴다. |
| 표적을 등지고 F | 마나는 줄지만 표적 체력은 그대로이고 타격 Cue도 없다. |
| 1 → 바로 F | 5초 동안 공격력 +10. 첫 명중 후 표적 체력은 70이다. |
| F → 즉시 2 | 플레이어가 1초간 기절한다. 타격 전에 공격이 끊겨도 사용한 마나 10은 돌아오지 않는다. 피격 동작과 파티클이 나오고 표적 체력은 그대로다. |

F로 공격을 시작하면 CommitAbility에서 Cost 10을 지불하고 3초 Cooldown이 시작된다. Cooldown이 끝나도 마나가 Cost 10 미만이면 F를 누를 때 `CannotAffordCost`가 뜬다. 다음 실습의 Recovery로 마나를 회복할 수 있다.

## 두 번째 실습 · 강화하고 마나 회복하기

**Focus는 Player Lab에서 공격력을 높이고 마나 회복을 사용할 수 있게 하는 버프다.** 숫자 윗줄의 **4**를 누르면 `GE_Demo_Focus`가 플레이어에게 적용된다. **1**의 강화는 5초 뒤 끝나지만, Focus는 시간이 지나도 유지되는 Infinite Effect다.

**4를 누를 때마다 공격력이 5씩, 최대 3회까지 오른다.** 아래는 다른 강화 없이 체력 100인 표적을 F로 한 번 맞힌 결과다.

| 4 입력 횟수 | Focus Stack | 공격력 · F 피해량 | 표적의 남은 체력 |
| --- | --- | --- | --- |
| 0회 | 0 | 20 | 80 |
| 1회 | 1 | 25 | 75 |
| 2회 | 2 | 30 | 70 |
| 3회 이상 | 3 | 35 | 65 |

**로그의 Count가 왜 1일까?** 같은 플레이어에게 다시 적용하면 기존 Effect의 Stack만 늘어난다. `Demo.State.Focus` Tag는 한 번만 부여되므로 로그의 `Count`는 1이고 `Power`는 25 → 30 → 35로 오른다. AttackPower의 Base는 20 그대로이고 Current만 바뀐다.

**마나 회복은 1 Stack이면 충분하다.** Focus만 쌓아서는 마나가 차지 않는다. **5**를 눌러 Recovery를 시작해야 한다. Stack이 늘어도 회복량은 같고, F나 5를 써도 Focus는 소모되지 않는다.

**6**은 회복만 멈춘다. **9**로 Seal이 걸리면 Focus를 더 쌓을 수 없지만 기존 Stack은 남는다. Focus를 초기화하려면 PIE를 다시 시작한다.

### 한 번 쌓고 회복해 보기

**4 → F → 공격이 끝난 뒤 5** 순서로 누른다.

1. **4 · Focus**　공격력이 20 → 25가 된다. 최대 3회까지 쌓이며 실습에서는 PIE를 다시 시작하면 초기화된다.
2. **F · 검 공격**　한 번 강화한 상태라면 정면 표적의 체력은 100 → 75, 마나는 30 → 20이 된다.
3. **5 · Recovery**　Focus가 있어야 한다. 1·2·3초에 각각 `min(5, MaxMana - Mana)`만큼 회복한다. 공격 한 번 뒤라면 마나는 20 → 25 → 30 → 30이다. 회복 중에는 새 공격을 시작할 수 없다.

기절과 회복은 같은 파티클을 사용한다. 회복 여부는 `Recovering`과 `Mana` 로그로 확인한다.

**회복은 언제 멈출까?**　회복을 시작하는 행동이 **Gameplay Ability** 이고, 1초마다 마나를 채우는 규칙이 **Gameplay Effect(GE)** 다.

- **7 · Ability 회수**　새 회복을 시작할 수 없지만 진행 중인 회복은 계속된다. 다시 누르면 Ability를 재부여한다.
- **6 · GE 제거**　Recovery만 끝난다. Focus와 이미 회복한 마나는 남는다.

## 선택 실습

<details>
<summary>키별 조작과 기대 결과 · Modifier, Stacking, Ability 회수, Cue, Loose Tag</summary>

각 행은 새 PIE, 공격력 20, Focus·PowerUp 없음, 첫 명중 기준이다.

| 키 | 해 볼 일 | 확인할 결과 |
| --- | --- | --- |
| 0 | Base Value와 Current Value 변경 관찰 | 두 값이 바뀌는 순서와 GE 추가·제거 로그가 나온 뒤 공격력이 복원된다. |
| 3 | Modifier 연산 6종 비교 | 같은 Base Value에서 연산 조합별 Current Value가 출력된다. |
| 4를 네 번 → 5 → 6 | 중첩 후 회복 중지 | 공격력 25 → 30 → 35 → 35. 6을 눌러도 Focus Count 1과 공격력 35는 유지된다. |
| 5 → 4 → F 직후 5 | Recovery의 시작 조건과 공격 취소 | 처음에는 TagsMissing. Focus를 얻은 뒤에는 진행 중인 공격을 취소하고 회복한다. |
| 4 → 5 → F | 회복 중 공격 요청 | TagsBlocked가 뜬다. |
| 4 → 7 → 5 → 7 → 5 | Ability 회수·재부여 | NotGranted를 확인한 뒤 다시 부여하면 Success가 뜬다. |
| 8 | 타격 Cue만 실행 | 플레이어 위치에 파티클과 소리가 나온다. 체력과 마나는 그대로다. |
| 9 → 4 → 9 → 4 → 9 → 4 | Loose Tag로 Focus 적용 차단 | 9를 누를 때마다 Sealed Count가 0 → 1 → 2 → 0으로 바뀐다. 1과 2에서는 새 Focus만 차단하고 기존 Focus는 유지한다. |

</details>

<details>
<summary>로그 예시와 실습 초기화</summary>

- 0과 3은 Base 20이며 Focus·PowerUp 등 활성 AttackPower Modifier가 없어야 한다. 0은 Sealed·사망 중에도 실행할 수 없다. Current가 20 → 25 → 30 → 25로 변한 뒤 Base가 20 → 21이 되면 Current도 25 → 26이 된다. 마지막에는 두 값 모두 20으로 돌아온다.
- 3의 결과는 AddBase 45, MultiplyAdditive 40, DivideAdditive 10, MultiplyCompound 45, AddFinal 40, Override 50이다. AddBase와 AddFinal은 같은 +10을 ×1.5 전후에 적용한다.
- 회복은 시작·종료 소리와 몸에 붙는 파티클로 표시한다. 기존 에셋을 재사용해 기절과 같은 파티클이 나오지만 기절 상태는 아니다.
- 6은 Recovery만 해제한다. Focus, Cooldown, Sealed, Ability 부여 여부까지 초기화하려면 PIE를 다시 시작한다.

</details>

---

# F를 누르면 GAS는 무엇을 할까?

**입력은 Ability를 요청하고, Ability는 공격의 순서를 정한다.** 캐릭터의 Ability와 상태를 관리하는 컴포넌트를 **ASC(Ability System Component)** 라고 한다. F를 누르면 ASC가 캐릭터에게 부여된 **Gameplay Ability** 중 검 공격을 찾아 실행한다. 검 공격의 로직은 `GA_Demo_MeleeSlash`에 정의되어 있다.

검 공격 Ability가 마나를 지불하고 공격 동작을 요청하면 애니메이션 그래프가 검을 휘두르는 동작을 재생한다. 타격 시점이 되면 애니메이션이 **Notify** 라는 신호를 보내고, Ability는 그 순간 공격 범위 안에 어떤 표적이 있는지 판정한다.

Ability는 맞은 표적에게만 피해 **Gameplay Effect** 를 적용한다. 이 Effect로 표적의 체력 **Attribute** 가 줄고, 타격 **Gameplay Cue** 가 적중 위치에서 소리와 파티클을 재생한다.

그래서 빗나간 공격도 마나를 쓴다. **Cost를 확정하는 시점과 피해를 적용하는 시점이 다르기 때문** 이다.

---

# 전투 GAS 구현 순서

앞에서는 F를 누른 뒤의 실행 순서를 살펴봤다. 코드를 작성할 때는 Ability가 사용할 **Attribute와 Tag → Effect → Cue** 를 먼저 정의한다. 그다음 **Ability** 에서 언제 누구에게 Effect를 적용할지 정하고, 캐릭터와 애니메이션을 연결한다.

1. [AttributeSet과 Gameplay Tag 정의하기](#step-1)
2. [Gameplay Effect로 수치와 상태 변경하기](#step-2)
3. [Gameplay Cue로 소리와 파티클 연결하기](#step-3)
4. [Ability에서 앞의 정의를 연결하기](#step-4)
5. [캐릭터에 Ability를 부여하고 입력 연결하기](#step-5)
6. [애니메이션 그래프와 Notify 연결하기](#step-6)

**검 공격을 처음 만든다면**　1\~6단계를 순서대로 읽는다. **코드 보기**를 펼치면 파일 경로와 실제 소스가 나온다. `Demo`가 붙은 클래스와 `Demo.*` Tag는 실습용이다.

**강화·회복을 구현한다면**　2-4\~2-6에서 GE의 조건과 수명을, 3-3에서 Looping Cue를, 4-5에서 Ability 종료를, 5-4에서 상태 관찰과 해제를 읽는다.

<details>
<summary>구현 파일 빠르게 찾기</summary>

헤더는 `Source/Engine/Public/Engine/AbilitySystem/`, 구현은 `Source/Engine/Private/AbilitySystem/` 아래에 있다.

| 찾을 내용 | 파일 |
| --- | --- |
| Tag 선언·등록 | `GameplayTags.h/.cpp` |
| 체력·마나·피해 처리 | `Examples/UDemoAttributeSet.h/.cpp` |
| 검 공격과 사망 | `Examples/GA_Demo_MeleeSlash.h/.cpp`, `Examples/GA_Demo_Death.h/.cpp` |
| 기본 GE·Cue | `Examples/GE_Demo.h/.cpp`, `Examples/GC_Demo.h/.cpp` |
| 확장 실습 · Focus·Recovery·Execution·숫자 키 | `Examples/DemoPlayerLab.h/.cpp` |
| Cue 등록 | `Examples/GameplayCueRegistry.cpp` |
| 캐릭터 초기화·입력·그래프 변수 | `Source/Engine/Private/ATestCharacter.cpp` |

</details>

<a id="step-1"></a>

## 1단계 · AttributeSet과 Gameplay Tag 정의하기

### 1-1 · Attribute — 캐릭터의 수치 정의하기

**왜 AttributeSet을 만들까?**

검 공격은 플레이어의 공격력을 읽고 마나를 쓰며, 맞은 표적의 체력을 줄인다. GAS가 어떤 수치를 읽고 바꿀 수 있는지, 그 값에 어떤 제한을 둘지 한 클래스에 정의한 것이 **AttributeSet** 이다.

플레이어와 표적은 같은 `UDemoAttributeSet` 클래스를 쓰지만 각자의 ASC가 별도 인스턴스를 갖는다. 그래서 체력을 0 이상으로 유지하는 규칙은 공유해도, 표적이 맞았을 때 플레이어의 체력은 줄지 않는다.

**아래 코드는 이 순서로 읽는다.**

1. `UDemoAttributeSet.h`에서 `UAttributeSet`을 상속하고 `UCLASS`를 붙인다. `UPROPERTY`로 선언한 `FGameplayAttributeData mHealth`가 체력을 저장하고, `ATTRIBUTE_ACCESSORS`가 읽기·변경 함수를 만든다.
2. `UDemoAttributeSet.cpp`에서 값의 범위를 제한하고 피해를 받은 뒤 체력과 사망 여부를 처리한다.
3. 5단계에서 캐릭터의 ASC에 `InitAttributeSet<UDemoAttributeSet>()`을 호출해 이 수치들을 사용할 수 있게 한다.

기존 Attribute만 쓰는 새 Ability라면 같은 AttributeSet을 재사용한다.

<details>
<summary>코드 보기 · UDemoAttributeSet.h · Attribute와 접근 함수 선언</summary>

`Source/Engine/Public/Engine/AbilitySystem/Examples/UDemoAttributeSet.h`

```cpp
#pragma once

#include "Engine/AbilitySystem/UAttributeSet.h"
#include "UDemoAttributeSet.generated.h"

namespace Engine {
    UCLASS()
    class UDemoAttributeSet : public Engine::UAttributeSet {
        GENERATED_BODY()

    public:
        ATTRIBUTE_ACCESSORS(UDemoAttributeSet, Health)
        ATTRIBUTE_ACCESSORS(UDemoAttributeSet, MaxHealth)
        ATTRIBUTE_ACCESSORS(UDemoAttributeSet, Mana)
        ATTRIBUTE_ACCESSORS(UDemoAttributeSet, MaxMana)
        ATTRIBUTE_ACCESSORS(UDemoAttributeSet, AttackPower)
        ATTRIBUTE_ACCESSORS(UDemoAttributeSet, Damage)

        void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
        void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const override;
        void PostAttributeBaseChange(const FGameplayAttribute& Attribute, float Old, float Value) const override;
        void PostAttributeChange(const FGameplayAttribute& Attribute, float Old, float Value) override;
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

</details>

<details>
<summary>코드 보기 · UDemoAttributeSet.cpp · 값 제한과 피해·사망 처리</summary>

`Source/Engine/Private/AbilitySystem/Examples/UDemoAttributeSet.cpp`

```cpp
#include "Engine/AbilitySystem/Examples/UDemoAttributeSet.h"

#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AActor.h"
#include "Core/Log/Log.h"
#include <algorithm>

namespace Engine {
    namespace {
        DEFINE_LOG_CATEGORY_STATIC(LogDemoAttributes, Log, All);
    }

    void UDemoAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) {
        PreAttributeBaseChange(Attribute, NewValue);
    }

    void UDemoAttributeSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const {
        if (Attribute == GetHealthAttribute()) {
            NewValue = std::clamp(NewValue, 0.f, std::max(0.f, GetMaxHealth()));
        } else if (Attribute == GetManaAttribute()) {
            NewValue = std::clamp(NewValue, 0.f, std::max(0.f, GetMaxMana()));
        } else if (Attribute == GetAttackPowerAttribute()) {
            NewValue = std::max(0.f, NewValue);
        }
    }

    void UDemoAttributeSet::PostAttributeBaseChange(const FGameplayAttribute& Attribute, float Old, float Value) const {
        const auto* ASC = GetOwningAbilitySystemComponent();
        if (Attribute == GetAttackPowerAttribute() && ASC && ASC->HasMatchingGameplayTag(TAG_Demo_State_Inspecting)) {
            MACAW_LOG(LogDemoAttributes, Log, "[PlayerLab][0] Base {} -> {}", Old, Value);
        }
    }

    void UDemoAttributeSet::PostAttributeChange(const FGameplayAttribute& Attribute, float Old, float Value) {
        const auto* ASC = GetOwningAbilitySystemComponent();
        if (Attribute == GetAttackPowerAttribute() && ASC && ASC->HasMatchingGameplayTag(TAG_Demo_State_Inspecting)) {
            MACAW_LOG(LogDemoAttributes, Log, "[PlayerLab][0] Current {} -> {}", Old, Value);
        }
    }

    void UDemoAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) {
        if (Data.EvaluatedAttribute != GetDamageAttribute()) {
            return;
        }
        const float Damage = GetDamage();
        InitDamage(0.f);
        const float Before = GetHealth();
        SetHealth(Data.Target.GetNumericAttributeBase(GetHealthAttribute()) - Damage);
        // A Health change delegate may itself have delivered lethal damage.
        if (Before > 0 && GetHealth() <= 0 && Data.Target.IsPlaying() &&
            !Data.Target.HasMatchingGameplayTag(TAG_Demo_State_Dead)) {
            FGameplayEventData Event;
            Event.Instigator = Data.EffectSpec.Instigator;
            Event.Target = CoreUObject::MakeObjectRef(Data.Target.GetAvatarActor());
            Event.EventMagnitude = Damage;
            Data.Target.HandleGameplayEvent(TAG_Demo_Event_Death, Event);
        }
    }
}
```

</details>

**Base Value와 Current Value**

`FGameplayAttributeData`는 Attribute 하나에 대해 **Base Value** 와 **Current Value** 두 값을 저장한다.

- **Base Value** 는 일시적인 강화나 약화를 빼고 저장하는 값이다. 마나를 쓰거나 피해를 받으면 Base Value 자체가 바뀐다.
- **Current Value** 는 Base Value에 지금 적용 중인 Effect와 값 제한을 반영한 값이다. 공격할 때 읽는 공격력이나 체력 바에 표시하는 체력이 여기에 해당한다.

아래는 새 PIE에서 공격력 20에 PowerUp 하나만 적용한 예다. **`AddBase`의 Base는 Attribute의 Base Value를 뜻하지 않는다.** 어느 값을 바꿀지는 Duration Policy와 Period가 결정한다.

| 공격력 | Base Value | Current Value |
| --- | --- | --- |
| 처음 | 20 | 20 |
| 1을 눌러 공격력 +10 | 20 | 30 |
| 5초 뒤 강화 만료 | 20 | 20 |

**Health를 읽고 바꾸는 네 가지 함수**

**멤버는 `mHealth`, 매크로 인자는 `Health`로 쓴다.** `m`은 엔진에서 데이터 멤버에 붙이는 접두사다. `ATTRIBUTE_ACCESSORS(UDemoAttributeSet, Health)`는 `Health`로 `GetHealth()` 같은 함수 이름을 만들고, 멤버를 참조할 때는 `m`을 자동으로 붙인다. 인자에 `mHealth`를 넣으면 `mmHealth`를 찾게 되어 컴파일이 실패한다.

이 매크로 한 줄로 아래 네 함수를 만든다. 마나나 공격력을 추가할 때도 같은 함수를 일일이 작성할 필요가 없다.

| 하고 싶은 일 | 쓰는 함수 |
| --- | --- |
| 체력 바에 현재 체력 표시 | `GetHealth()` |
| 회복 Effect가 바꿀 Attribute 지정 | `GetHealthAttribute()` |
| 플레이 중 기본 체력 변경 | `SetHealth(Value)` |
| 처음에 Base Value와 Current Value 설정 | `InitHealth(Value)` |

`GetHealth()`는 **숫자** 를, `GetHealthAttribute()`는 **Attribute 식별자** 를 돌려준다. 지속 Effect가 적용 중이면 Current Value는 Base Value와 다를 수 있다.

**값이 바뀌기 전과 후**

**Pre에서는 저장할 값을 조정한다. Post에서는 이미 바뀐 값에 반응한다.** 함수 이름에 `Base`가 있으면 Base Value를, 없으면 Current Value를 다룬다.

| 시점 | 함수 | 하는 일 |
| --- | --- | --- |
| Base Value 저장 전 | `PreAttributeBaseChange` | 새 Base Value를 조정한다. 예를 들어 마나가 0 아래로 내려가지 않게 한다. |
| Base Value 저장 후 | `PostAttributeBaseChange` | 이전 Base Value와 새 Base Value를 받는다. 일시적인 강화는 제외하고 기본 공격력이 달라졌을 때 반응할 수 있다. |
| Current Value 저장 전 | `PreAttributeChange` | Effect를 반영한 새 Current Value를 조정한다. 예를 들어 체력이 최대 체력을 넘지 않게 한다. |
| Current Value 저장 후 | `PostAttributeChange` | 이전 Current Value와 새 Current Value를 받는다. 체력이 처음 30% 아래로 내려간 순간을 감지할 수 있다. |

Base Value를 바꾸면 ASC가 Base Value를 먼저 저장하고 Current Value를 다시 계산한다. **Post는 해당 값이 실제로 달라졌을 때만** 호출된다. 위의 공격력 강화와 만료에서는 Current Value만 달라진다.

**데모는 네 함수를 모두 재정의한다.** 두 Pre는 범위를 제한하고 두 Post는 달라진 값을 관찰한다. PostAttributeBaseChange는 Current Value 재계산 전에 호출된다. 관찰 코드는 5-4에 있다.

**Effect 실행 후 · PostGameplayEffectExecute**

Gameplay Effect 클래스는 변경 규칙을 정의하고, ASC가 Effect를 적용한다. **PostGameplayEffectExecute는 Effect가 Attribute 변경을 실행한 뒤 호출되는 후처리 함수다.**

예를 들어 이 데모에서는 Health의 Base Value에서 피해량을 뺀 뒤 `GetHealth()`로 **현재 체력(Current Value)** 을 읽는다. 체력이 양수에서 0이 되면 `Demo.Event.Death`를 보내 사망 처리를 시작한다.

5초 동안 공격력이 오르는 강화처럼 Current Value만 바뀌는 경우에는 이 함수가 호출되지 않는다.

---

### 1-2 · Tag — Ability·상태·Event에 이름 붙이기

**왜 Gameplay Tag를 만들까?**

F 입력은 ‘검 공격을 실행해 달라’고 요청한다. ASC가 여러 Ability 중 검 공격을 찾으려면 입력 코드와 Ability가 같은 이름을 써야 한다. 이때 둘을 연결하는 이름이 **Gameplay Tag** 다.

Player Lab의 모든 Tag는 `Demo.`로 시작하고 C++ 변수는 `TAG_Demo_`로 시작한다. 실제 게임용 Tag는 별도로 정의한다. 기존 프로젝트의 공격 시퀀스도 6단계의 새 Notify 이름으로 바꿔야 한다.

**어디에 추가할까?** 이 엔진에서는 기존 `GameplayTags.h`와 `GameplayTags.cpp`의 `namespace Engine` 안에 한 줄씩 추가하면 된다. 아래는 검 공격에 이미 등록된 Tag다.

<details>
<summary>코드 보기 · 공격 Tag 선언과 정의</summary>

`Source/Engine/Public/Engine/AbilitySystem/GameplayTags.h`

```cpp
    DECLARE_GAMEPLAY_TAG(TAG_Demo_Ability_Attack_Melee);
```

`Source/Engine/Private/AbilitySystem/GameplayTags.cpp`

```cpp
    DEFINE_GAMEPLAY_TAG(TAG_Demo_Ability_Attack_Melee, "Demo.Ability.Attack.Melee");
```

</details>

**두 인자는 각각 무엇일까?**

| 코드에 적은 이름 | 의미 |
| --- | --- |
| `TAG_Demo_Ability_Attack_Melee` | C++에서 이 Tag를 참조할 때 쓰는 **변수 이름** 이다. 헤더의 선언과 cpp의 정의에서 이름이 같아야 한다. |
| `"Demo.Ability.Attack.Melee"` | GAS에 등록되는 **Tag 이름** 이다. 문자열로 조회하거나 에셋에 Tag를 입력할 때 이 표기를 쓴다. |

`DECLARE_GAMEPLAY_TAG`는 다른 파일에서도 변수를 쓸 수 있게 **선언** 한다. `DEFINE_GAMEPLAY_TAG`는 변수를 한 곳에서 **정의** 하고 두 번째 인자의 문자열을 등록 대상으로 넣는다.

변수 이름의 `_`는 C++ 이름을 읽기 쉽게 붙인 것이다. **Tag의 계층은 문자열의 점(.)이 정한다.** `Demo.Ability.Attack.Melee`의 부모는 `Demo.Ability.Attack`이다. 그래서 검 공격 하나를 요청할 때는 하위 Tag를, 기절 시 공격들을 묶어 취소할 때는 부모 Tag를 쓸 수 있다.

**Parent와 Child는 어느 방향으로 일치할까?**

검 공격은 공격의 한 종류다. 따라서 검 공격을 갖고 있으면 ‘공격인가?’에 답할 수 있다. 반대로 공격이라는 정보만으로는 검 공격인지 알 수 없다.

아래에서 Parent는 `Demo.Ability.Attack`, Child는 `Demo.Ability.Attack.Melee`다.

| Container에 직접 넣은 Tag | 조회하는 Tag | HasTag | HasTagExact |
| --- | --- | --- | --- |
| Child | Parent | true | false |
| Parent | Child | false | false |
| Child | Child | true | true |

단일 Tag도 같은 방향이다. `Child.MatchesTag(Parent)`는 true, `Parent.MatchesTag(Child)`는 false다. `MatchesTagExact`는 두 Tag가 같을 때만 true다.

<details>
<summary>코드 보기 · Parent와 Child 양방향 조회 검사</summary>

`Tests/GAS/GASChecks.cpp`

```cpp
        const FGameplayTag Parent = TAG_Demo_Ability_Attack;
        const FGameplayTag Child = TAG_Demo_Ability_Attack_Melee;
        FGameplayTagContainer OnlyChild, OnlyParent;
        OnlyChild.AddTag(Child);
        OnlyParent.AddTag(Parent);
        if (!OnlyChild.HasTag(Parent) || OnlyParent.HasTag(Child) ||
            OnlyChild.HasTagExact(Parent) || !OnlyChild.HasTagExact(Child) ||
            !Child.MatchesTag(Parent) || Parent.MatchesTag(Child) ||
            Child.MatchesTagExact(Parent)) return false;
```

</details>

**어디에 붙은 Tag를 조회하는지도 중요하다.** `AbilityTags`는 Ability의 분류다. 캐릭터가 공격 중인지 알고 싶으면 `ASC->HasMatchingGameplayTag(TAG_Demo_State_Attacking)`으로 ASC가 현재 보유한 상태를 확인한다. 이 조회도 Parent를 포함한다. 반면 `ListenForGameplayEvent`는 등록한 Event Tag와 정확히 일치할 때만 콜백을 호출한다.

**등록한 Tag를 검 공격에 어떻게 연결할까?**

1. **Ability에 이름 붙이기**　`GA_Demo_MeleeSlash` 생성자에서 `AbilityTags.AddTag(TAG_Demo_Ability_Attack_Melee)`를 호출한다.
2. **캐릭터에게 부여하기**　`OnPlayerStateReady`에서 `ASC->GiveAbility(GA_Demo_MeleeSlash::StaticClass())`를 호출한다.
3. **입력에서 요청하기**　F를 누르면 `ASC->TryActivateAbilityByTag(TAG_Demo_Ability_Attack_Melee)`를 호출한다. ASC는 부여받은 Ability 중 이 Tag와 일치하는 것을 찾아 실행을 시도한다.

Tag가 이미 등록돼 있다면 사용하는 cpp에서 `Engine/AbilitySystem/GameplayTags.h`를 include하고 변수를 그대로 쓴다.

<details>
<summary>Tag를 별도 헤더와 cpp로 나누고 싶다면</summary>

새 헤더에서 `Engine/AbilitySystem/FGameplayTag.h`를 include하고 변수를 선언한다. 새 cpp에서 그 헤더를 include하고 같은 namespace에 변수를 한 번만 정의한다. 사용하는 코드에서도 새 헤더를 include한다.

새 cpp가 빌드되고 최종 실행 파일에 링크되어야 Registry가 Tag를 수집한다. 별도 등록 함수는 호출하지 않는다.

</details>

**Player Lab에서 쓰는 다른 Tag**

| Tag | 쓰는 곳 |
| --- | --- |
| `Demo.Ability.Attack.Melee` | F 입력이 검 공격 Ability를 찾는다. |
| `Demo.State.Stunned` | 기절 중 공격을 막고 피격 동작을 요청한다. |
| `Demo.Event.Attack.Hit` | 애니메이션이 Ability에 타격 시점을 알린다. |
| `Demo.Data.Damage` | Ability가 계산한 피해량을 Effect에 전달한다. |
| `Demo.GameplayCue.Hit.Slash` | 피해 Effect가 타격 Cue를 찾는다. |

예를 들어 공격 시퀀스의 Notify 이름에는 `Demo.Event.Attack.Hit`을 입력한다. C++에서 이 신호를 기다릴 때는 `TAG_Demo_Event_Attack_Hit`을 쓴다.

**Tag의 유무와 Count는 언제 구분할까?**

- `HasAny`는 조건 중 하나라도 일치하는지, `HasAll`은 모두 일치하는지 검사한다. 기본 계층 조회는 Child에서 Parent 방향으로 일치한다.
- GE와 함께 끝나야 하는 상태는 `GrantedTags`에 넣는다. 코드가 직접 수명을 관리하려면 `AddLooseGameplayTag`와 `RemoveLooseGameplayTag`를 짝지어 쓴다.
- `NewOrRemoved`는 Count가 0과 양수 사이를 오갈 때만 알린다. `AnyCountChange`는 1 → 2도 알린다. 5-4에서 Recovery와 Sealed의 구독 코드를 비교한다.

<a id="step-2"></a>

## 2단계 · Gameplay Effect로 수치와 상태 변경하기

**왜 Gameplay Effect를 만들까?**

검 공격은 시작할 때 마나를 쓰고, 맞혔을 때 표적의 체력을 줄인다. 이 두 규칙을 별도의 **Gameplay Effect(GE)** 로 정의하면 다른 Ability도 같은 Cost나 피해 처리를 사용할 수 있다. 어떤 GE를 언제 누구에게 적용할지는 4단계에서 정한다.

### 2-1 · Modifier로 바꿀 Attribute와 수치 정하기

`GE_Demo.h`에 `UGameplayEffect`를 상속한 클래스를 선언하고, `GE_Demo.cpp`의 생성자에서 설정한다. 먼저 `GE_Demo_SlashCost`와 `GE_Demo_Damage`의 `Modifiers.push_back`을 비교해 보자.

<details>
<summary>코드 보기 · Cost, Cooldown, 피해 Effect 설정</summary>

`Source/Engine/Public/Engine/AbilitySystem/Examples/GE_Demo.h`

```cpp
    UCLASS()
    class GE_Demo_Damage : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_Damage();
    };
```

`Source/Engine/Private/AbilitySystem/Examples/GE_Demo.cpp`

```cpp
    GE_Demo_Damage::GE_Demo_Damage() {
        Modifiers.push_back({UDemoAttributeSet::GetDamageAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::SetByCaller(TAG_Demo_Data_Damage)});
        GameplayCues.push_back(TAG_Demo_GameplayCue_Hit_Slash);
    }

    GE_Demo_SlashCost::GE_Demo_SlashCost() {
        Modifiers.push_back({UDemoAttributeSet::GetManaAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::Constant(-10.0f)});
    }

    GE_Demo_SlashCooldown::GE_Demo_SlashCooldown() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        DurationMagnitude = FGameplayEffectMagnitude::Constant(3.0f);
        GrantedTags.AddTag(TAG_Demo_Cooldown_Attack_Slash);
    }
```

</details>

**Modifier 하나는 세 가지를 정한다.**

| 순서 | 마나 Cost에 넣은 값 | 뜻 |
| --- | --- | --- |
| 어느 Attribute인가? | `GetManaAttribute()` | 변경할 Attribute의 식별자다. |
| 어떤 연산을 할까? | `EGameplayModOp::AddBase` | 이 Instant GE에서는 Base Value에 수치를 더한다. |
| 얼마를 적용할까? | `Constant(-10.0f)` | 마나가 30이면 20이 된다. |

**두 번째 인자 · 어떤 연산을 고를까?**

`EGameplayModOp`에는 6가지 연산이 있다. 아래는 Base Value가 20일 때, 주기 없이 유지되는 GE로 Current Value를 계산하는 예다. 각 행은 독립된 예시다.

| 연산 | 언제 쓰나? | 계산 예 |
| --- | --- | --- |
| `AddBase` | 배율을 적용하기 전에 고정 수치를 더한다. | +10과 ×2 → (20 + 10) × 2 = 60 |
| `MultiplyAdditive` | 배율의 증가분을 합쳐 한 번 곱한다. | ×1.5 두 개 → 20 × (1 + 0.5 + 0.5) = 40 |
| `DivideAdditive` | 나눌 배율의 증가분을 합쳐 한 번 나눈다. | ÷1.5 두 개 → 20 ÷ (1 + 0.5 + 0.5) = 10 |
| `MultiplyCompound` | 각 배율을 연달아 곱한다. | ×1.5 두 개 → 20 × 1.5 × 1.5 = 45 |
| `AddFinal` | 배율 계산이 끝난 뒤 고정 수치를 더한다. | ×2와 +10 → 20 × 2 + 10 = 50 |
| `Override` | 다른 Modifier의 계산 결과를 지정한 값으로 대체한다. | +10과 ×2가 있어도 Override가 50이면 50 |

**Override가 끝나면 어떻게 될까?** 공격력 20에 +10 강화가 남아 있다면 Current Value는 30이다. 여기에 1초 동안 50으로 Override하면 **30 → 50 → 30** 이 된다. 여러 Override가 겹치면 가장 최근에 추가된 활성 GE가 우선한다. AttributeSet의 값 제한은 여전히 적용된다.

<details>
<summary>Instant GE나 Periodic GE에서도 같은 방식으로 계산할까?</summary>

이 경우에는 실행할 때마다 각 Modifier를 Base Value에 순서대로 적용한다. `AddBase`와 `AddFinal`은 모두 덧셈이고 두 Multiply 연산은 모두 곱셈이다. `DivideAdditive`는 나눗셈이다. `Override`는 그 시점의 Base Value를 지정한 값으로 바꾼다. GE가 끝나도 이전 Base Value로 자동 복원되지 않는다.

연산 선언은 `UGameplayEffect.h`, 실행은 `UAbilitySystemComponent_Effects.cpp`, 지속 Modifier 계산은 `UAbilitySystemComponent_Time.cpp`에서 확인할 수 있다.

</details>

**`AddBase`의 Base는 Attribute의 Base Value를 뜻하지 않는다.** 어느 값을 바꿀지는 Duration Policy와 Period가 결정한다.

| 같은 AddBase를 쓰는 GE | 설정 | 새 PIE에서의 변화 |
|---|---|---|
| `GE_Demo_PowerUp` | HasDuration, Period 0, +10 | 공격력 Base 20 유지, Current 20 → 30 → 20 |
| `GE_Demo_SlashCost` | Instant, −10 | 마나 Base 30 → 20, Current도 20으로 재계산 |

### 2-2 · Magnitude — 숫자를 어디서 가져올까?

Modifier를 읽을 때는 **Attribute → 연산 → Magnitude** 순으로 본다. Magnitude는 그 연산에 넣을 숫자다. 같은 1.5도 AddBase에서는 +1.5, MultiplyCompound에서는 ×1.5라는 뜻이다.

| 선택 | 언제 쓰나? | 예 |
| --- | --- | --- |
| `Constant(Value)` | GE를 정의할 때 숫자를 정할 수 있다. | 검 공격의 마나 Cost는 항상 −10이다. |
| `SetByCaller(Tag)` | 적용하는 쪽에서 이번 숫자를 결정한다. | 명중할 때마다 공격력의 Current Value를 피해량으로 보낸다. |

**GE와 Spec을 구분하자.** GE 클래스의 기본 객체는 여러 캐릭터가 공유하는 규칙이다. Spec은 한 번 적용할 때 쓰는 데이터다. 같은 검 공격을 써도 플레이어마다 공격력이 다르므로 피해량은 Spec에 넣는다.

<details>
<summary>코드 보기 · ① GE가 요구하는 키와 ② Ability가 채우는 값</summary>

`Source/Engine/Private/AbilitySystem/Examples/GE_Demo.cpp`

```cpp
    GE_Demo_Damage::GE_Demo_Damage() {
        Modifiers.push_back({UDemoAttributeSet::GetDamageAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::SetByCaller(TAG_Demo_Data_Damage)});
        GameplayCues.push_back(TAG_Demo_GameplayCue_Hit_Slash);
    }
```

`Source/Engine/Private/AbilitySystem/Examples/GA_Demo_MeleeSlash.cpp`

```cpp
        const float Power = ASC->GetNumericAttribute(UDemoAttributeSet::GetAttackPowerAttribute());
```

`Source/Engine/Private/AbilitySystem/Examples/GA_Demo_MeleeSlash.cpp`

```cpp
            auto Spec = MakeOutgoingGameplayEffectSpec(GE_Demo_Damage::StaticClass());
            Spec.SetSetByCallerMagnitude(TAG_Demo_Data_Damage, Power * mDamageMultiplier);
            Spec.HitLocation = Target->GetActorLocation();
            Spec.bHasHitLocation = true;
            ASC->ApplyGameplayEffectSpecToTarget(Spec, TargetASC);
```

</details>

1. **요청**　`GetDamageAttribute()`는 표적에서 바꿀 Attribute를 지정한다. `SetByCaller(TAG_Demo_Data_Damage)`는 숫자를 꺼낼 키를 지정한다.
2. **전달**　`OnAttackHit`가 공격력을 읽고 `Spec.SetSetByCallerMagnitude(TAG_Demo_Data_Damage, Power * mDamageMultiplier)`로 저장한다. 공격력이 30이면 이번 Spec의 `Demo.Data.Damage` 값이 30이다.
3. **적용**　표적 ASC가 GE의 Modifier를 계산할 때 동일한 키로 30을 찾아 표적의 `Damage`에 더한다. 이후 AttributeSet의 `PostGameplayEffectExecute`가 체력에 반영한다.

<details>
<summary>코드 보기 · ③ 엔진이 같은 Tag로 저장하고 읽는 부분</summary>

`Source/Engine/Private/AbilitySystem/UGameplayEffect.cpp`

```cpp
    void FGameplayEffectSpec::SetSetByCallerMagnitude(const FGameplayTag& Tag, float Value) {
        if (Tag.IsValid()) SetByCallerMagnitudes.insert_or_assign(Tag.GetTagName(), Value);
    }
```

`Source/Engine/Private/AbilitySystem/UGameplayEffect.cpp`

```cpp
    bool FGameplayEffectMagnitude::Evaluate(const FGameplayEffectSpec& Spec, float& Out) const {
        if (!ValidMagnitude(*this)) return false;
        if (mType == EType::SetByCaller) {
            const auto It = Spec.SetByCallerMagnitudes.find(mSetByCallerTag.GetTagName());
            if (It == Spec.SetByCallerMagnitudes.end() || !std::isfinite(It->second)) return false;
            Out = It->second;
        } else {
            Out = mValue;
        }
        return true;
    }
```

`Source/Engine/Private/AbilitySystem/UAbilitySystemComponent_Effects.cpp`

```cpp
        Core::TArray<float> Magnitudes(Mods.size());
        for (size_t I = 0; I < Mods.size(); ++I) {
            if (!FindAttributeSetFor(Mods[I].Attribute) ||
                !Mods[I].ModifierMagnitude.Evaluate(Spec, Magnitudes[I])) return false;
        }
```

</details>

`insert_or_assign`와 `find`는 모두 Tag 이름을 키로 쓴다. 여기서는 Parent가 일치해도 대체할 수 없다. 키가 빠졌거나 숫자가 유한하지 않으면 `Evaluate`가 실패한다. **이 키가 ASC에 상태로 부여되지는 않는다.**

**현재 지원 범위**　Constant는 내부에서 ScalableFloat로 저장하지만 현재 구현은 입력한 숫자 그대로 사용한다. Level에 따라 자동으로 커지지 않는다. Level별 피해량이 필요하면 계산한 수치를 Spec에 넣거나 Execution에서 계산한다.

### 2-3 · Duration Policy — 언제까지 유지할까?

| DurationPolicy | 선택 기준 | 제거·만료 후 |
| --- | --- | --- |
| `Instant` | 마나 Cost·피해처럼 한 번 실행한다. 기본 설정이다. | Base Value 변경은 남고 활성 GE는 남지 않는다. |
| `HasDuration` | Cooldown·기절·강화처럼 정해진 시간만 유지한다. | 양수인 `DurationMagnitude`초가 지나면 제거된다. |
| `Infinite` | 자세·장비처럼 해제 시점을 코드에서 정한다. | Handle이나 Granted Tag로 제거할 때까지 유지된다. |

**Duration은 수명, Period는 실행 간격이다.** 지속 GE에서 Period가 0이면 Modifier가 Current Value 계산에 참여하고 제거될 때 보정이 빠진다. Period가 양수면 매 주기마다 Base Value 변경을 실행한다. 이미 회복한 마나는 GE가 끝나도 남는다.

<details>
<summary>코드 보기 · 공격 제한 시간 Effect</summary>

`Source/Engine/Private/AbilitySystem/Examples/GE_Demo.cpp`

```cpp
    GE_Demo_AttackWindow::GE_Demo_AttackWindow() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        // Allow time for graph transitions around the 1.53 s attack clip.
        DurationMagnitude = FGameplayEffectMagnitude::Constant(2.5f);
        GrantedTags.AddTag(TAG_Demo_State_AttackWindow);
    }
```

</details>

<details>
<summary>코드 보기 · 강화와 기절 Effect</summary>

`Source/Engine/Private/AbilitySystem/Examples/GE_Demo.cpp`

```cpp
    GE_Demo_Stun::GE_Demo_Stun() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        DurationMagnitude = FGameplayEffectMagnitude::Constant(1.0f);
        GrantedTags.AddTag(TAG_Demo_State_Stunned);
        CancelAbilityTags.AddTag(TAG_Demo_Ability_Attack);
        GameplayCues.push_back(TAG_Demo_GameplayCue_Status_Stun);
    }

    GE_Demo_PowerUp::GE_Demo_PowerUp() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        DurationMagnitude = FGameplayEffectMagnitude::Constant(5.0f);
        Modifiers.push_back({UDemoAttributeSet::GetAttackPowerAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::Constant(10.0f)});
    }
```

</details>

`GE_Demo_SlashCooldown`은 3초 동안 다음 사용을 막는다. `GE_Demo_AttackWindow`는 현재 공격이 끝나지 않을 때를 대비한 2.5초 제한이다. 정상 종료 시에는 AttackWindow만 먼저 제거한다.

Periodic GE는 만료 시각과 같은 시점의 실행을 제외한다. `bExecutePeriodicEffectOnApplication`의 기본은 true다.

### 2-4 · Granted Tags — 누가 언제 어떤 Tag를 갖게 될까?

`GrantedTags`에 넣은 Tag는 GE가 유지되는 동안 **대상 ASC** 가 보유한다. GE가 끝나면 그 GE가 더한 Count만 빠진다. 다른 GE도 같은 Tag를 주고 있다면 마지막 Count가 0이 될 때까지 상태는 유지된다.

<details>
<summary>코드 보기 · Focus와 Recovery의 Duration, Tag, Stacking</summary>

`Source/Engine/Private/AbilitySystem/Examples/DemoPlayerLab.cpp`

```cpp
    GE_Demo_Focus::GE_Demo_Focus() {
        ConfigurePower(*this, EGameplayModOp::AddBase, 5.f);
        StackingType = EGameplayEffectStackingType::AggregateByTarget;
        StackLimitCount = 3;
        GrantedTags.AddTag(TAG_Demo_State_Focus);
        ApplicationTagRequirements.IgnoreTags.AddTag(TAG_Demo_State_Sealed);
        ApplicationTagRequirements.IgnoreTags.AddTag(TAG_Demo_State_Dead);
    }
```

`Source/Engine/Private/AbilitySystem/Examples/DemoPlayerLab.cpp`

```cpp
    GE_Demo_Recovery::GE_Demo_Recovery() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        DurationMagnitude = FGameplayEffectMagnitude::Constant(3.25f);
        Period = 1.f;
        bExecutePeriodicEffectOnApplication = false;
        Execution = UDemoManaExecution::StaticClass();
        AssetTags.AddTag(TAG_Demo_Effect_Recovery);
        ApplicationTagRequirements.RequireTags.AddTag(TAG_Demo_State_Focus);
        GrantedTags.AddTag(TAG_Demo_State_Recovering);
        BlockAbilityTags.AddTag(TAG_Demo_Ability_Attack);
        GameplayCues.push_back(TAG_Demo_GameplayCue_Recovery);
    }
```

</details>

| 필드 | 무엇을 정하나? | 데모 예 |
| --- | --- | --- |
| `AssetTags` | GE 자체를 분류한다. | `Demo.Effect.Recovery`는 대상 ASC가 보유하지 않는다. |
| `GrantedTags` | 활성 GE가 대상에게 부여하는 상태다. | `Demo.State.Recovering`이 있으면 회복 중이다. |
| `ApplicationTagRequirements` | 적용할 때 대상의 RequireTags를 모두 요구하고 IgnoreTags는 하나라도 있으면 거부한다. | Focus가 있어야 Recovery를 적용한다. Sealed가 있으면 Focus를 새로 받지 못한다. |
| `BlockAbilityTags` | 유지 중에 시작할 수 없는 Ability를 고른다. | Recovery가 `Demo.Ability.Attack` 아래 공격의 시작을 막는다. |
| `CancelAbilityTags` | 적용 시 이미 실행 중인 Ability를 취소한다. | 기절 GE가 진행 중인 공격을 끊는다. |
| `GameplayCues` | Cue Manager가 재생할 Cue를 지정한다. | 피해 GE에 베기 Cue를 연결한다. |

**조건은 적용 시점에 검사한다.** Sealed가 생겨도 기존 Focus가 자동으로 제거되지는 않는다. 이 엔진의 Instant GE에는 GrantedTags·BlockAbilityTags·Period·Stacking을 설정할 수 없다.

### 2-5 · Stacking과 제거 — 같은 GE가 다시 들어오면?

- `None`은 적용마다 별도 Handle과 만료 시각을 갖는다. 공격력 +10 강화 두 개가 서로 다른 시점에 끝날 수 있다.
- `AggregateByTarget`은 같은 대상의 같은 GE를 한 Handle로 묶는다. 재적용하면 시작 시각을 갱신하고 `StackLimitCount`까지만 쌓는다. Focus는 Stack당 +5, 최대 3이다. Stack이 3이어도 이 GE가 부여하는 Focus Tag의 Count는 1이다.

`RemoveActiveGameplayEffect(Handle, 1)`은 Stack을 하나 줄인다. 두 번째 인자를 생략하면 해당 Handle 전체를 제거한다. 여러 GE를 상태별로 해제하려면 `RemoveActiveEffectsWithGrantedTags`를 쓴다.

**적용 성공과 Handle은 다르다.** Instant는 성공해도 활성 Handle이 없다. 성공 여부가 필요하면 Apply 함수의 `OutApplied`를 사용한다. 지속 GE는 반환된 Handle로 나중에 제거할 수 있다.

<details>
<summary>코드 보기 · 6가지 연산을 조합하고 Handle로 원상 복구하기</summary>

`Source/Engine/Private/AbilitySystem/Examples/DemoPlayerLab.cpp`

```cpp
        void ConfigurePower(UGameplayEffect& GE, EGameplayModOp Op, float Magnitude) {
            GE.DurationPolicy = EGameplayEffectDurationType::Infinite;
            GE.Modifiers.push_back({UDemoAttributeSet::GetAttackPowerAttribute(), Op,
                                    FGameplayEffectMagnitude::Constant(Magnitude)});
        }
```

`Source/Engine/Private/AbilitySystem/Examples/DemoPlayerLab.cpp`

```cpp
        void CompareModifiers(UAbilitySystemComponent& ASC) {
            const auto Power = UDemoAttributeSet::GetAttackPowerAttribute();
            auto Sample = [&](const char* Name, const CoreUObject::UClass* First, const CoreUObject::UClass* Second) {
                const auto A = ASC.ApplyGameplayEffectSpecToSelf(ASC.MakeOutgoingSpec(First));
                const auto B = ASC.ApplyGameplayEffectSpecToSelf(ASC.MakeOutgoingSpec(Second));
                MACAW_LOG(LogPlayerLab, Log, "[PlayerLab][3] {} Base={} Current={}",
                    Name, ASC.GetNumericAttributeBase(Power), ASC.GetNumericAttribute(Power));
                ASC.RemoveActiveGameplayEffect(B);
                ASC.RemoveActiveGameplayEffect(A);
            };
            Sample("AddBase", GE_Demo_AddBase::StaticClass(), GE_Demo_MultiplyAdditive::StaticClass());
            Sample("MultiplyAdditive", GE_Demo_MultiplyAdditive::StaticClass(), GE_Demo_MultiplyAdditive::StaticClass());
            Sample("DivideAdditive", GE_Demo_DivideAdditive::StaticClass(), GE_Demo_DivideAdditive::StaticClass());
            Sample("MultiplyCompound", GE_Demo_MultiplyCompound::StaticClass(), GE_Demo_MultiplyCompound::StaticClass());
            Sample("AddFinal", GE_Demo_AddFinal::StaticClass(), GE_Demo_MultiplyAdditive::StaticClass());
            Sample("Override", GE_Demo_Override::StaticClass(), GE_Demo_MultiplyAdditive::StaticClass());
            MACAW_LOG(LogPlayerLab, Log, "[PlayerLab][3] Restored={}", ASC.GetNumericAttribute(Power));
        }
```

`Source/Engine/Private/AbilitySystem/Examples/DemoPlayerLab.cpp`

```cpp
    GE_Demo_AddBase::GE_Demo_AddBase() {
        ConfigurePower(*this, EGameplayModOp::AddBase, 10.f);
    }
    GE_Demo_MultiplyAdditive::GE_Demo_MultiplyAdditive() {
        ConfigurePower(*this, EGameplayModOp::MultiplyAdditive, 1.5f);
    }
    GE_Demo_DivideAdditive::GE_Demo_DivideAdditive() {
        ConfigurePower(*this, EGameplayModOp::DivideAdditive, 1.5f);
    }
    GE_Demo_MultiplyCompound::GE_Demo_MultiplyCompound() {
        ConfigurePower(*this, EGameplayModOp::MultiplyCompound, 1.5f);
    }
    GE_Demo_AddFinal::GE_Demo_AddFinal() {
        ConfigurePower(*this, EGameplayModOp::AddFinal, 10.f);
    }
    GE_Demo_Override::GE_Demo_Override() {
        ConfigurePower(*this, EGameplayModOp::Override, 50.f);
    }
```

</details>

### 2-6 · Execution — 적용 시점에 직접 계산하려면?

Ability가 이미 계산한 숫자를 넘길 때는 SetByCaller를 쓴다. 반면 매 주기마다 **대상의 최신 값** 을 다시 읽어야 한다면 `UGameplayEffectExecutionCalculation`을 상속하고 GE의 `Execution`에 지정한다.

<details>
<summary>코드 보기 · 마나 부족분을 다시 계산해 Modifier 반환하기</summary>

`Source/Engine/Private/AbilitySystem/Examples/DemoPlayerLab.cpp`

```cpp
    void UDemoManaExecution::Execute(const FGameplayEffectSpec&, UAbilitySystemComponent*,
                                     UAbilitySystemComponent& Target, FOutput& Out) const {
        const auto* Stats = Target.GetAttributeSet<UDemoAttributeSet>();
        if (!Stats || Target.HasMatchingGameplayTag(TAG_Demo_State_Dead)) return;
        const float Gain = std::clamp(Stats->GetMaxMana() - Stats->GetMana(), 0.f, 5.f);
        Out.Modifiers.push_back({UDemoAttributeSet::GetManaAttribute(), EGameplayModOp::AddBase,
                                 FGameplayEffectMagnitude::Constant(Gain)});
        MACAW_LOG(LogPlayerLab, Log, "[PlayerLab][Recovery] Gain={}", Gain);
    }
```

</details>

Recovery는 3.25초 동안 1초 간격으로 실행된다. `bExecutePeriodicEffectOnApplication = false`라서 1·2·3초에 실행한다. true면 적용 직후에도 한 번 실행한다.

회복량은 `min(5, MaxMana - Mana)`다. `Execute`는 부족한 마나를 0\~5로 제한해 `Out.Modifiers`에 담는다. ASC가 반환된 Modifier를 적용한다. 최대 마나가 30이고 현재 28이면 이번 회복량은 2다. 이 방식으로 대상의 방어력에 따라 피해량을 계산할 수도 있다.

<a id="step-3"></a>

## 3단계 · Gameplay Cue로 소리와 파티클 연결하기

**왜 Gameplay Cue를 따로 만들까?**

검을 휘둘러도 빗나가면 적중음이 나면 안 된다. 피해 GE에 **Gameplay Cue** 를 연결하면 GE를 적용한 표적에서만 소리와 파티클을 재생할 수 있다. 따라서 타격음만 바꿀 때는 피해 계산 코드를 건드릴 필요가 없다.

### 3-1 · 한 번 재생할지, 상태가 끝날 때까지 유지할지 고르기

`GC_Demo.h`에서 수명에 맞는 클래스를 상속하고, `GC_Demo.cpp`에서 `GameplayCueTag`와 에셋을 설정한다.

<details>
<summary>코드 보기 · Burst와 Looping 클래스 및 에셋 설정</summary>

`Source/Engine/Public/Engine/AbilitySystem/Examples/GC_Demo.h`

```cpp
#pragma once

#include "Engine/AbilitySystem/AGameplayCueNotify_Looping.h"
#include "Engine/AbilitySystem/UGameplayCueNotify_Burst.h"
#include "GC_Demo.generated.h"

namespace Engine {
    UCLASS()
    class GC_Demo_Hit_Slash : public UGameplayCueNotify_Burst {
        GENERATED_BODY()
    public:
        GC_Demo_Hit_Slash();
    };

    UCLASS()
    class GC_Demo_Status_Stun : public AGameplayCueNotify_Looping {
        GENERATED_BODY()
    public:
        GC_Demo_Status_Stun();
    };
}
```

`Source/Engine/Private/AbilitySystem/Examples/GC_Demo.cpp`

```cpp
#include "Engine/AbilitySystem/Examples/GC_Demo.h"
#include "Engine/AbilitySystem/GameplayTags.h"

namespace Engine {
    GC_Demo_Hit_Slash::GC_Demo_Hit_Slash() {
        GameplayCueTag = TAG_Demo_GameplayCue_Hit_Slash;
        BurstEffects.ParticleTemplatePath = "Particles/P_HitSlash.masset";
        BurstEffects.SoundPath = "Audio/HitSlash.wav";
    }

    GC_Demo_Status_Stun::GC_Demo_Status_Stun() {
        GameplayCueTag = TAG_Demo_GameplayCue_Status_Stun;
        LoopingEffects.ParticleTemplatePath = "Particles/P_Stun.masset";
        LoopingEffects.bAttachToTarget = true;
    }
}
```

</details>

| 상황 | 상속할 클래스 | 데모에서 읽을 필드 |
| --- | --- | --- |
| 적중 순간 한 번 | `UGameplayCueNotify_Burst` | `BurstEffects`에 타격 파티클과 소리를 지정한다. |
| 기절 동안 유지 | `AGameplayCueNotify_Looping` | `LoopingEffects`에 기절 파티클을 지정하고 `bAttachToTarget`을 켠다. |

`ParticleTemplatePath`와 `SoundPath`는 프로젝트의 `Content/` 기준이다. 타격 Cue는 Spec의 `HitLocation`에서 재생한다. 기절 Cue는 캐릭터를 따라가며 기절 GE가 제거되면 방출을 멈춘다.

소리는 `SoundPath`와 `Volume`으로 설정한다. 유지 중 반복 재생할 소리는 LoopingEffects의 `bLoopSound`를 켠다. 캐릭터가 움직여도 파티클이 따라와야 하면 `bAttachToTarget`을 켠다.

### 3-2 · GE와 Cue 클래스를 연결하기

GE에 적힌 Tag로 어떤 클래스를 실행할지 Cue Manager가 알 수 있도록 `GameplayCueRegistry.cpp`에 등록한다.

<details>
<summary>코드 보기 · RegisterNativeGameplayCues</summary>

`Source/Engine/Private/AbilitySystem/Examples/GameplayCueRegistry.cpp`

```cpp
#include "Engine/AbilitySystem/UGameplayCueManager.h"
#include "Engine/AbilitySystem/Examples/DemoPlayerLab.h"
#include "Engine/AbilitySystem/Examples/GC_Demo.h"

namespace Engine {
    void RegisterNativeGameplayCues(UGameplayCueManager& Manager) {
        Manager.RegisterBurst(GC_Demo_Hit_Slash::StaticClass());
        Manager.RegisterLooping(GC_Demo_Status_Stun::StaticClass());
        Manager.RegisterLooping(GC_Demo_Recovery::StaticClass());
    }
}
```

</details>

1. `GE_Demo_Damage`의 `GameplayCues`에 `TAG_Demo_GameplayCue_Hit_Slash`를 넣는다.
2. `GC_Demo_Hit_Slash`의 `GameplayCueTag`에 같은 Tag를 지정한다.
3. `RegisterNativeGameplayCues`에서 `RegisterBurst`로 클래스를 등록한다. 기절처럼 지속되는 Cue는 `RegisterLooping`을 쓴다.

Looping은 OnActive 또는 최초 WhileActive에서 시작하고 Removed에서 멈춘다. WhileActive는 매 프레임 호출되지 않는다. 적용 즉시 실행하는 주기 GE의 Burst는 OnActive와 Executed로 두 번 재생될 수 있다.

### 3-3 · 시작·유지·종료를 나누거나 Cue만 호출하기

**수명이 다른 세 구간**　Recovery는 시작할 때 소리를 내고, 회복 중에는 파티클을 캐릭터에 붙이며, 끝날 때 다시 소리를 낸다.

<details>
<summary>코드 보기 · Recovery의 세 구간과 직접 실행</summary>

`Source/Engine/Private/AbilitySystem/Examples/DemoPlayerLab.cpp`

```cpp
    GC_Demo_Recovery::GC_Demo_Recovery() {
        GameplayCueTag = TAG_Demo_GameplayCue_Recovery;
        ApplicationEffects.SoundPath = "Audio/HitSlash.wav";
        LoopingEffects.ParticleTemplatePath = "Particles/P_Stun.masset";
        LoopingEffects.bAttachToTarget = true;
        RemovalEffects.SoundPath = "Audio/HitSlash.wav";
    }
```

`Source/Engine/Private/AbilitySystem/Examples/DemoPlayerLab.cpp`

```cpp
        if (Pressed('8')) {
            ASC.ExecuteGameplayCue(TAG_Demo_GameplayCue_Hit_Slash);
            MACAW_LOG(LogPlayerLab, Log, "[PlayerLab][8] Cue only");
        }
```

</details>

| 필드 | 실행 시점 |
| --- | --- |
| `ApplicationEffects` | 활성화 시 한 번 |
| `LoopingEffects` | 활성 상태 동안 유지 |
| `RemovalEffects` | 만료하거나 직접 제거할 때 한 번 |

Burst는 Executed 또는 OnActive에 반응한다. Looping은 같은 활성 GE의 주기 실행마다 새로 생성되지 않는다. `ExecuteGameplayCue`는 GE 없이 Burst를 직접 실행한다. 위치를 지정하지 않으면 대상 위치를 쓴다. 이 호출만으로 체력이 바뀌거나 지속 상태가 생기지 않는다.

피해가 들어갔는데 Cue가 없다면 GE와 GC의 Tag, Registry 등록, 프로젝트의 에셋 경로 순서로 확인한다.

<a id="step-4"></a>

## 4단계 · Ability에서 앞의 정의를 연결하기

**Gameplay Ability는 무엇을 결정할까?**

여기서 1\~3단계의 정의를 하나의 검 공격으로 연결한다. **Gameplay Ability(GA)** 는 공격을 시작할 조건, 공격력을 읽을 시점, 피해 GE를 보낼 대상과 공격을 끝낼 시점을 정한다.

### 4-1 · 생성자에 사용 조건 지정하기

`GA_Demo_MeleeSlash.h`에서 `UGameplayAbility`를 상속한다. `.cpp`의 생성자에는 매번 같은 규칙을 두고, `ActivateAbility`에는 공격할 때마다 실행할 로직을 둔다.

<details>
<summary>코드 보기 · GA_Demo_MeleeSlash.h · 콜백과 실행 상태</summary>

`Source/Engine/Public/Engine/AbilitySystem/Examples/GA_Demo_MeleeSlash.h`

```cpp
#pragma once

#include "Engine/AbilitySystem/UGameplayAbility.h"
#include "GA_Demo_MeleeSlash.generated.h"

namespace Engine {
    UCLASS()
    class GA_Demo_MeleeSlash : public UGameplayAbility {
        GENERATED_BODY()
    public:
        GA_Demo_MeleeSlash();
        void ActivateAbility(const FGameplayEventData* TriggerEventData) override;

    protected:
        // Start 이후 첫 Hit에서 호출하는 공격별 판정. 알림 구독과 한 동작당 한 번의 실행 보장은 부모, 대상 선택과 적용할 피해 효과는 각 공격의 책임
        virtual void ApplyMeleeHit();
        // 타격 순간 공격자의 위치·정면을 기준으로 사거리와 각도 안의 ASC 보유 액터 수집. 몬스터 여부와 최종 타깃 수는 호출부에서 결정
        Core::TArray<CoreUObject::TObjectRef<AActor>> FindMeleeTargets(float Range, float HalfAngleDegrees) const;
        // 능력마다 재생을 요청할 애님 그래프 Bool 이름. 기본 베기는 WantsAttack, 필드 잽은 WantsJab 사용
        Core::FString mAttackVariable{"WantsAttack"};
        float mDamageMultiplier{1.f};

    private:
        void OnEndAbility(bool bWasCancelled) override;
        void OnAttackWindowChanged(const FGameplayTag&, Int32 Count);
        void RemoveAttackWindow();
        void OnAttackStart(const FGameplayEventData&);
        void OnAttackHit(const FGameplayEventData&);
        void OnAttackEnd(const FGameplayEventData&);

        float mRange{1.5f};
        float mHalfAngleDegrees{60.f};
        FActiveGameplayEffectHandle mAttackWindow;
        bool mStarted{};
        bool mHitDone{};
    };
}
```

</details>

<details>
<summary>코드 보기 · GA_Demo_MeleeSlash.cpp · 생성자와 ActivateAbility</summary>

`Source/Engine/Private/AbilitySystem/Examples/GA_Demo_MeleeSlash.cpp`

```cpp
    GA_Demo_MeleeSlash::GA_Demo_MeleeSlash() {
        AbilityTags.AddTag(TAG_Demo_Ability_Attack_Melee);
        ActivationOwnedTags.AddTag(TAG_Demo_State_Attacking);
        ActivationBlockedTags.AddTag(TAG_Demo_State_Stunned);
        ActivationBlockedTags.AddTag(TAG_Demo_State_Dead);
        BlockAbilitiesWithTag.AddTag(TAG_Demo_Ability_Attack);
        CostGameplayEffectClass = GE_Demo_SlashCost::StaticClass();
        CooldownGameplayEffectClass = GE_Demo_SlashCooldown::StaticClass();
    }

    void GA_Demo_MeleeSlash::ActivateAbility(const FGameplayEventData*) {
        mStarted = false;
        mHitDone = false;
        const Uint64 Serial = GetActivationSerial();
        if (!CommitAbility()) {
            if (GetActivationSerial() == Serial) EndAbility();
            return;
        }
        const auto Window = ApplyGameplayEffectToOwner(GE_Demo_AttackWindow::StaticClass());
        // An effect callback may already have cancelled or restarted this skill.
        if (!IsActive() || GetActivationSerial() != Serial) {
            GetAbilitySystemComponent()->RemoveActiveGameplayEffect(Window);
            return;
        }
        if (!Window.IsValid() || !GetAbilitySystemComponent()->HasMatchingGameplayTag(TAG_Demo_State_AttackWindow)) {
            CancelAbility();
            return;
        }
        mAttackWindow = Window;
        ListenForGameplayTagChanged(TAG_Demo_State_AttackWindow, EGameplayTagEventType::NewOrRemoved,
                                    &GA_Demo_MeleeSlash::OnAttackWindowChanged);
        // 그래프에 재생을 요청하기 전에 세 알림을 먼저 구독. 클립은 달라도 시작·타격·종료는 같은 GAS 이벤트로 수신
        ListenForGameplayEvent(TAG_Demo_Event_Attack_Start, &GA_Demo_MeleeSlash::OnAttackStart);
        ListenForGameplayEvent(TAG_Demo_Event_Attack_Hit, &GA_Demo_MeleeSlash::OnAttackHit);
        ListenForGameplayEvent(TAG_Demo_Event_Attack_End, &GA_Demo_MeleeSlash::OnAttackEnd);
        if (!SetAnimationStateBool(mAttackVariable, true)) {
            MACAW_LOG(LogSlash, Warning, "Melee attack requires animation graph Bool '{}'.", mAttackVariable);
            EndAbility();
        }
    }
```

</details>

| 생성자에서 설정하는 필드 | 검 공격에서의 의미 |
| --- | --- |
| `AbilityTags` | 이 Ability에 `Demo.Ability.Attack.Melee`라는 이름을 붙인다. |
| `ActivationOwnedTags` | 실행 중인 동안 캐릭터 ASC가 `Demo.State.Attacking`을 보유한다. |
| `ActivationBlockedTags` | 캐릭터가 기절했거나 사망했다면 이 공격의 시작을 막는다. |
| `BlockAbilitiesWithTag` | 이 공격을 실행 중이면 `Demo.Ability.Attack`에 속한 다른 공격의 시작을 막는다. |
| `CostGameplayEffectClass` · `CooldownGameplayEffectClass` | 2단계에서 정의한 마나 Cost와 Cooldown GE를 지정한다. |

**시작 차단과 실행 취소는 별개다.** 기절 중에 F를 누르면 `ActivationBlockedTags`가 시작을 막는다. 이미 검을 휘두르는 중에 기절하면 기절 GE의 `CancelAbilityTags`가 공격을 취소한다.

### 4-2 · ActivateAbility에서 공격 시작하기

1. `mStarted`와 `mHitDone`을 초기화한다. 같은 캐릭터가 Ability 인스턴스를 다음 공격에서도 재사용하기 때문이다.
2. `CommitAbility()`로 Cost와 Cooldown을 다시 검사하고 확정한다. 실패하면 공격을 끝낸다.
3. `ApplyGameplayEffectToOwner`로 자신에게 `GE_Demo_AttackWindow`를 적용한다. 반환된 Handle을 보관해 이번 공격의 GE만 제거할 수 있게 한다.
4. Start·Hit·End를 받을 콜백을 등록한 뒤 `WantsAttack`을 켠다. 그래프가 이 요청을 읽고 공격 동작을 재생한다.

이때 마나는 줄고 Cooldown이 시작된다. 표적 체력은 아직 그대로다. 피해를 주는 코드는 다음 콜백에 있다.

**Cost를 새로 만들 때**　기본 CheckCost는 각 AddBase Modifier에 대해 Current Value + Magnitude가 음수인지 검사한다. 같은 자원을 여러 번 차감하면 개별 검사만 하므로 하나로 합산한다. Cooldown은 GE가 부여하는 Tag로 판단하므로 두 Ability가 같은 Tag를 쓰면 대기 시간을 공유한다.

### 4-3 · OnAttackHit에서 표적마다 피해 적용하기

`OnAttackStart`가 시작을 기록한 뒤 첫 Hit만 처리한다. 같은 Hit가 두 번 와도 `mHitDone`이 중복 처리를 막는다.

<details>
<summary>코드 보기 · FindMeleeTargets의 거리와 방향 판정</summary>

`Source/Engine/Private/AbilitySystem/Examples/GA_Demo_MeleeSlash.cpp`

```cpp
    Core::TArray<CoreUObject::TObjectRef<AActor>> GA_Demo_MeleeSlash::FindMeleeTargets(
        float Range, float HalfAngleDegrees) const {
        Core::TArray<CoreUObject::TObjectRef<AActor>> Targets;
        const auto* Actor = GetAvatarActor();
        if (!Actor || !Actor->GetWorld()) return Targets;
        const FVector Origin = Actor->GetActorLocation();
        const FVector Forward = Actor->GetActorTransform().mRotation.ForwardVector();
        const float MinDot = std::cos(HalfAngleDegrees * std::numbers::pi_v<float> / 180.f);
        for (const auto* Level : Actor->GetWorld()->GetActiveLevels()) {
            if (!Level) continue;
            for (const auto& Other : Level->GetActors()) {
                if (Other.get() == Actor || !UAbilitySystemComponent::Find(Other.get())) continue;
                const FVector Delta = Other->GetActorLocation() - Origin;
                const float Distance = Delta.Length();
                if (Distance <= Range && Forward.Dot(Delta) >= MinDot * Distance) {
                    Targets.push_back(CoreUObject::MakeObjectRef(Other.get()));
                }
            }
        }
        return Targets;
    }
```

</details>

`FindMeleeTargets`는 자신을 제외한 ASC 보유 액터 중 거리 1.5 이내, 정면 기준 좌우 60° 이내의 대상을 찾는다. 위치와 방향으로 판정하므로 무기 콜라이더는 필요 없다. 아군·사망 대상·벽을 거르는 규칙은 데모에 없다.

<details>
<summary>코드 보기 · Start, Hit, End 콜백과 표적별 Spec 적용</summary>

`Source/Engine/Private/AbilitySystem/Examples/GA_Demo_MeleeSlash.cpp`

```cpp
    void GA_Demo_MeleeSlash::OnAttackStart(const FGameplayEventData&) {
        mStarted = true;
        // Start는 클립이 이미 시작됐다는 신호. 다음 상태 전환에서 같은 공격을 다시 고르지 않도록 일회성 재생 요청 해제
        SetAnimationStateBool(mAttackVariable, false);
    }

    void GA_Demo_MeleeSlash::OnAttackHit(const FGameplayEventData&) {
        if (!mStarted || mHitDone) {
            return;
        }
        // 피해 적용 중 구독자 코드가 동기적으로 다시 실행될 수 있으므로 대상 조회보다 먼저 이번 활성화의 Hit를 소비. 빗맞은 뒤의 중복 알림도 차단
        mHitDone = true;
        const Uint64 Serial = GetActivationSerial();
        ApplyMeleeHit();
        // 피해 콜백이 능력을 취소하거나 같은 능력을 새로 시작할 수 있으므로 원래 활성화가 살아 있을 때만 판정 완료 통지
        // Resolved는 타격 시도의 처리 완료를 뜻하므로 적중 대상이 없는 휘두르기도 포함
        if (IsActive() && GetActivationSerial() == Serial && GetAbilitySystemComponent()->IsPlaying()) {
            SendGameplayEvent(TAG_Demo_Event_Attack_Resolved, {});
        }
    }

    void GA_Demo_MeleeSlash::ApplyMeleeHit() {
        // 기본 베기는 부채꼴 안 각 대상에 데모 공격력 기반 효과 적용. 잽은 이 함수만 재정의해 단일 대상에 공통 캐릭터 피해 적용
        auto* ASC = GetAbilitySystemComponent();
        const Uint64 Serial = GetActivationSerial();
        const float Power = ASC->GetNumericAttribute(UDemoAttributeSet::GetAttackPowerAttribute());
        for (const auto& Ref : FindMeleeTargets(mRange, mHalfAngleDegrees)) {
            // A target's damage callbacks may cancel us or destroy another target.
            if (!IsActive() || !ASC->IsPlaying() || GetActivationSerial() != Serial) break;
            auto* Target = Ref.Get();
            auto* TargetASC = UAbilitySystemComponent::Find(Target);
            if (!TargetASC || !TargetASC->IsPlaying()) continue;
            auto Spec = MakeOutgoingGameplayEffectSpec(GE_Demo_Damage::StaticClass());
            Spec.SetSetByCallerMagnitude(TAG_Demo_Data_Damage, Power * mDamageMultiplier);
            Spec.HitLocation = Target->GetActorLocation();
            Spec.bHasHitLocation = true;
            ASC->ApplyGameplayEffectSpecToTarget(Spec, TargetASC);
        }
    }

    void GA_Demo_MeleeSlash::OnAttackEnd(const FGameplayEventData&) {
        if (!mStarted) return;
        const Uint64 Serial = GetActivationSerial();
        RemoveAttackWindow();
        if (IsActive() && GetActivationSerial() == Serial) EndAbility();
    }

    void GA_Demo_MeleeSlash::OnAttackWindowChanged(const FGameplayTag&, Int32 Count) {
        if (Count == 0 && IsActive() && mAttackWindow.IsValid()) CancelAbility();
    }

    void GA_Demo_MeleeSlash::RemoveAttackWindow() {
        // Removing the GE can broadcast Count == 0 synchronously. Disarm first.
        const auto Window = std::exchange(mAttackWindow, {});
        if (Window.IsValid()) GetAbilitySystemComponent()->RemoveActiveGameplayEffect(Window);
    }

    void GA_Demo_MeleeSlash::OnEndAbility(bool) {
        RemoveAttackWindow();
    }
```

</details>

| OnAttackHit에서 읽을 코드 | 앞 단계와의 연결 |
| --- | --- |
| `GetNumericAttribute(UDemoAttributeSet::GetAttackPowerAttribute())` | 1단계에서 정의한 공격력의 Current Value를 읽는다. Hit 전에 강화가 만료되면 그 보정은 빠진다. Focus가 남아 있다면 그 보정은 포함된다. |
| `MakeOutgoingGameplayEffectSpec(GE_Demo_Damage::StaticClass())` | 찾은 표적마다 2단계 피해 GE의 Spec을 새로 만든다. |
| `SetSetByCallerMagnitude(TAG_Demo_Data_Damage, Power * mDamageMultiplier)` | 공격력에 피해 배율(기본 1)을 곱해 같은 키로 전달한다. `HitLocation`에는 해당 표적의 위치를 넣는다. |
| `ApplyGameplayEffectSpecToTarget(Spec, TargetASC)` | 대상 ASC에 GE를 적용한다. 표적의 AttributeSet이 피해를 체력에 반영하고, GE에 연결한 3단계 Cue가 재생된다. |

### 4-4 · 정상 종료와 취소 처리하기

- **End를 받으면** `OnAttackEnd`가 제한 시간 GE를 제거하고 `EndAbility()`를 호출한다.
- **Start나 End가 누락되면** 2.5초 뒤 `Demo.State.AttackWindow`의 Count가 0이 된다. 아직 실행 중이면 `CancelAbility()`를 호출한다.
- **두 경로 모두** `UGameplayAbility::EndInternal`에서 구독과 실행 중 Tag를 정리한다. 이미 지불한 마나와 Cooldown은 유지된다.

**Gameplay Event를 쓰는 두 방법**　검 공격은 이미 실행 중이므로 `ListenForGameplayEvent`로 Hit를 기다린다. 사망 Ability는 `AbilityTriggers`에 `Demo.Event.Death`를 지정해 Event가 왔을 때 새로 시작한다.

<details>
<summary>응용 · 체력이 0이 되면 사망 Ability 실행하기</summary>

체력이 양수에서 0으로 바뀌면 표적이 자신에게 `Demo.Event.Death`를 보낸다. 이 Event로 시작한 `GA_Demo_Death`가 `Demo.State.Dead`를 유지하고 캐릭터는 이를 읽어 그래프의 `IsDead`를 갱신한다.

<details>
<summary>코드 보기 · 사망 Event와 Ability</summary>

`Source/Engine/Private/AbilitySystem/Examples/UDemoAttributeSet.cpp`

```cpp
            FGameplayEventData Event;
            Event.Instigator = Data.EffectSpec.Instigator;
            Event.Target = CoreUObject::MakeObjectRef(Data.Target.GetAvatarActor());
            Event.EventMagnitude = Damage;
            Data.Target.HandleGameplayEvent(TAG_Demo_Event_Death, Event);
```

`Source/Engine/Private/AbilitySystem/Examples/GA_Demo_Death.cpp`

```cpp
    GA_Demo_Death::GA_Demo_Death() {
        AbilityTags.AddTag(TAG_Demo_Ability_Death);
        AbilityTriggers.push_back(TAG_Demo_Event_Death);
        ActivationOwnedTags.AddTag(TAG_Demo_State_Dead);
        CancelAbilitiesWithTag.AddTag(TAG_Demo_Ability_Attack);
    }
```

</details>

</details>

### 4-5 · 즉시 끝나는 Ability와 오래 남는 GE

검 공격은 Notify를 기다리므로 실행 상태를 유지한다. Recovery는 GE를 적용하는 순간 Ability의 할 일이 끝난다. 이렇게 **Ability와 GE의 수명을 따로 선택** 할 수 있다.

<details>
<summary>코드 보기 · Recovery의 사용 조건과 종료</summary>

`Source/Engine/Private/AbilitySystem/Examples/DemoPlayerLab.cpp`

```cpp
    GA_Demo_Recover::GA_Demo_Recover() {
        AbilityTags.AddTag(TAG_Demo_Ability_Recover);
        ActivationRequiredTags.AddTag(TAG_Demo_State_Focus);
        ActivationBlockedTags.AddTag(TAG_Demo_State_Dead);
        ActivationBlockedTags.AddTag(TAG_Demo_State_Stunned);
        ActivationBlockedTags.AddTag(TAG_Demo_State_Recovering);
        CancelAbilitiesWithTag.AddTag(TAG_Demo_Ability_Attack);
    }
```

`Source/Engine/Private/AbilitySystem/Examples/DemoPlayerLab.cpp`

```cpp
    void GA_Demo_Recover::ActivateAbility(const FGameplayEventData*) {
        const auto Serial = GetActivationSerial();
        const bool Applied = CommitAbility() && IsActive() && GetActivationSerial() == Serial &&
            ApplyGameplayEffectToOwner(GE_Demo_Recovery::StaticClass()).IsValid();
        if (!IsActive() || GetActivationSerial() != Serial) return;
        if (Applied) EndAbility();
        else CancelAbility();
    }
```

</details>

- `ActivationRequiredTags`는 시작에 필요한 상태다. Focus가 없으면 TagsMissing이다. GE의 RequireTags는 다른 경로로 같은 GE를 직접 적용할 때도 조건을 지킨다.
- `CancelAbilitiesWithTag`는 Recovery가 시작할 때 진행 중인 공격을 취소한다. 그 뒤 새 공격을 막는 것은 활성 GE의 `BlockAbilityTags`다.
- `GetActivationSerial()`은 이번 실행을 식별한다. 콜백이 Ability를 취소하거나 다시 시작했다면 이전 실행이 새 실행을 끝내지 않도록 확인한다.
- GE 적용에 성공하면 `EndAbility()`가 곧바로 호출된다. 회복은 ASC에 남아 3.25초간 이어진다. 조기에 멈추려면 GE를 제거한다.

**새 규칙을 넣을 자리**　Tag만으로 표현하기 어려운 시작 조건은 `CanActivateAbility`에서 기본 검사를 유지하면서 추가한다. Cost와 Cooldown은 `CommitAbility`에서 다시 확인한다. `GetCooldownTimeRemaining`으로 남은 시간을 읽을 수 있다.

---

# 캐릭터와 씬에 연결하기

<a id="step-5"></a>

## 5단계 · 캐릭터에 Ability를 부여하고 입력 연결하기

**Ability를 만들었는데 왜 F만 눌러서는 실행되지 않을까?**

각 캐릭터의 ASC는 자신에게 부여된 Ability 중에서 실행할 것을 찾는다. 그래서 캐릭터를 준비할 때 한 번 부여하고, 입력이 들어올 때마다 실행을 요청한다. 두 작업은 `ATestCharacter.cpp`의 서로 다른 함수에 있다.

### 5-1 · PlayerState가 준비되면 Ability 부여하기

Controller가 Pawn을 빙의하고 ASC가 플레이를 시작하면 OnPlayerStateReady에서 Demo Set과 Ability를 한 번 준비한다. 같은 PlayerState로 다시 빙의해도 Mana와 Cooldown을 초기화하거나 로그 구독을 중복 등록하지 않는다. 위치·Notify·Cue·사망 Event의 대상은 현재 Avatar다. 검 공격은 mAttackVariable로 그래프에 재생을 요청한다. Lab의 기본값은 WantsAttack이며 Start Notify에서 요청을 해제한다.

<details>
<summary>코드 보기 · ASC 준비와 GiveAbility</summary>

`Source/Engine/Private/ATestCharacter.cpp`

```cpp
	void ATestCharacter::OnPlayerStateReady() {
		auto* ASC = UAbilitySystemComponent::Find(this);
		if (!GetPlayerState() || !ASC || !ASC->IsPlaying() || (Stance() && Stance()->Ready())) return;
		if (mEnableGASPlayerLab) {
			// PlayerState outlives possession. Install delegates and grants only once.
			if (!ASC->GetAttributeSet<UDemoAttributeSet>() && ASC->InitAttributeSet<UDemoAttributeSet>()) {
				ASC->GiveAbility(GA_Demo_MeleeSlash::StaticClass());
				ASC->GiveAbility(GA_Demo_Death::StaticClass());
				SetupDemoPlayerLab(*ASC);
			}
			return;
		}
		if (!Hunter.BeginPreview(*this)) BindHunter();
	}
```

</details>

| 코드 | 이 캐릭터에 준비되는 것 |
| --- | --- |
| `UAbilitySystemComponent::Find(this)` | 빙의한 Pawn에서 PlayerState 소유 ASC를 찾는다. |
| `InitAttributeSet<UDemoAttributeSet>()` | 이 캐릭터의 체력·마나·공격력을 읽고 바꿀 수 있게 한다. |
| `GiveAbility(GA_Demo_MeleeSlash::StaticClass())` | 검 공격을 사용할 수 있게 한다. 부여만으로 공격이 시작되지는 않는다. |
| `GiveAbility(GA_Demo_Death::StaticClass())` | 이 캐릭터가 사망 Event를 받았을 때 실행할 Ability를 준비한다. |

Player Lab의 표적도 같은 클래스라서 같은 Ability를 받는다. 키 입력은 Player에게 전달된다. 플레이어 전용 Ability를 만들 때는 부여 대상도 플레이어로 한정한다.

### 5-2 · Input에서 실행 요청하기

<details>
<summary>코드 보기 · F 입력과 활성화 결과</summary>

`Source/Engine/Private/ATestCharacter.cpp`

```cpp
			if (Input.WasPressed(Core::EKey::F, Core::EInputRoute::Game)) {
				// 입력 시점에는 능력만 시작. 빗맞음과 명중은 손이 뻗는 타격 알림 시점에 판정하므로 아래 로그는 활성화 결과
				const auto Result = ASC->TryActivateAbilityByTag(TAG_Demo_Ability_Attack_Melee);
				if (Result == EAbilityActivationResult::CannotAffordCost) {
					MACAW_LOG(LogCharacterAbilities, Log, "GA_Demo_MeleeSlash: CannotAffordCost (insufficient mana)");
				} else {
					MACAW_LOG(LogCharacterAbilities, Log, "{}: {}", mEnableFieldJab ? "GA_FieldJab" : "GA_Demo_MeleeSlash", ToString(Result));
				}
				if (mEnableGASPlayerLab) LogDemoPlayerLabStats(ASC, "F");
			}
```

</details>

`WasPressed`는 게임 뷰에서 키를 새로 누른 순간을 잡는다. `TryActivateAbilityByTag(TAG_Demo_Ability_Attack_Melee)`는 4단계의 `AbilityTags`와 일치하는 Ability를 찾는다. 여러 Ability가 같은 Parent 아래 있다면 입력에는 구체적인 Child Tag를 쓴다.

**새 공격 키를 연결할 때**　5-1에서 새 GA를 부여하고, 입력 코드에서 새 키와 해당 GA의 Tag를 짝지으면 된다. AI도 같은 ASC 함수로 실행을 요청할 수 있다.

<details>
<summary>코드 보기 · 숫자 1·2로 Effect 적용하기</summary>

`Source/Engine/Private/AbilitySystem/Examples/DemoPlayerLab.cpp`

```cpp
        if (Pressed('1')) {
            const auto Buff = ASC.ApplyGameplayEffectSpecToSelf(ASC.MakeOutgoingSpec(GE_Demo_PowerUp::StaticClass()));
            MACAW_LOG(LogPlayerLab, Log, "[PlayerLab][1] PowerUp={} AttackPower={}",
                Buff.IsValid() ? "Applied" : "Failed", ASC.GetNumericAttribute(UDemoAttributeSet::GetAttackPowerAttribute()));
        }
        if (Pressed('2')) {
            const auto Stun = ASC.ApplyGameplayEffectSpecToSelf(ASC.MakeOutgoingSpec(GE_Demo_Stun::StaticClass()));
            MACAW_LOG(LogPlayerLab, Log, "[PlayerLab][2] Stun={}", Stun.IsValid() ? "Applied" : "Failed");
        }
```

</details>

숫자는 실습용이다. `MakeOutgoingSpec`으로 강화 또는 기절 GE의 Spec을 만들고 `ApplyGameplayEffectSpecToSelf`로 자신에게 직접 적용한다. F에 연결한 Ability의 Cost와 Cooldown은 이 경로에 적용되지 않는다.

### 5-3 · Output Log에서 실행 결과 읽기

| 출력 | 뜻과 다음 확인 |
| --- | --- |
| `Success` | Ability 실행이 시작됐다. 명중 결과는 공격 동작이 나온 뒤 표적 체력으로 확인한다. |
| `NotGranted` | 이 ASC에 해당 GA를 부여했는지, 입력 Tag가 맞는지 확인한다. |
| `AlreadyActive` / `OnCooldown` | 진행 중인 공격이 끝나고 Cooldown이 풀릴 때까지 기다린다. |
| `TagsBlocked` | 기절·사망 등 실행을 막는 Tag를 확인한다. |
| `CannotAffordCost` | 마나가 부족하다. Focus를 얻고 Recovery를 쓰거나 PIE를 다시 시작한다. |

아무 로그도 없다면 게임 뷰를 클릭하고 다시 누른다. 숫자 0~9는 키보드 윗줄을 사용한다.

### 5-4 · Ability를 회수하고 상태 변화 관찰하기

`ATestCharacter`의 반사 속성 `EnableGASPlayerLab`은 기본 false다. 씬에서는 Player만 true다. 숫자 0~9, Recovery 부여와 체력 요약 로그를 이 옵션으로 켠다. 그래프 경로나 빌드 구성과 무관하다. PIE 시작 전에 설정한다.

<details>
<summary>코드 보기 · 확장 실습 클래스 목록 · DemoPlayerLab.h</summary>

`Source/Engine/Public/Engine/AbilitySystem/Examples/DemoPlayerLab.h`

```cpp
#pragma once

#include "Engine/AbilitySystem/UGameplayAbility.h"
#include "Engine/AbilitySystem/UGameplayEffectExecutionCalculation.h"
#include "Engine/AbilitySystem/AGameplayCueNotify_Looping.h"
#include "DemoPlayerLab.generated.h"

namespace Core { class FInput; }

namespace Engine {
    void LogDemoPlayerLabStats(UAbilitySystemComponent* ASC, const char* Phase);
    void SetupDemoPlayerLab(UAbilitySystemComponent& ASC);
    void InputDemoPlayerLab(UAbilitySystemComponent& ASC, const Core::FInput& Input);

    UCLASS()
    class GE_Demo_AddBase : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_AddBase();
    };

    UCLASS()
    class GE_Demo_MultiplyAdditive : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_MultiplyAdditive();
    };

    UCLASS()
    class GE_Demo_DivideAdditive : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_DivideAdditive();
    };

    UCLASS()
    class GE_Demo_MultiplyCompound : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_MultiplyCompound();
    };

    UCLASS()
    class GE_Demo_AddFinal : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_AddFinal();
    };

    UCLASS()
    class GE_Demo_Override : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_Override();
    };

    UCLASS()
    class GE_Demo_Focus : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_Focus();
    };

    UCLASS()
    class GE_Demo_Recovery : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_Demo_Recovery();
    };

    UCLASS()
    class UDemoManaExecution : public UGameplayEffectExecutionCalculation {
        GENERATED_BODY()
    public:
        void Execute(const FGameplayEffectSpec&, UAbilitySystemComponent*,
                     UAbilitySystemComponent& Target, FOutput& Out) const override;
    };

    UCLASS()
    class GC_Demo_Recovery : public AGameplayCueNotify_Looping {
        GENERATED_BODY()
    public:
        GC_Demo_Recovery();
    };

    UCLASS()
    class GA_Demo_Recover : public UGameplayAbility {
        GENERATED_BODY()
    public:
        GA_Demo_Recover();
        void ActivateAbility(const FGameplayEventData*) override;
    };
}
```

</details>

<details>
<summary>코드 보기 · 캐릭터에서 확장 입력으로 연결하는 조건</summary>

`Source/Engine/Private/ATestCharacter.cpp`

```cpp
			if (mEnableGASPlayerLab) InputDemoPlayerLab(*ASC, Input);
```

</details>

<details>
<summary>코드 보기 · InputDemoPlayerLab · 키별 실행·회수·해제</summary>

`Source/Engine/Private/AbilitySystem/Examples/DemoPlayerLab.cpp`

```cpp
    void InputDemoPlayerLab(UAbilitySystemComponent& ASC, const Core::FInput& Input) {
        auto Pressed = [&](char Key) {
            return Input.WasPressed(static_cast<Core::EKey>(Key), Core::EInputRoute::Game);
        };
        if (Pressed('1')) {
            const auto Buff = ASC.ApplyGameplayEffectSpecToSelf(ASC.MakeOutgoingSpec(GE_Demo_PowerUp::StaticClass()));
            MACAW_LOG(LogPlayerLab, Log, "[PlayerLab][1] PowerUp={} AttackPower={}",
                Buff.IsValid() ? "Applied" : "Failed", ASC.GetNumericAttribute(UDemoAttributeSet::GetAttackPowerAttribute()));
        }
        if (Pressed('2')) {
            const auto Stun = ASC.ApplyGameplayEffectSpecToSelf(ASC.MakeOutgoingSpec(GE_Demo_Stun::StaticClass()));
            MACAW_LOG(LogPlayerLab, Log, "[PlayerLab][2] Stun={}", Stun.IsValid() ? "Applied" : "Failed");
        }
        if (Pressed('0') && CanInspectPower(ASC, '0')) InspectChanges(ASC);
        if (Pressed('3') && CanInspectPower(ASC, '3')) CompareModifiers(ASC);
        if (Pressed('4')) {
            const auto Handle = ASC.ApplyGameplayEffectSpecToSelf(ASC.MakeOutgoingSpec(GE_Demo_Focus::StaticClass()));
            MACAW_LOG(LogPlayerLab, Log, "[PlayerLab][4] Focus={} Count={} Power={}",
                Handle.IsValid() ? "Applied" : "Rejected", ASC.GetTagCount(TAG_Demo_State_Focus),
                ASC.GetNumericAttribute(UDemoAttributeSet::GetAttackPowerAttribute()));
        }
        if (Pressed('5')) {
            const auto Result = ASC.TryActivateAbilityByTag(TAG_Demo_Ability_Recover);
            MACAW_LOG(LogPlayerLab, Log, "[PlayerLab][5] Recover={}", ToString(Result));
        }
        if (Pressed('6')) {
            FGameplayTagContainer Tags;
            Tags.AddTag(TAG_Demo_State_Recovering);
            const auto Removed = ASC.RemoveActiveEffectsWithGrantedTags(Tags);
            MACAW_LOG(LogPlayerLab, Log, "[PlayerLab][6] Removed={} Power={}", Removed,
                ASC.GetNumericAttribute(UDemoAttributeSet::GetAttackPowerAttribute()));
        }
        if (Pressed('7')) {
            if (auto* Spec = ASC.FindAbilitySpecByTag(TAG_Demo_Ability_Recover)) ASC.ClearAbility(Spec->Handle);
            else ASC.GiveAbility(GA_Demo_Recover::StaticClass());
            MACAW_LOG(LogPlayerLab, Log, "[PlayerLab][7] Recover granted={}",
                ASC.FindAbilitySpecByTag(TAG_Demo_Ability_Recover) != nullptr);
        }
        if (Pressed('8')) {
            ASC.ExecuteGameplayCue(TAG_Demo_GameplayCue_Hit_Slash);
            MACAW_LOG(LogPlayerLab, Log, "[PlayerLab][8] Cue only");
        }
        if (Pressed('9')) {
            if (ASC.GetTagCount(TAG_Demo_State_Sealed) < 2) ASC.AddLooseGameplayTag(TAG_Demo_State_Sealed);
            else {
                ASC.RemoveLooseGameplayTag(TAG_Demo_State_Sealed);
                ASC.RemoveLooseGameplayTag(TAG_Demo_State_Sealed);
            }
        }
    }
```

</details>

- **부여와 회수**　`GiveAbility`는 부여한 Ability의 Handle을 반환한다. `FindAbilitySpecByTag`로 찾은 Spec의 Handle을 `ClearAbility`에 넘기면 그 Ability를 회수한다. 이미 적용한 Recovery GE는 별도로 유지된다.
- **해제**　6은 `Demo.State.Recovering`만 `RemoveActiveEffectsWithGrantedTags`에 넘긴다. Focus는 유지된다. 초기화하려면 PIE를 다시 시작한다.
- **실행 대상**　Tag로 요청하면 일치하는 Ability 하나를 시도한다. 특정 부여 건을 정확히 선택하려면 저장해 둔 Handle로 `TryActivateAbility`를 호출한다.

<details>
<summary>코드 보기 · Attribute·상태·종료 알림을 구독하는 SetupDemoPlayerLab</summary>

`Source/Engine/Private/AbilitySystem/Examples/DemoPlayerLab.cpp`

```cpp
    void SetupDemoPlayerLab(UAbilitySystemComponent& ASC) {
        ASC.GiveAbility(GA_Demo_Recover::StaticClass());
        ASC.GetGameplayEventDelegate(TAG_Demo_Event_Attack_Resolved).Add([&ASC](const FGameplayEventData&) {
            LogDemoPlayerLabStats(&ASC, "Hit");
        });
        ASC.mOnAbilityEnded.Add([](FGameplayAbilitySpecHandle Handle, bool Cancelled) {
            MACAW_LOG(LogPlayerLab, Log, "[PlayerLab] Ability {} {}", Handle.mId, Cancelled ? "Cancelled" : "Ended");
        });
        ASC.GetGameplayAttributeValueChangeDelegate(UDemoAttributeSet::GetManaAttribute()).Add(
            [](const FGameplayAttribute&, float Old, float Value) {
                MACAW_LOG(LogPlayerLab, Log, "[PlayerLab] Mana {} -> {}", Old, Value);
            });
        ASC.RegisterGameplayTagEvent(TAG_Demo_State_Recovering, EGameplayTagEventType::NewOrRemoved).Add(
            [](const FGameplayTag&, Int32 Count) {
                MACAW_LOG(LogPlayerLab, Log, "[PlayerLab] Recovering count={}", Count);
            });
        ASC.RegisterGameplayTagEvent(TAG_Demo_State_Sealed, EGameplayTagEventType::AnyCountChange).Add(
            [](const FGameplayTag&, Int32 Count) {
                MACAW_LOG(LogPlayerLab, Log, "[PlayerLab] Sealed count={}", Count);
            });
        MACAW_LOG(LogPlayerLab, Log, "[PlayerLab] F Attack | 1 Power | 2 Stun | 3 Compare | 4 Focus | 5 Recover");
        MACAW_LOG(LogPlayerLab, Log, "[PlayerLab] 6 Stop Recovery | 7 Toggle Recover Ability | 8 Cue only | 9 Seal | 0 Inspect");
    }
```

</details>

| 관찰할 것 | 연결할 Delegate |
| --- | --- |
| 체력 바·마나 표시 | `GetGameplayAttributeValueChangeDelegate`로 Current Value의 이전 값과 새 값을 받는다. |
| 상태 아이콘·중첩 표시 | `RegisterGameplayTagEvent`로 상태의 유무 또는 Count 변화를 받는다. Count와 GE의 Stack 수는 구분한다. |
| AI의 다음 행동 | `mOnAbilityEnded`에서 Handle과 취소 여부를 확인한다. 회복 완료 여부는 Recovering Tag로 따로 판단한다. |
| 활성 GE의 생성·제거 | `OnActiveEffectAdded`와 `OnActiveEffectRemoved`를 구독한다. 아래 InspectChanges가 구독 해제까지 보여준다. |

캐릭터보다 먼저 사라지는 UI나 다른 객체를 콜백에서 참조한다면 Delegate의 Handle을 보관하고 수명이 끝날 때 `Remove`한다. Ability의 `ListenForGameplayEvent`와 `ListenForGameplayTagChanged`는 종료·취소 시 자동으로 해제된다.

**Base와 Current 관찰**　0은 `Demo.State.Inspecting`을 임시로 부여한다. 두 Post 함수는 이 Tag가 있을 때만 공격력 변화를 기록한다. Stack 두 개 중 하나를 제거하고 Base를 1 올렸다가 원래대로 돌린다.

<details>
<summary>코드 보기 · Base·Current 변경, Stack 하나 제거, 임시 구독 해제</summary>

`Source/Engine/Private/AbilitySystem/Examples/DemoPlayerLab.cpp`

```cpp
        void InspectChanges(UAbilitySystemComponent& ASC) {
            if (ASC.HasMatchingGameplayTag(TAG_Demo_State_Focus) || ASC.HasMatchingGameplayTag(TAG_Demo_State_Sealed) ||
                ASC.HasMatchingGameplayTag(TAG_Demo_State_Dead)) {
                MACAW_LOG(LogPlayerLab, Log, "[PlayerLab][0] Requires no Focus, Seal or Death");
                return;
            }
            const auto Power = UDemoAttributeSet::GetAttackPowerAttribute();
            const float Base = ASC.GetNumericAttributeBase(Power);
            ASC.AddLooseGameplayTag(TAG_Demo_State_Inspecting);
            const auto Added = ASC.OnActiveEffectAdded.Add([](FActiveGameplayEffectHandle) {
                MACAW_LOG(LogPlayerLab, Log, "[PlayerLab][0] Active GE added");
            });
            const auto Removed = ASC.OnActiveEffectRemoved.Add([](FActiveGameplayEffectHandle) {
                MACAW_LOG(LogPlayerLab, Log, "[PlayerLab][0] Active GE removed");
            });
            const auto Spec = ASC.MakeOutgoingSpec(GE_Demo_Focus::StaticClass());
            const auto Handle = ASC.ApplyGameplayEffectSpecToSelf(Spec);
            if (Handle.IsValid()) {
                ASC.ApplyGameplayEffectSpecToSelf(Spec);
                ASC.RemoveActiveGameplayEffect(Handle, 1);
                ASC.SetNumericAttributeBase(Power, Base + 1.f);
                ASC.SetNumericAttributeBase(Power, Base);
                ASC.RemoveActiveGameplayEffect(Handle);
            }
            ASC.OnActiveEffectRemoved.Remove(Removed);
            ASC.OnActiveEffectAdded.Remove(Added);
            ASC.RemoveLooseGameplayTag(TAG_Demo_State_Inspecting);
        }
```

</details>

**타격 후 체력 로그**　검 공격은 첫 Hit의 표적 처리를 마치면 `Demo.Event.Attack.Resolved`를 보낸다. Player Lab이 이 Event를 구독해 `[Hit]` 체력 요약을 출력한다. Resolved는 시퀀스에 넣는 Notify가 아니다. 빗나가도 판정이 끝나면 로그가 나오고, Hit 전에 취소되면 나오지 않는다.

<details>
<summary>코드 보기 · 비교 실습의 전제와 체력 로그</summary>

`Source/Engine/Private/AbilitySystem/Examples/DemoPlayerLab.cpp`

```cpp
        bool CanInspectPower(const UAbilitySystemComponent& ASC, char Key) {
            const auto Power = UDemoAttributeSet::GetAttackPowerAttribute();
            if (ASC.HasActiveModifierFor(Power) || ASC.GetNumericAttributeBase(Power) != 20.f) {
                MACAW_LOG(LogPlayerLab, Log, "[PlayerLab][{}] Requires Base 20 and no active AttackPower GE. Wait or restart PIE.", Key);
                return false;
            }
            return true;
        }
```

`Source/Engine/Private/AbilitySystem/Examples/DemoPlayerLab.cpp`

```cpp
    void LogDemoPlayerLabStats(UAbilitySystemComponent* ASC, const char* Phase) {
        if (!ASC || !ASC->IsPlaying()) return;
        auto* Caster = CoreUObject::Cast<ATestCharacter>(ASC->GetAvatarActor());
        if (!Caster || !Caster->mEnableGASPlayerLab) return;
        auto* Stats = ASC->GetAttributeSet<UDemoAttributeSet>();
        if (!Stats || !Caster || !Caster->GetWorld()) return;
        MACAW_LOG(LogPlayerLab, Log, "[PlayerLab][{}] {} HP={} Mana={}",
            Phase, Caster->GetName(), Stats->GetHealth(), Stats->GetMana());
        for (const auto* Level : Caster->GetWorld()->GetActiveLevels()) {
            if (!Level) continue;
            for (const auto& Actor : Level->GetActors()) {
                if (!Actor || Actor.get() == Caster) continue;
                auto* Target = UAbilitySystemComponent::Find(Actor.get());
                auto* Set = Target ? Target->GetAttributeSet<UDemoAttributeSet>() : nullptr;
                if (Set) {
                    MACAW_LOG(LogPlayerLab, Log, "[PlayerLab][{}] {} HP={}",
                        Phase, Actor->GetName(), Set->GetHealth());
                }
            }
        }
    }
```

</details>

<a id="step-6"></a>

## 6단계 · 애니메이션 그래프와 Notify 연결하기

**Ability와 애니메이션은 어떻게 서로 신호를 보낼까?**

Ability는 그래프 변수 `WantsAttack`으로 공격 동작을 요청한다. 반대 방향으로는 시퀀스의 **Anim Notify** 가 타격 시점을 Ability에 알린다. 이 두 연결이 있어야 검이 닿는 순간에 표적을 판정할 수 있다.

### 6-1 · 그래프가 공격 요청을 받게 하기

1. 캐릭터에 공격용 그래프를 지정한다. Player Lab은 `GASDemo/AG_Combat.masset`을 쓴다. 다른 그래프도 WantsAttack 전이와 아래 Notify가 있으면 된다. 숫자 키는 `EnableGASPlayerLab`으로 켠다.
2. 그래프에 Bool 변수 `WantsAttack`을 둔다. Movement·Dance에서 이 값이 true면 Attack으로 들어가도록 전이를 연결한다.
3. Attack 안에 **SequencePlayer** 를 두고 `GASDemo/AS_Slash.masset`을 지정한다. **Loop를 끄고 진입 시 재생 위치를 초기화** 한다.
4. 클립이 끝나면 Movement로 돌아가게 한다. Attack 중에도 기절·사망으로 전환할 수 있도록 Hit Reaction·Death 전이를 둔다.

`WantsAttack`은 Ability가 관리한다. 캐릭터가 매 프레임 false로 덮어쓰면 그래프가 공격 요청을 놓칠 수 있다.

### 6-2 · 시퀀스에 Start·Hit·End 넣기

`AS_Slash.masset`의 타임라인에 아래 **Tag 문자열** 을 Notify 이름으로 넣는다. 시간은 이 클립 기준이다. 다른 모션을 쓰면 검이 닿는 프레임에 Hit를 옮긴다.

| 시점 | Notify 이름 | 연결되는 함수와 역할 |
| --- | --- | --- |
| 0.02초 | `Demo.Event.Attack.Start` | `OnAttackStart`가 시작을 기록하고 WantsAttack을 꺼 재진입을 막는다. |
| 0.38초 | `Demo.Event.Attack.Hit` | `OnAttackHit`가 범위 안의 표적을 찾아 피해 GE를 적용한다. |
| 약 1.483초 | `Demo.Event.Attack.End` | `OnAttackEnd`가 Ability를 종료한다. |

<details>
<summary>코드 보기 · Notify를 Gameplay Event로 전달하기</summary>

`Source/Engine/Private/AbilitySystem/UAbilitySystemComponent_Events.cpp`

```cpp
    void UAbilitySystemComponent::HandleAnimNotify(const Core::FString& NotifyName) {
        const auto Tag = FGameplayTag::Find(NotifyName);
        if (!Tag.IsValid()) return;
        FGameplayEventData Data;
        Data.Instigator = CoreUObject::MakeObjectRef(GetAvatarActor());
        Data.Target = Data.Instigator;
        HandleGameplayEvent(Tag, Data);
    }
```

</details>

`HandleAnimNotify`는 `FGameplayTag::Find(NotifyName)`으로 등록된 Tag를 찾는다. 이름이 유효하면 `HandleGameplayEvent`로 공격자 자신의 ASC에 전달한다. 이때 `Data.Target`도 공격자다. 피해를 받을 표적은 4단계의 `OnAttackHit`에서 찾는다.

**동작은 나오는데 피해가 없다면**　Attack이 SequencePlayer인지, Notify 이름에 `Demo.`가 포함됐는지, Start가 Hit보다 먼저 오는지 확인한다. 이 엔진에서 BlendSpacePlayer는 공격 Notify를 전달하지 않는다. `[Hit]` 로그까지 나왔다면 표적의 거리와 방향을 확인한다.

### 6-3 · 기절과 사망을 그래프에 반영하기

기절 파티클은 Cue가 재생한다. 몸이 움찔하는 동작은 캐릭터가 ASC의 Tag를 읽고 그래프에 전달해야 나온다. `ATestCharacter::UpdateAnimationParameters`에서 다음 두 변수를 갱신한다.

<details>
<summary>코드 보기 · 기절·사망 Tag를 그래프 변수로 전달하기</summary>

`Source/Engine/Private/ATestCharacter.cpp`

```cpp
		const auto* ASC = UAbilitySystemComponent::Find(this);
		const bool Dead = ASC && ASC->HasMatchingGameplayTag(TAG_Demo_State_Dead);
		Mesh->SetAnimGraphBool("IsDead", Dead);
		Mesh->SetAnimGraphBool("WantsHit", !Dead && ASC && ASC->HasMatchingGameplayTag(TAG_Demo_State_Stunned));
```

</details>

- `WantsHit`는 살아 있고 `Demo.State.Stunned`가 있을 때 켜진다. Movement·Action·Dance·Attack에서 Hit Reaction으로 전환한다. `BS_AllClips`의 `HitClip = 7`은 가슴 피격 동작이며, 기절이 풀리면 Movement로 돌아간다.
- `IsDead`는 `Demo.State.Dead`가 있을 때 켜진다. 기절과 사망이 겹치면 Death 전이가 우선한다.

### 6-4 · 어떤 동작에 Notify가 필요할까?

| 만들려는 동작 | 사용할 연결 |
| --- | --- |
| 검이 닿는 순간만 판정 | Ability가 그래프에 동작을 요청한 뒤 정확한 Notify 이름의 Gameplay Event를 기다린다. |
| 기절·사망 중 자세 유지 | 캐릭터가 ASC의 상태 Tag를 읽어 그래프 변수를 갱신한다. |
| 1초 간격의 마나 회복 | GE의 Period로 계산한다. 시퀀스나 Notify가 없어도 된다. |
| 사망처럼 다른 Ability 시작 | `HandleGameplayEvent`와 `AbilityTriggers`를 사용한다. 다른 액터에 보낼 때는 `SendGameplayEventToActor`를 쓸 수 있다. |

**취소와 애니메이션 전이는 별개다.** 기절은 WantsHit 전이까지 연결되어 동작이 바뀐다. Recovery는 공격만 취소하고 별도 모션을 요청하지 않는다. 검 동작이 잠시 남아도 종료된 Ability는 늦은 Hit로 피해를 주지 않는다.

새 모션을 쓰면 Start·Hit·End 순서와 AttackWindow 길이를 함께 조정한다. 다단히트에는 첫 Hit만 받는 데모의 `mHitDone` 대신 타격 구간별 중복 판정 규칙이 필요하다.

---

# 새 Ability 만들기와 문제 해결

공통 클래스 표를 살펴본 뒤 강공격 절을 따라 한다. 나머지는 설정을 고르거나 실행이 막혔을 때 찾아보는 참고 자료다.

<details>
<summary>무엇을 상속할까? · 공통 클래스와 실제 예제</summary>

| 만들려는 것 | 공통 기반 클래스 | 참고할 데모 |
| --- | --- | --- |
| 캐릭터 수치와 피해 처리 | `UAttributeSet` | `UDemoAttributeSet` |
| 공격·회복·사망 | `UGameplayAbility` | `GA_Demo_MeleeSlash`, `GA_Demo_Recover`, `GA_Demo_Death` |
| 수치 변경과 상태 부여 | `UGameplayEffect` | `GE_Demo_Damage`, `GE_Demo_Focus`, `GE_Demo_Recovery` |
| 실행 시점의 수치 계산 | `UGameplayEffectExecutionCalculation` | `UDemoManaExecution` |
| 한 번 재생하는 Cue | `UGameplayCueNotify_Burst` | `GC_Demo_Hit_Slash` |
| 상태가 유지되는 동안의 Cue | `AGameplayCueNotify_Looping` | `GC_Demo_Status_Stun`, `GC_Demo_Recovery` |

게임용 AttributeSet을 별도로 쓰면 Cost·피해 GE와 공격력 조회도 새 AttributeSet을 참조하도록 바꾼다.

</details>

<a id="heavy"></a>

## 따라 만들기 · H로 두 배 피해를 주는 강공격

**완성 목표**　F는 피해 20, H는 피해 40을 준다. 같은 시퀀스·Notify·피해 GE·Cue를 쓰고, 기존 검 공격의 타격 판정과 종료 처리를 상속한다.

`GA_Demo_HeavySlash`와 H 바인딩은 **독자가 추가할 예시**다. 저장소에는 기본 배율 1인 `GA_Demo_MeleeSlash`만 있다. ①의 Tag 선언·정의와 ②·③의 ‘예시’ 표시가 붙은 코드를 추가한다. 구현 1~6단계의 접힌 코드 블록은 저장소의 소스 원문이다.

### ① Tag 등록

두 파일의 `namespace Engine` 안에 한 줄씩 추가한다.

| 파일 | 추가할 줄 |
|---|---|
| `Source/Engine/Public/Engine/AbilitySystem/GameplayTags.h` | `DECLARE_GAMEPLAY_TAG(TAG_Demo_Ability_Attack_Heavy);` |
| `Source/Engine/Private/AbilitySystem/GameplayTags.cpp` | `DEFINE_GAMEPLAY_TAG(TAG_Demo_Ability_Attack_Heavy, "Demo.Ability.Attack.Heavy");` |

Heavy와 Melee는 같은 Parent인 `Demo.Ability.Attack`에 속한다.

### ② 검 공격을 상속하고 Tag와 배율 변경

아래 두 파일을 새로 만든다. generated 헤더는 빌드 도구가 생성하므로 직접 만들지 않는다.

`Source/Engine/Public/Engine/AbilitySystem/Examples/GA_Demo_HeavySlash.h` · **독자가 추가할 예시 · 저장소에 없음**

```cpp
// 독자가 추가할 예시 · 저장소에 없음
#pragma once

#include "Engine/AbilitySystem/Examples/GA_Demo_MeleeSlash.h"
#include "GA_Demo_HeavySlash.generated.h"

namespace Engine {
    UCLASS()
    class GA_Demo_HeavySlash : public GA_Demo_MeleeSlash {
        GENERATED_BODY()
    public:
        GA_Demo_HeavySlash();
    };
}
```

`Source/Engine/Private/AbilitySystem/Examples/GA_Demo_HeavySlash.cpp` · **독자가 추가할 예시 · 저장소에 없음**

```cpp
// 독자가 추가할 예시 · 저장소에 없음
#include "Engine/AbilitySystem/Examples/GA_Demo_HeavySlash.h"
#include "Engine/AbilitySystem/GameplayTags.h"

namespace Engine {
    GA_Demo_HeavySlash::GA_Demo_HeavySlash() {
        AbilityTags.RemoveTag(TAG_Demo_Ability_Attack_Melee);
        AbilityTags.AddTag(TAG_Demo_Ability_Attack_Heavy);
        mDamageMultiplier = 2.f;
    }
}
```

부모 생성자가 먼저 Melee Tag를 붙이므로 자식 생성자에서 제거한다. 부모의 `OnAttackHit`가 `Power * mDamageMultiplier`를 Spec에 넣는다. 검 공격 콜백과 그래프를 복사할 필요가 없다.

### ③ Player에게만 부여하고 H로 요청

H는 기본 ATestCharacter와 Player Lab에서 사용하지 않는다. ThirdPersonController.lua는 H를 사용하므로 이 스크립트를 함께 쓴다면 다른 키를 고른다.

아래 세 블록은 기존 파일의 일부다. 앞뒤 줄은 위치를 찾는 데 쓰고, 가운데 새 코드만 추가한다.

**헤더 포함**　MeleeSlash 헤더 다음에 HeavySlash 헤더를 추가한다.

`Source/Engine/Private/ATestCharacter.cpp` · **독자가 추가할 예시 · 저장소에 없음**

```cpp
// 독자가 추가할 예시 · 저장소에 없음
#include "Engine/AbilitySystem/Examples/GA_Demo_Death.h"
#include "Engine/AbilitySystem/Examples/GA_Demo_MeleeSlash.h"
#include "Engine/AbilitySystem/Examples/GA_Demo_HeavySlash.h"
#include "Engine/AbilitySystem/Examples/UDemoAttributeSet.h"
#include "Engine/AbilitySystem/GameplayTags.h"
```

**OnPlayerStateReady**　Lab 분기에서 검 공격 바로 다음에 강공격을 부여한다.

`Source/Engine/Private/ATestCharacter.cpp` · **독자가 추가할 예시 · 저장소에 없음**

```cpp
// 독자가 추가할 예시 · 저장소에 없음
	void ATestCharacter::OnPlayerStateReady() {
		auto* ASC = UAbilitySystemComponent::Find(this);
		if (!GetPlayerState() || !ASC || !ASC->IsPlaying() || (Stance() && Stance()->Ready())) return;
		if (mEnableGASPlayerLab) {
			// PlayerState outlives possession. Install delegates and grants only once.
			if (!ASC->GetAttributeSet<UDemoAttributeSet>() && ASC->InitAttributeSet<UDemoAttributeSet>()) {
				ASC->GiveAbility(GA_Demo_MeleeSlash::StaticClass());
				ASC->GiveAbility(GA_Demo_HeavySlash::StaticClass());
				ASC->GiveAbility(GA_Demo_Death::StaticClass());
				SetupDemoPlayerLab(*ASC);
			}
			return;
		}
		if (!Hunter.BeginPreview(*this)) BindHunter();
	}
```

**Input**　F 분기 바로 앞에 H 분기를 추가한다. F 분기는 그대로 둔다.

`Source/Engine/Private/ATestCharacter.cpp` · **독자가 추가할 예시 · 저장소에 없음**

```cpp
// 독자가 추가할 예시 · 저장소에 없음
		if (auto* ASC = UAbilitySystemComponent::Find(this); ASC && !(Stance() && Stance()->Ready())) {
			if (mEnableGASPlayerLab) InputDemoPlayerLab(*ASC, Input);
			if (Input.WasPressed(Core::EKey::H, Core::EInputRoute::Game)) {
				ASC->TryActivateAbilityByTag(TAG_Demo_Ability_Attack_Heavy);
			}
			if (Input.WasPressed(Core::EKey::F, Core::EInputRoute::Game)) {
				// 입력 시점에는 능력만 시작. 빗맞음과 명중은 손이 뻗는 타격 알림 시점에 판정하므로 아래 로그는 활성화 결과
				const auto Result = ASC->TryActivateAbilityByTag(TAG_Demo_Ability_Attack_Melee);
```

Player Lab에서는 Player만 자동 빙의된다. `EnableGASPlayerLab`도 켜 두면 상속한 타격 처리 뒤에 표적 체력 로그가 나온다.

### ④ Cooldown과 동시 실행 선택

부모 생성자의 다음 두 줄을 그대로 상속하면 된다. 강공격 생성자에 중복해서 넣지 않는다.

- `CooldownGameplayEffectClass = GE_Demo_SlashCooldown::StaticClass();` — F와 H가 3초 Cooldown을 공유한다. 독립적으로 쓰려면 전용 Granted Tag를 주는 새 GE를 만들고 자식에서 이 필드를 교체한다.
- `BlockAbilitiesWithTag.AddTag(TAG_Demo_Ability_Attack);` — 같은 Parent 아래 공격을 동시에 시작할 수 없다. 같은 Notify를 공유하는 동안은 이 설정을 유지한다.

### ⑤ 빌드하고 한 번 맞히기

1. 저장소 루트에서 `.\.tools\premake-5.0.0-beta8\premake5.exe vs2026`을 실행한다. 새 파일 두 개가 `Engine.vcxproj`와 `Engine.vcxproj.filters`에 들어갔는지 확인한다.
2. 다른 빌드가 끝났는지 확인하고 Macaw 에디터를 다시 빌드한다. `.\Scripts\RunGASChecks.ps1`는 기존 GAS 동작까지 검증할 때만 실행한다.
3. 새 PIE에서 Focus·PowerUp 없이 시작 위치에서 H를 누른다. Output Log의 `[PlayerLab][Hit] Target_01 HP=60`과 Player 마나 20을 확인한다. 적중 파티클이 한 번 나오는지 화면에서 확인하고 타격음도 한 번 들리는지 확인한다. 체력 로그만으로 Cue 횟수를 판단할 수는 없다.
4. H로 강공격을 시작하면 CommitAbility에서 3초 공유 Cooldown이 시작된다. 공격 동작이 끝나도 이 시간이 남아 있으면 F는 막힌다. Cooldown이 끝난 뒤 F로 같은 표적을 맞히면 체력은 40이다.

## 설정과 문제 해결

<details>
<summary>Attribute 선언 규칙과 수명</summary>

새 AttributeSet은 `UAttributeSet`을 상속하고 `UCLASS`를 붙인다. `FGameplayAttributeData` 타입의 `UPROPERTY`로 선언하고 Getter·Setter를 지정하지 않는다. 등록된 Attribute가 없거나 타입이 다르면 Attribute 조회가 무효가 되고 오류가 기록된다.

ASC에서 `InitAttributeSet<T>()`로 준비한다. Set 함수는 ASC 플레이 중에만 반영되며 EndPlay 후에는 AttributeSet이 사라진다.

</details>

<details>
<summary>기존 ThirdPerson 프로젝트에 Player Lab 추가하기</summary>

템플릿 변경은 기존 프로젝트에 자동 반영되지 않는다. 저장소의 `Templates/ThirdPerson/Content/`에서 프로젝트의 `Content/`로 아래 파일을 같은 폴더 구조로 옮긴다. 동명 파일은 먼저 비교한다.

- `Maps/GAS_PlayerLab.masset`
- `GASDemo/AG_Combat.masset`, `GASDemo/AS_Slash.masset`
- `Particles/P_HitSlash.masset`, `Particles/P_Stun.masset`, `Audio/HitSlash.wav`

ThirdPerson의 캐릭터와 `Animation/BS_AllClips.masset`도 필요하다. 기존 Main과 시작 씬은 그대로 두고 Player Lab을 직접 연다.

**F는 되는데 숫자 키가 안 된다면** Player의 `EnableGASPlayerLab`을 켜고 PIE를 다시 시작한다. 카메라와 입력은 `InputTarget`, `AutoPossessPlayer`, `AutoActivateCamera`를 확인한다.

**기본 검 공격만 따로 재현할 때**　`Animation/AG_ThirdPerson.masset`과 `Characters/UAL1_Standard/Animations/UAL1_Standard_Anim_Armature_Sword_Attack.masset`을 사용한다. 두 캐릭터를 정면 약 1.2 거리에 두고 6단계의 전이와 `Demo.Event.Attack.*` Notify를 확인한다. 숫자 키가 필요하면 플레이어에서만 `EnableGASPlayerLab`을 켠다.

</details>

<details>
<summary>새 소스 파일 추가와 빌드</summary>

1. 헤더는 `Source/Engine/Public/Engine/AbilitySystem/Examples`, 구현은 `Source/Engine/Private/AbilitySystem/Examples`에 둔다. `*.generated.h`는 해당 헤더의 마지막 include로 넣고 직접 작성하지 않는다.
2. 새 파일을 추가했다면 준비된 작업 트리에서 `.\.tools\premake-5.0.0-beta8\premake5.exe vs2026`으로 프로젝트를 재생성한다. 새 환경은 저장소의 `Build.bat`로 도구와 의존성을 준비한다. `Engine.vcxproj`와 `Engine.vcxproj.filters`에 새 파일이 포함됐는지 확인한다.
3. 선택 사항으로, 다른 빌드가 끝난 뒤 저장소 루트에서 `.\Scripts\RunGASChecks.ps1`을 실행한다. 오디오 검사에는 Windows MCI가 필요하다. 새 Ability의 성공·Cost 부족·취소·중복 Event는 PIE에서도 확인할 수 있다.

</details>

<details>
<summary>문제 진단 · 입력부터 Cue까지</summary>

| 증상 | 확인할 곳 |
| --- | --- |
| `NotGranted` | 부여한 클래스와 입력 Tag, Tag 등록 여부 |
| `AlreadyActive` / `TagsBlocked` | End Notify·취소 경로, 기절·사망·다른 Ability의 차단 Tag |
| `CannotAffordCost` / `OnCooldown` | 자원 Current Value, 공유 Cooldown 부여 Tag, 남은 시간 |
| 마나만 줄고 모션이 없음 | 프로젝트에 복사된 그래프의 WantsAttack과 상태 전이 |
| 모션은 나오는데 피해가 없음 | Start·Hit 이름과 순서, 사거리·각도, 대상 ASC, 호출자 Tag와 값 |
| 피해는 들어가는데 Cue가 없음 | GE의 Cue Tag, 등록 함수, 프로젝트 Content의 실제 파일, MCI 오류 로그 |
| 0·3이 거부됨 | PowerUp 만료를 기다린다. Focus가 있으면 PIE를 다시 시작한다. 6으로는 해제되지 않는다. |
| 숫자 5가 TagsMissing | 4로 Focus를 먼저 얻는다. 4도 거부되면 Sealed Count를 확인한다. |
| 5가 NotGranted | 7로 Recovery Ability를 회수했는지 확인한다. 다시 7을 누르면 재부여된다. |
| 7을 눌러도 마나가 계속 회복됨 | 이미 적용한 GE는 유지된다. 6으로 직접 제거한다. |
| 파티클은 보이는데 기절 동작이 없음 | Recovery도 같은 파티클을 쓴다. 기절은 `Demo.State.Stunned`와 `WantsHit`로 확인한다. |

</details>

<details>
<summary>검증한 범위와 자동 검사 파일</summary>

콘솔 PIE에서 카메라 추적, Start → Hit → End, 단일·복수 적중, 기절 취소와 이동 복귀, 강화·사망 및 숫자 키 실습을 확인했다. 복수 적중은 테스트에서 플레이어 위치를 지정했다. Recovery Ability 회수 후에도 마나가 20 → 25로 올랐고, GE 제거 후에는 25에 머물고 Looping Cue도 끝났다.

파티클과 음원은 활성 개수로 검사했다. 렌더 화면과 실제 스피커 소리는 직접 확인하지 않았다.

GASChecks는 선택적으로 실행하는 회귀 테스트다. 일반 Debug·Release 빌드와 PIE에서는 실행되지 않으며 새 Ability를 등록할 필요도 없다. 스크립트가 Tests/GAS를 별도 실행 파일로 빌드한다.

자동 검사 파일은 `Tests/GAS/` 아래의 `GASChecks.cpp`, `GASGraphChecks.cpp`, `GASLifetimeChecks.cpp`, `GASCueChecks.cpp`, `GASAudioChecks.cpp`다. Lua 호출·패턴은 05에서 다룬다. 네트워크, Montage, Ability Task는 구현 범위 밖이다.

[초기 구현 검증 기록 · 이전 이름 포함](https://app.notion.com/p/42b4b0d64c34810f88e3e62555867643)

</details>

---

<a id="team"></a>

# 플레이어·보스·잡몹 전투를 함께 개발하기

GAS는 캐릭터의 ASC에서 Ability를 실행하고 Effect로 Attribute나 Tag를 바꾸며 Cue로 소리와 시각 효과를 재생하는 시스템이다.

- **공통 기반은 구현되어 있다.** 각 파트는 CharacterBase AttributeSet을 상속하고 공통 GE와 Tag를 사용한다. player combat 담당이 다른 두 파트에 사용법을 공유한다.
- **파트별**　player combat, boss combat, monsters combat은 각자 Ability, Cue, 파생 AttributeSet과 전용 GE를 만든다.
- **읽는 순서**　구현 방법은 01 체험과 F 흐름 → 02 구현 6단계 → 03 강공격 만들기의 데모 코드를 참고한다. 실제 게임의 설계는 이 절의 기준을 따른다.

## 구현된 공통 기반

Player Lab은 계속 `Demo.*`를 사용한다. 게임용 캐릭터에는 아래 기반을 직접 연결한다. Tag는 `Engine/AbilitySystem/GameplayTags.h`에 선언되어 있다. C++ 이름은 `TAG_Data_Damage`, `TAG_Character_Boss`처럼 점을 밑줄로 바꾸고 `TAG_`를 붙인다.

| 항목 | 이름 | 내용 |
| --- | --- | --- |
| Tag | `Data.MaxHealth` | 초기화 Spec에 넣는 캐릭터별 최대 체력이다. |
| Tag | `Data.Damage` | 공격 Ability가 Spec에 양수 피해량을 넣고 피해 GE가 같은 키로 읽는다. |
| Tag | `State.Dead` | 사망한 대상에 남겨 중복 사망 판정과 추가 피격을 막는다. |
| Gameplay Event Tag | `Event.Death` | 사망을 판정한 순간 대상의 사망 처리 로직에 한 번 보낸다. |
| Tag | `Character.Player`, `Character.Boss`, `Character.Monster` | 캐릭터 ASC에 종류를 나타내는 Tag 하나를 부여한다. |
| 부모 AttributeSet | `UCharacterBaseAttributeSet` | Health, MaxHealth, Damage를 정의한다. Damage는 피해량을 잠시 담는 메타 Attribute다. |
| 피해 GE | `GE_CharacterBase_DecreaseHealth` | Instant. SetByCaller로 `Data.Damage`를 읽어 Damage에 AddBase로 더한다. |
| 초기화 GE | `GE_CharacterBase_Init` | Instant Override. MaxHealth부터 Health 순으로 Base Value를 `Data.MaxHealth` 값으로 설정한다. |

`State.Stunned`는 필요하면 추가한다. 현재 공통 피해 GE에는 Cue Tag가 없다. 적중 연출은 각 파트가 맡는다.

### 피해와 사망은 어디서 처리할까?

Health를 직접 깎는 대신 Damage를 거치면 Health 제한, 사망 판정, 향후 방어력 계산을 공통 피해 경로 한 곳에서 처리할 수 있다.

1. 대상의 부모 AttributeSet이 `PostGameplayEffectExecute`에서 Damage를 읽고 0으로 비운다.
2. Health의 Base Value에서 피해량을 빼고 0부터 MaxHealth까지로 제한한다. ASC가 활성 Modifier를 반영해 Current Value를 다시 계산한다.
3. Health의 Current Value가 양수에서 0으로 바뀌고 `State.Dead`가 없으면 사망을 한 번 판정한다. 대상에 `State.Dead`를 붙이고 `Event.Death`를 보낸다. 이후 재시작·클리어·제거는 각 파트가 처리한다.

Base 차감과 Current 기준 사망 판정은 [구현 1단계의 UDemoAttributeSet 코드](#step-1)와 같은 규칙이다. 회복이 필요하면 `GE_CharacterBase_IncreaseHealth`를 같은 Instant·SetByCaller 방식으로 추가하고, 회복량을 Health의 Base Value에 더해 MaxHealth로 제한한다.

`Source/Engine/Private/AbilitySystem/CharacterBase/UCharacterBaseAttributeSet.cpp` · 소스 원문

```cpp
#include "Engine/AbilitySystem/CharacterBase/UCharacterBaseAttributeSet.h"

#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AActor.h"
#include <algorithm>

namespace Engine {
    void UCharacterBaseAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) {
        PreAttributeBaseChange(Attribute, NewValue);
    }

    void UCharacterBaseAttributeSet::PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& NewValue) const {
        if (Attribute == GetHealthAttribute()) {
            NewValue = std::clamp(NewValue, 0.f, std::max(0.f, GetMaxHealth()));
        } else if (Attribute == GetMaxHealthAttribute()) {
            NewValue = std::max(0.f, NewValue);
        }
    }

    void UCharacterBaseAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) {
        if (Data.EvaluatedAttribute != GetDamageAttribute()) {
            return;
        }
        const float Damage = GetDamage();
        InitDamage(0.f);
        if (Damage <= 0.f) return;
        // Apply future defense mitigation here or in the GE execution, never both.
        const float Before = GetHealth();
        SetHealth(Data.Target.GetNumericAttributeBase(GetHealthAttribute()) - Damage);
        // A Health change delegate may itself have delivered lethal damage.
        if (Before > 0 && GetHealth() <= 0 && Data.Target.IsPlaying() &&
            !Data.Target.HasMatchingGameplayTag(TAG_State_Dead)) {
            FGameplayEventData Event;
            Event.Instigator = Data.EffectSpec.Instigator;
            Event.Target = CoreUObject::MakeObjectRef(Data.Target.GetAvatarActor());
            Event.EventMagnitude = Damage;
            Data.Target.AddLooseGameplayTag(TAG_State_Dead);
            Data.Target.HandleGameplayEvent(TAG_Event_Death, Event);
        }
    }
}
```

### 초기화 GE에 Instant를 쓰는 이유

MaxHealth를 먼저 100으로 설정하고 Health의 Base Value가 0에서 시작한다고 하자. 다른 Modifier는 없고, 아래 Infinite GE는 주기 실행 없이 계속 활성인 경우다.

| 초기화 방법 | 초기 Base / Current | 피해 20을 받은 뒤 |
| --- | --- | --- |
| Infinite · AddBase +100 | 0 / 100 | Base에서 20을 빼도 하한 0에 걸린다. 활성 Modifier가 계속 100을 더해 Current는 100이다. |
| Infinite · Override 100 | 0 / 100 | 활성 Override가 Current를 100으로 고정해 피해가 표시되지 않는다. |
| Instant · 초기값 100 | 100 / 100 | Base와 Current가 모두 80이 된다. 이후 회복도 Base에 반영된다. |

초기화 Spec에 양수 `Data.MaxHealth`를 넣는다. 누락하면 GE는 두 값을 바꾸지 않고 적용을 거부한다. Health는 현재 MaxHealth로 제한되므로 MaxHealth부터 설정한다.

**부활 절차**　먼저 `ASC->RemoveLooseGameplayTag(TAG_State_Dead)`로 사망 표시를 제거한다. 그다음 `Data.MaxHealth`를 채운 초기화 GE를 다시 적용하고 성공 여부를 확인한다. 초기화 GE 자체는 Dead Tag를 제거하지 않는다.

**알려진 경계 사례**　Health 보너스로 Current가 양수인 동안 Base가 0이 되면, 나중에 보너스 제거로 Current가 0이 되어도 피해 후처리가 실행되지 않아 사망 판정이 나지 않는다.

`Source/Engine/Private/AbilitySystem/CharacterBase/GE_CharacterBase.cpp` · 소스 원문

```cpp
#include "Engine/AbilitySystem/CharacterBase/GE_CharacterBase.h"
#include "Engine/AbilitySystem/CharacterBase/UCharacterBaseAttributeSet.h"
#include "Engine/AbilitySystem/GameplayTags.h"

namespace Engine {
    GE_CharacterBase_DecreaseHealth::GE_CharacterBase_DecreaseHealth() {
        DurationPolicy = EGameplayEffectDurationType::Instant;
        Modifiers.push_back({UCharacterBaseAttributeSet::GetDamageAttribute(), EGameplayModOp::AddBase,
                             FGameplayEffectMagnitude::SetByCaller(TAG_Data_Damage)});
    }

    GE_CharacterBase_Init::GE_CharacterBase_Init() {
        DurationPolicy = EGameplayEffectDurationType::Instant;
        const auto InitialHealth = FGameplayEffectMagnitude::SetByCaller(TAG_Data_MaxHealth);
        // Health is clamped against the current MaxHealth.
        Modifiers.push_back({UCharacterBaseAttributeSet::GetMaxHealthAttribute(), EGameplayModOp::Override, InitialHealth});
        Modifiers.push_back({UCharacterBaseAttributeSet::GetHealthAttribute(), EGameplayModOp::Override, InitialHealth});
    }
}
```

**검사 근거**　`Tests/GAS/GASChecks.cpp`의 `CheckCharacterBase`에서 위 세 경우를 확인했다. Instant Override는 기존 Health 35를 100으로 덮어썼고 피해 20을 받은 뒤 Base·Current 모두 80이 됐다. Infinite 보너스 +10을 따로 적용한 경우 Base는 60 → 40, Current는 70 → 50 → 보너스 제거 후 40이었다. 반복 피해에도 Dead Count와 Death Event 횟수는 각각 1이었다. 필수 값 누락은 거부됐고, 체력 1000으로 부활한 뒤 다시 사망하면 Death Event가 한 번 더 발생했다.

## 공통과 파트별을 나누는 기준

| 구분 | 공통 | 파트별 |
| --- | --- | --- |
| Attribute | Health, MaxHealth, Damage | 파생 Set의 고유 스탯 |
| Effect | 초기화·피해 GE | Cost·Cooldown·버프·디버프 GE |
| Tag | 피해량·사망·캐릭터 종류 | Ability 식별자와 전용 상태 |
| Ability | 없음 | 입력·AI가 요청하는 공격과 패턴 |
| Cue | 없음 | 적중·상태·패턴의 소리와 시각 효과 |

**다른 파트의 계산식이 읽는 스탯은 UCharacterBaseAttributeSet에, 자기 파트만 읽는 스탯은 파생 AttributeSet에 둔다.** 플레이어의 공격 계산이 보스 Defense를 읽는다면 Defense는 부모에 둔다. 보스만 쓰는 Groggy와 플레이어만 쓰는 Stamina는 각자의 파생에 둔다.

### 공통 GE가 파생 AttributeSet에도 적용되는 이유

`Source/Engine/Private/AbilitySystem/UAbilitySystemComponent.cpp:73–76`의 `FindAttributeSetFor`는 `Set->IsA(Attribute.GetAttributeSetClass())`가 참인 첫 Set을 반환한다. 부모의 `GetDamageAttribute()`를 지정한 GE가 보스의 파생 Set에서도 상속한 Damage를 찾는 이유다.

캐릭터 ASC에는 해당 파트의 파생 Set만 등록한다. 부모를 따로 등록하면 먼저 찾은 Set이 선택된다. 파생에서 후처리를 확장할 때는 부모의 피해 처리를 한 번 호출한다.

실제 Hunter의 파생 Set은 Stamina와 Spirit 등을 추가한다. 부모의 Health·MaxHealth·Damage는 다시 선언하지 않는다. 공통 피해 GE가 Health를 줄여도 Stamina는 그대로다.

`Source/Engine/Public/Engine/AbilitySystem/HunterEffects.h` · 소스 원문

```cpp
    UCLASS()
    class UHunterAttributeSet : public Engine::UCharacterBaseAttributeSet {
        GENERATED_BODY()
    public:
        FHunterLoadout Loadout;
        ATTRIBUTE_ACCESSORS(UHunterAttributeSet, MaxStamina)
        ATTRIBUTE_ACCESSORS(UHunterAttributeSet, Stamina)
        ATTRIBUTE_ACCESSORS(UHunterAttributeSet, Spirit)
        ATTRIBUTE_ACCESSORS(UHunterAttributeSet, SpiritLevel)
        ATTRIBUTE_ACCESSORS(UHunterAttributeSet, MaxFlaskCharges)
        ATTRIBUTE_ACCESSORS(UHunterAttributeSet, FlaskCharges)
        void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;
        void PreAttributeBaseChange(const FGameplayAttribute& Attribute, float& Value) const override;
        void PreAttributeChange(const FGameplayAttribute& Attribute, float& Value) override;
        void PostAttributeChange(const FGameplayAttribute& Attribute, float Previous, float Value) override;
    private:
        UPROPERTY(Transient)
        FGameplayAttributeData mMaxStamina{100.f};
        UPROPERTY(Transient)
        FGameplayAttributeData mStamina{100.f};
        UPROPERTY(Transient)
        FGameplayAttributeData mSpirit{0.f};
        UPROPERTY(Transient)
        FGameplayAttributeData mSpiritLevel{0.f};
        UPROPERTY(Transient)
        FGameplayAttributeData mMaxFlaskCharges{3.f};
        UPROPERTY(Transient)
        FGameplayAttributeData mFlaskCharges{3.f};
    };
```

### 계산식과 대상 필터는 어디에 둘까?

`FGameplayEffectMagnitude`는 Constant와 SetByCaller만 지원한다. UE의 AttributeBased나 MMC처럼 다른 스탯을 읽어 Magnitude를 계산하는 옵션은 없다. 계산식은 데모 `UDemoManaExecution`처럼 Execution에 두거나 AttributeSet에서 처리한다.

공용 피해 공식이 필요해지면 `GE_CharacterBase_DecreaseHealth`에 Execution을 붙인다. Execution의 출력은 기존 Modifier에 추가되므로 기존 Damage Modifier를 제거하고 계산한 피해량만 한 번 출력한다.

**Player는 Boss·Monster만, Boss·Monster는 Player만 공격한다. State.Dead 대상은 제외한다.** 공통 필터 함수는 만들지 않는다. 각 공격 Ability가 적중 시점에 대상 ASC의 구체적인 Character Tag와 사망 여부를 검사한다.

## 역할별로 어디까지 구현할까?

각 캐릭터에 ASC와 해당 파트의 파생 AttributeSet을 준비하고, 그 캐릭터가 쓸 Ability를 부여한다. **언제 시도할지** 는 입력·AI가 결정하고, **시작할 수 있는지** 는 ASC와 Ability가 검사한다.

| 담당 | 시작 조건과 전투 로직 | 참고할 데모 |
| --- | --- | --- |
| 플레이어 | 키로 공격 요청. 사거리·배율·Cost를 정하고 자원 UI와 사망 후 재시작을 연결한다. | MeleeSlash의 SetByCaller, Focus의 Stacking, 마나 Delegate |
| 보스 | 페이즈와 거리로 패턴 선택. 예고 동작·다단히트·기절 면역·클리어 처리를 정한다. | Recovery의 Required Tag, Ability 취소, GE의 공격 차단 |
| 잡몹 | AI가 사거리 안에서 공격 요청. 취소 후 추적 재개와 사망 후 제거를 연결한다. | GiveAbility, mOnAbilityEnded, Death Event |

입력과 AI 모두 `TryActivateAbilityByTag`를 쓸 수 있다. `Success`는 실행이 시작됐다는 뜻이다. AI가 다음 행동으로 넘어갈 조건은 Ability 종료와 상태 Tag 제거 중에서 선택한다.

**예를 들어 보스의 회복 패턴** 에 Recovery를 응용하면, GA는 GE를 적용하고 곧바로 끝난다. 다음 패턴을 회복이 끝난 뒤 시작하려면 AI가 Recovering Tag의 Count가 0이 되는 시점을 기다린다. 플레이어 UI도 같은 Tag를 구독해 상태 아이콘을 숨길 수 있다.

## 이렇게 나누면 어떤 이점이 있을까?

- **병렬 개발**　피해를 주고받는 규칙이 같으면 플레이어 담당자는 표적으로 강공격을 완성하고, 보스 담당자는 별도로 페이즈와 피격 반응을 개발할 수 있다.
- **변경 범위가 작아진다.** 강공격 배율은 해당 GA에서, 공통 체력 제한은 AttributeSet에서, 베기 소리는 Cue에서 바꾼다. 다른 캐릭터의 공격 코드를 일일이 고칠 필요가 없다.
- **같은 기준으로 문제를 찾는다.** 공격이 시작되지 않으면 활성화 결과와 상태 Tag를, 동작만 나오면 Notify와 대상 판정을, 체력만 줄면 Cue 등록과 에셋을 확인한다.

## 보스·잡몹 담당자가 시작할 때

1. **고유 스탯**　부모를 상속한 파생 Set을 만들고 ASC에서 `InitAttributeSet<T>()`로 등록한다. 고유 스탯이 없다면 부모 Set만 쓴다.
2. **캐릭터 초기화**　권장 위치는 캐릭터의 부모 BeginPlay 호출 후 ASC가 플레이 중이고 Set 등록이 끝난 시점이다. `AddLooseGameplayTag`로 종류 하나를 붙이고 `auto Init = ASC->MakeOutgoingSpec(GE_CharacterBase_Init::StaticClass());`로 Spec을 만든다. `Init.SetSetByCallerMagnitude(TAG_Data_MaxHealth, 1000.f);`로 체력을 지정한 뒤 `bool Applied = false;`와 `ASC->ApplyGameplayEffectSpecToSelf(Init, &Applied);`로 적용하고 성공 여부를 확인한다. 캐릭터에 자동 적용되지는 않는다.
3. **첫 공격**　[구현 4단계의 MeleeSlash](#step-4)와 [강공격 만들기](#heavy)를 참고해 전용 Ability를 만들고 `GiveAbility`로 부여한다. 데모의 Set·Tag·GE 참조는 게임용으로 교체한다.
4. **피해 전달**　Hit Notify에서 대상을 거른다. 공격자 ASC의 `MakeOutgoingSpec(GE_CharacterBase_DecreaseHealth::StaticClass())`으로 Spec을 만들고 `Spec.SetSetByCallerMagnitude(TAG_Data_Damage, Damage)`로 양수 피해량을 넣는다.
5. **적중 연출**　`bool Applied = false;`를 준비하고 `ASC->ApplyGameplayEffectSpecToTarget(Spec, TargetASC, &Applied)`를 호출한다. Instant는 활성 Handle이 남지 않으므로 Applied로 성공을 확인한 뒤 파트 전용 Cue를 재생한다.
6. **사망 후처리**　전투 시작 전에 대상 ASC의 `GetGameplayEventDelegate(TAG_Event_Death)`에 콜백을 등록한다. 이때 이미 State.Dead가 붙어 있으므로 보스는 클리어, 잡몹은 제거를 처리한다. 공격 취소와 늦은 Notify 무시도 각 파트가 연결한다.

7. **판단과 패턴**　Ability는 C++로 만들고 보스·몬스터의 요청 시점과 패턴은 Lua로 작성한다. [05 · Lua에서 GAS 사용하기](#lua-gas)를 참고한다.

<a id="player-travel"></a>

## Hunter 플레이어의 Pawn 교체와 씬 전환

Controller는 기존대로 입력을 Pawn에 전달한다. Hunter의 ASC는 PlayerState가 소유하고 빙의한 Pawn이 Avatar가 된다. 캐릭터 코드에서는 `UAbilitySystemComponent::Find(Pawn)`, 상태 코드에서는 `State->GetAbilitySystemComponent()`로 접근한다. Hunter도 PlayerState가 ASC를 소유한다. Lab은 UDemoAttributeSet과 Demo.*를 쓰고, Hunter는 UCharacterBaseAttributeSet을 상속한 UHunterAttributeSet 하나를 쓴다. Hunter 대시는 Stamina 100 중 30을 쓰며 마지막 대시 1초 뒤부터 0.1초마다 2씩 회복한다. 태도 공격은 Spirit을 쓴다. 월드 간 CapturePlayerState와 RestorePlayerState는 Hunter용이며 Lab의 Mana·Focus를 저장하지 않는다.

**같은 월드**에서는 `Controller->Possess(NewPawn)`만 호출한다. 이전 공격을 취소하고 Notify와 지속 Cue를 새 Pawn에 연결한다. 기존 ASC와 GA_Yado 핸들은 유지한다. 이전 Avatar에서 얻은 Lua ASC 핸들과 구독은 새 Pawn에서 다시 얻는다.

**다른 월드**로 이동할 때는 씬 로더가 아래 순서를 연결해야 한다. API는 세션의 GameInstance 하나를 공유하는 로컬 플레이어 한 명을 대상으로 한다.

1. 입력을 멈추고 기존 월드 EndPlay 전에 `Session->CapturePlayerState(*OldController->GetPlayerState())`를 호출한다. Controller와 State가 유효한지 먼저 확인한다. 실패하면 이동을 중단한다.
2. 새 월드 BeginPlay 후 `NewController->EnsurePlayerState()`로 상태를 얻는다. 새 ASC가 플레이 중이고 기본 Stamina 회복 외의 활성 GE가 없는 시점에 `Session->RestorePlayerState(*State)`를 호출한다. 복원 성공은 스냅샷을 한 번 소비한다.
3. 새 Pawn을 빙의하고 입력과 UI를 연결한다. 이미 자동 빙의했다면 첫 전투·입력 전에 복원한다. 복원 후 초기화 GE를 다시 적용하지 않는다.
4. 로딩을 취소하면 `Session->DiscardPlayerState()`로 임시 데이터를 버린다. 복원 성공 전까지 기존 월드를 유지하고 실패 시 기존 입력을 재개하는 것은 로더의 책임이다.

플레이어 ASC에는 `UCharacterBaseAttributeSet`을 상속한 `UHunterAttributeSet` 하나를 등록한다. 부모 Set은 별도 등록하지 않는다. Health는 부모의 Attribute로 조회하거나 Hunter Set에서 읽는다.

대시는 Stamina 30을 사용하고 최대치는 100이다. 마지막 대시 후 1초가 지나면 0.1초마다 2를 회복한다. 태도 공격의 Spirit 규칙은 별개다. [Hunter 조작과 Ability 구성](YadoPlaytest.md)에서 자세한 내용을 확인한다.

저장 대상은 Health·MaxHealth·Spirit·SpiritLevel·Stamina·MaxStamina의 Base, 장비 설정, 사망 Tag, 남은 회복 대기 시간과 Ability Cooldown이다. Cooldown은 클래스 기본 정의를 쓰는 비주기 유한 GE만 넘기며 로딩 중에는 시간이 줄지 않는다. 일반 버프·입력 버퍼·Actor 참조·구독·핸들은 넘기지 않는다. Health 0도 복원한다. 새 ASC에서 GA_Yado와 Character.Player를 다시 연결한다.

검사 예시는 `Tests/GAS/GASChecks.cpp`의 `CheckPlayerTravel`에 있다. 로컬 Hunter 에셋이 없으면 기본 상태 전환 검사만 실행한다.

## 첫 통합에서 함께 확인할 것

1. 플레이어와 잡몹이 번갈아 공격한다. 맞은 쪽의 체력만 줄고 적중 Cue는 한 번만 나오는지 확인한다.
2. 보스와 잡몹을 같은 편으로 두고 범위 공격을 쓴다. 아군은 피해를 받지 않고 적은 정한 횟수만큼 맞는지 확인한다.
3. 타격 직전에 공격자를 기절시키거나 처치한다. 취소된 공격의 늦은 Notify가 피해를 주지 않는지 확인한다.
4. 세 캐릭터의 체력을 각각 0으로 만든다. 사망 처리는 한 번만 실행되고 각자의 재시작·클리어·제거로 이어지는지 확인한다.
5. 강화 두 개 중 하나를 제거한다. 남은 강화와 상태 아이콘이 유지되고, 마지막 GE가 끝나면 Current Value가 복원되는지 확인한다.
6. 주기 GE를 적용한 직후 Ability를 끝내거나 회수한다. 주기 실행은 이어지고, GE를 직접 해제하면 추가 실행과 Looping Cue가 함께 멈추는지 확인한다.

## 팀 결정 사항

| 항목 | 결정 내용 또는 남은 선택지 |
| --- | --- |
| 방어력 · 결정 필요 | 공통 피해 GE의 Execution과 부모 AttributeSet 중 어디에서 방어력을 반영할지 정한다. 한 곳에서만 계산한다. |
| 다단히트 · 결정 필요 | 같은 대상을 공격당 한 번만 맞힐지, Hit Notify마다 다시 맞힐지 정한다. 각 Ability의 적중 기록만 바뀐다. |
| Lua · 확정 | C++ Ability, Lua에서 호출·패턴. 공통 GE를 그대로 사용한다. |
| Mana·AttackPower 위치 · 결정 필요 | 두 Attribute를 각각 판단한다. 다른 파트의 계산식이 읽으면 부모에, 자기 파트만 읽으면 파생 Set에 둔다. |

---

<a id="lua-gas"></a>

# Lua에서 GAS 사용하기

**Ability는 C++로 만든다. Lua는 언제 어떤 Ability를 요청할지 결정한다.** 보스의 페이즈 전환이나 몬스터의 거리 판단은 Lua에, Cost·Cooldown·Notify·적중 판정·피해 GE·Cue는 각 파트의 C++ Ability에 둔다. Lua로 Ability 자체를 정의하는 브리지는 없다.

## 시작 전에 준비할 것

1. [팀 협업 규칙](#team)을 따라 캐릭터에 ASC를 붙이고 부모 또는 파생 AttributeSet 하나를 초기화한다. 예제에서는 플레이어에도 ASC와 `Character.Player`가 필요하다.
2. 몬스터 담당자가 C++ 공격 Ability와 `Ability.Attack.Monster.Melee` Tag를 만들고, 그 Tag를 AbilityTags에 넣은 뒤 몬스터 ASC에 Ability를 부여한다. **이 공격과 Tag는 저장소에 없다.** 기존 공격을 쓰려면 예제의 `attack`을 실제 등록한 이름으로 바꾼다.
3. 몬스터에 Lua Script Component를 붙이고 `Scripts/MonsterCombat.lua`를 지정한다. 예제는 컴포넌트의 BeginPlay 순서에 의존하지 않도록 첫 Tick에서 초기화한다.

## Lua API

`local asc = Actor:GetAbilitySystem()`으로 시작한다. Actor와 ASC는 약한 참조다. 유효하지 않은 Actor, ASC가 없는 Actor, 플레이가 끝난 ASC를 사용하면 Lua 오류가 난다. `?`는 생략 가능하거나 nil일 수 있다는 뜻이다.

| 호출 | 반환 | 용도 |
| --- | --- | --- |
| `actor:GetAbilitySystem()` | AbilitySystem | 해당 Actor의 ASC 핸들 |
| `asc:HasTag(tag)` | boolean | 하위 Tag도 포함해 검사 |
| `asc:GetTagCount(tag)` | integer | 현재 Count |
| `asc:AddLooseTag(tag)` | 없음 | Loose Count 추가 |
| `asc:RemoveLooseTag(tag)` | 없음 | Loose Count 하나 제거 |
| `asc:GetBase(attribute)` | number | Base Value |
| `asc:GetCurrent(attribute)` | number | Current Value |
| `asc:GiveAbility(className)` | AbilityHandle | C++ Ability 부여 |
| `asc:RemoveAbility(handle)` | boolean | 부여한 ASC에서 회수 |
| `asc:TryActivateAbilityByTag(tag)` | string | Success, OnCooldown, TagsBlocked, NotGranted 등 |
| `asc:CancelAbilitiesWithTag(tag)` | 없음 | 일치하는 활성 Ability 취소 |
| `asc:IsAbilityActive(tag)` | boolean | 일치하는 Ability 중 하나라도 활성인지 검사 |
| `asc:ApplyEffectToSelf(className, values?)` | boolean, EffectHandle? | 자신에게 적용 |
| `asc:ApplyEffectToTarget(target, className, values?)` | boolean, EffectHandle? | 대상 Actor에 적용 |
| `asc:RemoveEffect(handle)` | boolean | 대상 ASC에서 지속 GE 제거 |
| `asc:OnTagChanged(tag, callback)` | GASSubscription | Count가 바뀔 때마다 호출 |
| `asc:OnAttributeChanged(attribute, callback)` | GASSubscription | Current 변경 전후 값 |
| `asc:OnGameplayEvent(tag, callback)` | GASSubscription | Gameplay Event 수신 |
| `subscription:Disconnect()` | 없음 | 구독 해제. 이미 해제된 경우에도 호출 가능 |

### 이름과 결과 읽기

- Tag는 등록된 문자열을 쓴다. Attribute는 `UCharacterBaseAttributeSet.Health`처럼 클래스명과 Attribute 이름을 점으로 연결한다. 파생 Set의 고유 Attribute도 같은 형식이다. **체력은 GE로만 변경한다.** 직접 설정하는 Lua API는 없다.
- 클래스 이름은 등록된 C++ 파생 클래스명이다. 잘못된 Tag·클래스·Attribute, 대상에 없는 Attribute 조회는 Lua 오류다. Ability 활성화 실패는 결과 문자열로 구분한다. `Success`는 요청이 받아들여졌다는 뜻이다.
- SetByCaller는 `{ ["Data.MaxHealth"] = 1000 }`처럼 등록된 Tag와 유한한 숫자로 전달한다. 필수 값 누락 등 GE 적용 거부 시 `false, nil`, Instant 성공 시 `true, nil`, 지속 GE 성공 시 `true, handle`을 받는다. 지속 GE는 적용받은 ASC에서 제거한다.

### 구독 수명과 콜백

- BeginPlay나 Tick 등 실행 중인 인스턴스에서 구독한다. Tag 콜백은 `function(count)`, Attribute 콜백은 `function(old, new)`, Event 콜백은 `function(payload)`다.
- `payload.Instigator`와 `payload.Target`은 약한 Actor 핸들이다. 사용 전에 `:IsValid()`로 확인한다. `payload.EventMagnitude`는 숫자다.
- 구독은 등록한 스크립트에 속한다. 필요가 끝나면 반환받은 토큰의 `:Disconnect()`를 호출한다. 토큰 변수를 버리는 것만으로는 해제되지 않는다. 인스턴스 종료·핫 리로드 교체·액터 파괴·PIE 종료 때 자동으로 정리된다.
- 콜백은 동기적으로 실행되며 GAS를 다시 호출할 수 있다. 같은 이벤트를 무한히 재발생시키지 않는다. 콜백 오류나 중첩 한도 초과 시 해당 인스턴스가 멈추고 구독이 해제된다.

## 몬스터 패턴 예제

첫 Tick에서 종류를 표시하고 MaxHealth가 0일 때만 체력을 1000으로 초기화한다. 핫 리로드 후에도 남은 체력이 유지된다. 0.2초마다 살아 있는 플레이어가 거리 1.5 안에 있는지 확인한다. 실제 적중 여부는 C++ Ability가 타격 시점에 다시 판정한다.

`Templates/ThirdPerson/Content/Scripts/MonsterCombat.lua` · 소스 원문

```lua
-- C++: attach an ASC, initialize a CharacterBase set and grant an attack
-- with the registered Tag below. The C++ Ability owns hit tests and damage.
local attack = "Ability.Attack.Monster.Melee"
local asc, death
local stopped = false
local delay = 0

function Tick(dt)
    if stopped then return end
    -- Wait until all components have completed BeginPlay.
    if not asc then
        asc = Actor:GetAbilitySystem()
        if asc:HasTag("State.Dead") then
            stopped = true
            return
        end
        death = asc:OnGameplayEvent("Event.Death", function(payload)
            stopped = true
        end)
        if not asc:HasTag("Character.Monster") then
            asc:AddLooseTag("Character.Monster")
        end
        -- Hot reload must not refill a living monster's health.
        if asc:GetBase("UCharacterBaseAttributeSet.MaxHealth") == 0 then
            local ok = asc:ApplyEffectToSelf("GE_CharacterBase_Init", { ["Data.MaxHealth"] = 1000 })
            assert(ok, "Monster initialization failed")
        end
    end
    delay = delay - dt
    if stopped or delay > 0 then return end
    delay = 0.2
    local player = World.GetPlayerPawn()
    if not player or not player:IsValid() then return end
    local offset = player:GetActorLocation() - Actor:GetActorLocation()
    if offset:Length() > 1.5 then return end
    local target = player:GetAbilitySystem()
    if not target:HasTag("Character.Player") or target:HasTag("State.Dead") then return end
    if not asc:IsAbilityActive(attack) then
        local result = asc:TryActivateAbilityByTag(attack)
        assert(result ~= "NotGranted", "Grant the monster attack in C++ first")
    end
end

function EndPlay()
    if death then death:Disconnect() end
end
```

`Event.Death`를 받으면 패턴을 멈춘다. 이 예제는 부활 후 자동으로 재개하지 않는다. 부활을 쓰는 파트는 초기화 성공 후 패턴 상태도 다시 시작한다.

타입 정의는 `Resources/Lua/Macaw.d.lua`, 바인딩은 `Source/Engine/Private/FLuaGASBindings.cpp`, 자체 검사는 `Tests/GAS/FLuaGASChecks.cpp`에 있다.
