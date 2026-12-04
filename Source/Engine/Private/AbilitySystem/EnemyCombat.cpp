#include "Engine/AbilitySystem/EnemyCombat.h"

#include "Asset/Animation/UAnimSequence.h"
#include "Core/Log/Log.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/AEnemyCharacter.h"
#include "Engine/ATestCharacter.h"
#include "Engine/AbilitySystem/CharacterBase/GE_CharacterBase.h"
#include "Engine/AbilitySystem/CharacterBase/UCharacterBaseAttributeSet.h"
#include "Engine/AbilitySystem/GA_MeleeAttack.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/Animation/FAnimNode_SequencePlayer.h"
#include "Engine/Animation/UAnimInstance.h"
#include "Engine/Component/UBehaviorTreeComponent.h"
#include "Engine/Component/USkeletalMeshComponent.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"
#include "PhysicsRuntime/FBodyInstance.h"
#include "PhysicsRuntime/FPhysicsScene.h"

#include <algorithm>
#include <cmath>

namespace Engine {
    DEFINE_LOG_CATEGORY_STATIC(LogEnemyCombat, Log, All);

    namespace {
        int Frame(AActor& Actor) { return static_cast<int>(std::lround(Actor.GetWorld()->GetTimeSeconds() * 60.f)); }
        FVector Up(float Height) { return {0, 0, Height}; }
        FVector Lerp(FVector A, FVector B, float T) { return A + (B - A) * T; }

        bool Alive(AActor& Actor) {
            auto* ASC = UAbilitySystemComponent::Find(&Actor);
            return ASC && ASC->IsPlaying() && !ASC->HasMatchingGameplayTag(TAG_State_Dead);
        }

        bool Blocked(AActor& Source, AActor& Target, FVector Start, FVector End, float Radius) {
            auto* Scene = Source.GetWorld()->GetPhysicsScene();
            if (!Scene || !Scene->IsInitialized() || (End - Start).Length() < .001f) return false;
            PhysicsRuntime::FBodySweepHit Hit{};
            return Scene->SweepSphere(Start, End - Start, Core::FLength::FromBase(Radius), Hit,
                [&](const PhysicsRuntime::FBodyInstance& Body) {
                    auto* C = Body.GetOwnerComponent();
                    return C && (C->GetOwner() == &Source || C->GetOwner() == &Target);
                });
        }

        struct FHurtVolume {
            FVector Head, Body;
            float HeadRadius, Radius, HalfAxis;
        };

        FHurtVolume HurtVolume(AActor& Actor) {
            const auto P = Actor.GetActorLocation();
            if (auto* Character = CoreUObject::Cast<ACharacter>(&Actor)) {
                auto* Capsule = Character->GetCapsuleComponent();
                const float R = Capsule->GetScaledCapsuleRadius().GetBase();
                const float H = Capsule->GetScaledCapsuleHalfHeight().GetBase();
                FVector Head = P + Up(H - .2f);
                auto* Mesh = Character->GetMesh();
                FTransform Bone;
                if (Mesh && Mesh->GetBoneWorldTransform(Mesh->GetBoneIndex("Head"), Bone)) {
                    Head = Bone.mLocation + Up(.08f);
                }
                return {Head, P, .22f, R, H - R};
            }
            const float S = std::abs(Actor.GetActorTransform().mScale.z);
            return {P + Up(1.55f * S), P + Up(.78f * S), .22f*S, .40f*S, .40f*S};
        }

