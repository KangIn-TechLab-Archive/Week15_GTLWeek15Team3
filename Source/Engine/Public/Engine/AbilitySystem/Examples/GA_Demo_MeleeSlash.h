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
