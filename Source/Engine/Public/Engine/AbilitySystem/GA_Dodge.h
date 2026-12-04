#pragma once

#include "Engine/AbilitySystem/UGameplayAbility.h"

#include <deque>

#include "GA_Dodge.generated.h"

namespace Engine {

    UCLASS()
    class GA_Dodge : public UGameplayAbility {
        GENERATED_BODY()

    public:
        GA_Dodge();
        void RecordDamage(float Damage);
        bool TryActivateForCombo();
        EAbilityActivationResult CanActivateAbility() const override;
        void ActivateAbility(const FGameplayEventData* TriggerEventData) override;

    private:
        struct FDamageSample {
            float Time;
            float Damage;
        };

        void OnDodgeEnd(const FGameplayEventData&);

        std::deque<FDamageSample> mRecentDamage;
        float mReadyAt = 0.0f;
        bool mComboActivationRequested = false;
    };

}