        // Sample the swept blade at <=8 cm spacing in time and along the edge.
        // The small margin accounts for gaps and the thickness of the blade.
        const char* Sweep(const FHurtVolume& V, FVector A0, FVector B0, FVector A1, FVector B1, FVector& Point) {
            const auto Steps = [](float Length) { return std::clamp(int(std::ceil(Length/.08f)), 1, 128); };
            const int TimeSteps = Steps(std::max((A1-A0).Length(), (B1-B0).Length()));
            const int EdgeSteps = Steps(std::max((B0-A0).Length(), (B1-A1).Length()));
            bool Body = false;
            for (int I = 0; I <= TimeSteps; ++I) {
                auto A = Lerp(A0, A1, float(I)/TimeSteps), B = Lerp(B0, B1, float(I)/TimeSteps);
                for (int J = 0; J <= EdgeSteps; ++J) {
                    auto P = Lerp(A, B, float(J)/EdgeSteps);
                    if ((P-V.Head).Length() <= V.HeadRadius+.065f) {
                        Point = P;
                        return "head";
                    }
                    auto D = P - V.Body;
                    D.z -= std::clamp(D.z, -V.HalfAxis, V.HalfAxis);
                    if (!Body && D.Length() <= V.Radius+.065f) {
                        Point = P;
                        Body = true;
                    }
                }
            }
            return Body ? "body" : nullptr;
        }

        bool ApplyDamage(AActor& From, AActor& To, float Damage, FVector Point, const char* Part) {
            auto* Source = UAbilitySystemComponent::Find(&From);
            auto* Target = UAbilitySystemComponent::Find(&To);
            auto Spec = Source->MakeOutgoingSpec(GE_CharacterBase_DecreaseHealth::StaticClass());
            Spec.SetSetByCallerMagnitude(TAG_Data_Damage, Damage);
            Spec.bHasHitLocation = true;
            Spec.HitLocation = Point;
            bool Applied = false;
            Source->ApplyGameplayEffectSpecToTarget(Spec, Target, &Applied);
            if (Applied) {
                MACAW_LOG(LogEnemyCombat, Log, "f={} {} -> {} {} damage={} hp={}", Frame(From),
                    From.GetName(), To.GetName(), Part, Damage, Target->GetNumericAttribute(UCharacterBaseAttributeSet::GetHealthAttribute()));
            }
            return Applied;
        }

        void Incoming(AActor& Enemy, ATestCharacter& Player, int Pulse, float Damage, FVector Point) {
            const bool Defended = Player.Combat.TryDefend();
            MACAW_LOG(LogEnemyCombat, Log, "f={} {} contact pulse={} defended={}", Frame(Enemy), Enemy.GetName(), Pulse, Defended);
            if (!Defended && ApplyDamage(Enemy, Player, Damage, Point, "player")) Player.Combat.React();
        }

        // 30 Hz attack frames, tuned around R_Blade swings. Index follows GA_MeleeAttack.
        struct FWindow { float Start, End; };
        struct FBladeAttack { const char* Clip; FWindow Hits[2]; };
        constexpr FBladeAttack Attacks[] = {
            {"Swing", {{31,39}}}, {"LeftUpwardSlash", {{22,29}}}, {"SideSlash", {{8,15}}},
            {"DownwardSlash", {{7,13},{29,36}}}, {"LeftSpinningSlash", {{30,36}}},
            {"TrackSlash", {{72,81},{93,99}}}, {"BackstepSlash", {{7,11},{23,29}}},
            {"TrackSlash_1", {{28,35}}}, {"RightSpinningSlash", {{39,46}}}, {"UpwardSlash", {{9,16}}}
        };
    }

    GE_EnemyFlinch::GE_EnemyFlinch() {
        DurationPolicy = EGameplayEffectDurationType::HasDuration;
        DurationMagnitude = FGameplayEffectMagnitude::Constant(.42f);
        GrantedTags.AddTag(TAG_Character_State_Stunned);
        CancelAbilityTags.AddTag(TAG_Character_Ability_Attack);
    }

    UEnemyCombatComponent::UEnemyCombatComponent() { SetTickGroup(ETickingGroup::PostUpdateWork); }

