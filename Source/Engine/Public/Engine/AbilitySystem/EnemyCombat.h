#pragma once

#include "Core/Math/FVector.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/AbilitySystem/UGameplayEffect.h"
#include "Engine/Component/UActorComponent.h"
#include "PhysicsRuntime/CollisionTypes.h"
#include "EnemyCombat.generated.h"

namespace Engine {
    class ATestCharacter;
    class AEnemyCharacter;

    class FEnemyCombat {
    public:
        static void Enable(AActor& Enemy);
        static int HitEnemies(ATestCharacter& Player, FVector PrevBase, FVector PrevTip,
                              FVector Base, FVector Tip, float Damage,
                              Core::TArray<CoreUObject::TObjectRef<AActor>>& HitActors);
    };

    UCLASS()
    class GE_EnemyFlinch : public UGameplayEffect {
        GENERATED_BODY()
    public:
        GE_EnemyFlinch();
    };

    UCLASS()
    class UEnemyCombatComponent : public Engine::UActorComponent {
        GENERATED_BODY()
    public:
        UEnemyCombatComponent();
        void Tick(float DeltaTime) override;
        void EndPlay() override;

    private:
        friend class FEnemyCombat;
        void TickBlade(AEnemyCharacter& Enemy, ATestCharacter& Player);
        void TickWraith(ATestCharacter& Player, float DeltaTime);
        void Interrupt();

        bool mEnabled{};
        bool mInterrupted{};
        bool mDefeated{}, mWasVisible{};
        PhysicsRuntime::ECollisionEnabled mCapsuleCollision{};
        Uint64 mSerial{};
        unsigned mHitMask{};
        FVector mBase{}, mTip{};
        float mPreviousFrame{-1.f};

        FVector mDirection{};
        float mLungeTime{-1.f}, mRecovery{};
    };
}