    void FEnemyCombat::Enable(AActor& Enemy) {
        auto* Combat = Enemy.GetComponentByClass<UEnemyCombatComponent>();
        if (Combat && Combat->mEnabled) return;
        if (!UAbilitySystemComponent::Find(&Enemy)) Enemy.AddComponent(CoreUObject::NewObject<UAbilitySystemComponent>());
        auto* ASC = UAbilitySystemComponent::Find(&Enemy);
        if (!ASC || !ASC->IsPlaying() || !ASC->InitAttributeSet<UCharacterBaseAttributeSet>()) return;
        auto Spec = ASC->MakeOutgoingSpec(GE_CharacterBase_Init::StaticClass());
        Spec.SetSetByCallerMagnitude(TAG_Data_MaxHealth, CoreUObject::Cast<AEnemyCharacter>(&Enemy) ? 600.f : 70.f);
        ASC->ApplyGameplayEffectSpecToSelf(Spec);
        if (!Combat) {
            Enemy.AddComponent(CoreUObject::NewObject<UEnemyCombatComponent>());
            Combat = Enemy.GetComponentByClass<UEnemyCombatComponent>();
        }
        if (Combat) {
            Combat->mEnabled = true;
            MACAW_LOG(LogEnemyCombat, Log, "f={} ready {}", Frame(Enemy), Enemy.GetName());
        }
    }

    int FEnemyCombat::HitEnemies(ATestCharacter& Player, FVector PrevBase, FVector PrevTip, FVector Base, FVector Tip,
                                float Damage, Core::TArray<CoreUObject::TObjectRef<AActor>>& HitActors) {
        if (!Alive(Player)) return 0;
        Core::TArray<CoreUObject::TObjectRef<AActor>> Enemies;
        for (auto* Level : Player.GetWorld()->GetActiveLevels()) {
            if (!Level) continue;
            for (const auto& Actor : Level->GetActors()) {
                if (Actor && Actor->GetComponentByClass<UEnemyCombatComponent>()) {
                    Enemies.push_back(CoreUObject::MakeObjectRef(Actor.get()));
                }
            }
        }
        int Hits = 0;
        for (const auto& Ref : Enemies) {
            auto* Enemy = Ref.Get();
            if (!Enemy || !Alive(*Enemy)) continue;
            auto* Combat = Enemy->GetComponentByClass<UEnemyCombatComponent>();
            if (!Combat || !Combat->mEnabled) continue;
            if (std::any_of(HitActors.begin(), HitActors.end(), [Enemy](const auto& A){return A.Get() == Enemy;})) continue;
            FVector Point;
            auto* Part = Sweep(HurtVolume(*Enemy), PrevBase, PrevTip, Base, Tip, Point);
            if (!Part || Blocked(Player, *Enemy, Player.GetActorLocation(), Point, .02f)) continue;
            if (!ApplyDamage(Player, *Enemy, Damage, Point, Part)) continue;
            HitActors.push_back(Ref);
            ++Hits;
            if (!Alive(*Enemy)) {
                Combat->Interrupt();
                Combat->mDefeated = true;
                Combat->mWasVisible = Enemy->IsVisible();
                Enemy->SetVisible(false);
                if (auto* Boss = CoreUObject::Cast<AEnemyCharacter>(Enemy)) {
                    Combat->mCapsuleCollision = Boss->GetCapsuleComponent()->GetCollisionEnabled();
                    Boss->GetCapsuleComponent()->SetCollisionEnabled(PhysicsRuntime::ECollisionEnabled::NoCollision);
                }
            } else if (!CoreUObject::Cast<AEnemyCharacter>(Enemy)) {
                auto* ASC = UAbilitySystemComponent::Find(Enemy);
                ASC->ApplyGameplayEffectSpecToSelf(ASC->MakeOutgoingSpec(GE_EnemyFlinch::StaticClass()));
                Combat->Interrupt();
            }
            Player.Combat.Contact(Point);
        }
        return Hits;
    }

    void UEnemyCombatComponent::Interrupt() {
        auto* Owner = GetOwner();
        auto* ASC = UAbilitySystemComponent::Find(Owner);
        if (mLungeTime >= 0.f) ASC->RemoveLooseGameplayTag(TAG_Character_State_Attacking);
        mLungeTime = mPreviousFrame = -1.f;
        mRecovery = .35f;
        mInterrupted = true;
        if (auto* BT = Owner->GetComponentByClass<UBehaviorTreeComponent>()) BT->StopLogic();
        ASC->CancelAbilities();
        if (auto* Boss = CoreUObject::Cast<AEnemyCharacter>(Owner)) Boss->GetCharacterMovement()->StopMovementImmediately();
        MACAW_LOG(LogEnemyCombat, Log, "f={} {} interrupted", Frame(*Owner), Owner->GetName());
    }

    void UEnemyCombatComponent::EndPlay() {
        if (mDefeated && GetOwner()) {
            GetOwner()->SetVisible(mWasVisible);
            if (auto* Boss = CoreUObject::Cast<AEnemyCharacter>(GetOwner()); Boss && Boss->GetCapsuleComponent()) {
                Boss->GetCapsuleComponent()->SetCollisionEnabled(mCapsuleCollision);
            }
        }
        mDefeated = false;
        mEnabled = mInterrupted = false;
        mLungeTime = mPreviousFrame = -1.f;
        mRecovery = 0.f;
        mSerial = mHitMask = 0;
        UActorComponent::EndPlay();
    }

    void UEnemyCombatComponent::Tick(float DeltaTime) {
        if (!mEnabled || DeltaTime <= 0 || !Alive(*GetOwner())) return;
        auto* Player = CoreUObject::Cast<ATestCharacter>(GetWorld()->GetInputTarget());
        if (!Player || !Player->Combat.Ready()) return;
        if (!Alive(*Player) || UAbilitySystemComponent::Find(GetOwner())->HasMatchingGameplayTag(TAG_Character_State_Stunned)) {
            if (!mInterrupted) Interrupt();
            return;
        }
        if (mInterrupted) {
            mInterrupted = false;
            if (auto* BT = GetOwner()->GetComponentByClass<UBehaviorTreeComponent>()) BT->StartLogic();
            MACAW_LOG(LogEnemyCombat, Log, "f={} {} resumed", Frame(*GetOwner()), GetOwner()->GetName());
        }
        if (auto* Boss = CoreUObject::Cast<AEnemyCharacter>(GetOwner())) TickBlade(*Boss, *Player);
        else TickWraith(*Player, DeltaTime);
    }

    void UEnemyCombatComponent::TickBlade(AEnemyCharacter& Enemy, ATestCharacter& Player) {
        const auto* Spec = UAbilitySystemComponent::Find(&Enemy)->FindAbilitySpecByTag(TAG_Character_Ability_Attack_Melee);
        const auto* Ability = Spec ? CoreUObject::Cast<GA_MeleeAttack>(Spec->Instance.get()) : nullptr;
        if (!Ability || !Ability->IsActive() || Ability->AttackIndex() < 0 ||
            Ability->AttackIndex() >= static_cast<int>(std::size(Attacks))) return;
        const auto& Attack = Attacks[Ability->AttackIndex()];
        auto* Mesh = Enemy.GetMesh();
        auto* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
        if (!Anim) return;
        if (mSerial != Ability->AttackSerial()) {
            mSerial = Ability->AttackSerial();
            mHitMask = 0;
            mPreviousFrame = -1.f;
            MACAW_LOG(LogEnemyCombat, Log, "f={} {} attack={} serial={}", Frame(Enemy), Enemy.GetName(), Attack.Clip, mSerial);
        }

        // Evaluated graph nodes expose playback time even during blends.
        float Now = -1.f;
        for (const auto& Visit : Anim->GetDebugVisits()) {
            if (!Visit.mNode || Visit.mNode->GetNodeType() != "Sequence Player") continue;
            const auto* Node = static_cast<const FAnimNode_SequencePlayer*>(Visit.mNode);
            if (Node->mSequence && Node->mSequence->GetName().find(Attack.Clip) != Core::FString::npos) {
                Now = float(Node->GetAccumulatedTime() * 30.0);
                break;
            }
        }
        FTransform Bone;
        if (Now < 0 || !Mesh->GetBoneWorldTransform(Mesh->GetBoneIndex("R_Blade"), Bone)) {
            mPreviousFrame = -1.f;
            return;
        }
        const FVector A = Bone.mLocation;
        const FVector B = Bone.TransformPosition({.002f, -.428f, 2.399f});
        if (mPreviousFrame < 0 || Now < mPreviousFrame) {
            mBase = A;
            mTip = B;
            mPreviousFrame = Now;
        }
        for (int I = 0; I < 2; ++I) {
            auto [Start, End] = Attack.Hits[I];
            if (End <= 0 || Now < Start || mPreviousFrame > End || (mHitMask & (1u << I))) continue;
            const float Span = std::max(Now - mPreviousFrame, 1.e-6f);
            const float T0 = std::clamp((Start - mPreviousFrame)/Span, 0.f, 1.f);
            const float T1 = std::clamp((End - mPreviousFrame)/Span, T0, 1.f);
            FVector Point;
            if (!Sweep(HurtVolume(Player), Lerp(mBase,A,T0), Lerp(mTip,B,T0),
                       Lerp(mBase,A,T1), Lerp(mTip,B,T1), Point) ||
                Blocked(Enemy, Player, Enemy.GetActorLocation(), Point, .02f)) continue;
            mHitMask |= 1u << I;
            Incoming(Enemy, Player, I+1, 18.f, Point);
            if (!Alive(Player)) break;
        }
        mPreviousFrame = Now;
        mBase = A;
        mTip = B;
    }

    void UEnemyCombatComponent::TickWraith(ATestCharacter& Player, float DeltaTime) {
        auto& Enemy = *GetOwner();
        auto* ASC = UAbilitySystemComponent::Find(&Enemy);
        const FVector P = Enemy.GetActorLocation();
        const FVector Center = P + Up(.85f);
        auto Move = [&](float Distance) {
            const FVector Delta = mDirection * Distance;
            if (!Blocked(Enemy, Player, Center, Center+Delta, .32f)) Enemy.AddActorWorldOffset(Delta);
        };
        if (mLungeTime < 0.f) {
            mRecovery = std::max(0.f, mRecovery - DeltaTime);
            if (mRecovery > 0.f) return;
            auto Delta = Player.GetActorLocation() - Center;
            if (std::abs(Delta.z) > 1.5f || Delta.Length() > 10.f) return;
            Delta.z = 0;
            if (Delta.Length() > .01f) mDirection = Delta.Normalized();
            auto Pose = Enemy.GetActorTransform();
            Pose.mRotation = FQuat{FRotator{0.f, std::atan2(mDirection.y, mDirection.x)*57.29578f, 0.f}};
            Enemy.SetActorTransform(Pose);
            if (Delta.Length() > 1.65f) {
                Move(std::min(2.f*DeltaTime, Delta.Length()-1.6f));
                return;
            }
            ASC->AddLooseGameplayTag(TAG_Character_State_Attacking);
            mLungeTime = 0.f;
            mHitMask = 0;
            MACAW_LOG(LogEnemyCombat, Log, "f={} {} windup", Frame(Enemy), Enemy.GetName());
        }
        // The field shrouds are static props. Telegraph a body lunge by
        // drifting back, commit to that heading, then recover without tracking.
        constexpr float Windup = .72f, End = 1.f;
        auto Offset = [](float T) {
            return -.44f * std::min(T/Windup, 1.f) + 1.55f*std::clamp((T-Windup)/(End-Windup), 0.f, 1.f);
        };
        const float T0 = mLungeTime, T1 = T0 + DeltaTime;
        mLungeTime = T1;
        Move(Offset(T1)-Offset(T0));
        if (T1 >= Windup && !mHitMask) {
            const FVector Next = Enemy.GetActorLocation() + Up(.85f);
            FVector Point;
            auto V = HurtVolume(Player);
            V.Radius += .34f;
            if (Sweep(V, Center, Center, Next, Next, Point) &&
                !Blocked(Enemy, Player, Next, Player.GetActorLocation(), .02f)) {
                mHitMask = 1;
                Incoming(Enemy, Player, 1, 9.f, Point);
            }
        }
        if (T1 >= End) {
            ASC->RemoveLooseGameplayTag(TAG_Character_State_Attacking);
            mLungeTime = -1.f;
            mRecovery = 1.5f;
        }
    }
}
