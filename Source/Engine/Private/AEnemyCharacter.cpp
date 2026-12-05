#include "Engine/AEnemyCharacter.h"

#include "Asset/AI/UBehaviorTree.h"
#include "Asset/AI/UBTComposite_Sequence.h"
#include "Asset/AI/UBTComposite_Selector.h"
#include "Core/Log/Log.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/AbilitySystem/CharacterBase/GE_CharacterBase.h"
#include "Engine/AbilitySystem/CharacterBase/UCharacterBaseAttributeSet.h"
#include "Engine/AbilitySystem/GA_Dodge.h"
#include "Engine/AbilitySystem/GA_Approach.h"
#include "Engine/AbilitySystem/GA_MeleeAttack.h"
#include "Engine/AbilitySystem/GA_WaterfowlDance.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AI/UBTTask_ActivateAbility.h"
#include "Engine/AI/UBTTask_MoveTo.h"
#include "Engine/AI/UBTTask_Strafe.h"
#include "Engine/Animation/FAnimNode_StateMachine.h"
#include "Engine/Animation/UAnimInstance.h"
#include "Engine/Component/UBehaviorTreeComponent.h"
#include "Engine/Component/UBlackboardComponent.h"
#include "Engine/Component/UPathFollowingComponent.h"
#include "Engine/Navigation/UNavigationSystem.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <utility>

namespace Engine {

    DEFINE_LOG_CATEGORY_STATIC(LogEnemyCharacter, Log, All);

    namespace {
        bool IsCombatAbilityActive(const Engine::UAbilitySystemComponent& AbilitySystem) {
            return AbilitySystem.IsAbilityActive(TAG_Character_Ability_Attack) || AbilitySystem.IsAbilityActive(TAG_Character_Ability_Approach) || AbilitySystem.IsAbilityActive(TAG_Character_Ability_Dodge);
        }
    }

    AEnemyCharacter::AEnemyCharacter() = default;
    AEnemyCharacter::~AEnemyCharacter() = default;

    bool AEnemyCharacter::InitializeDefaultComponents() {
        return Engine::ACharacter::InitializeDefaultComponents()
            && AddComponent(CoreUObject::NewObject<Engine::UBehaviorTreeComponent>())
            && AddComponent(CoreUObject::NewObject<Engine::UBlackboardComponent>())
            && AddComponent(CoreUObject::NewObject<Engine::UPathFollowingComponent>())
            && AddComponent(CoreUObject::NewObject<Engine::UAbilitySystemComponent>());
    }

    void AEnemyCharacter::BeginPlay() {
        Engine::ACharacter::BeginPlay();
        mNextDodgeCheckTime = 0.0f;
        mBehaviorPausedForDodge = false;
        mDeathStarted = false;
        mHitReactionRequested = false;
        mInitialTree.reset();
        mWeaponPivot.Reset();
        mWeaponBoneIndex = InvalidIndex;

        if (Engine::USkeletalMeshComponent* Mesh = GetMesh()) {
            Mesh->GetPrimaryComponentTick().AddPrerequisite(GetPrimaryActorTick());
            for (const std::unique_ptr<Engine::UActorComponent>& Component : GetComponents()) {
                if (Component->GetName() == "WeaponPivot") {
                    mWeaponPivot = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::USceneComponent>(Component.get()));
                    break;
                }
            }
            if (mWeaponPivot.Get() != nullptr) {
                mWeaponBoneIndex = Mesh->GetBoneIndex("R_Blade");
            }
        }

        if (Engine::UAbilitySystemComponent* AbilitySystem = GetComponentByClass<Engine::UAbilitySystemComponent>()) {
            AbilitySystem->GiveAbility(Engine::GA_MeleeAttack::StaticClass());
            AbilitySystem->GiveAbility(Engine::GA_WaterfowlDance::StaticClass());
            AbilitySystem->GiveAbility(Engine::GA_Approach::StaticClass());
            const Engine::FGameplayAbilitySpecHandle DodgeHandle = AbilitySystem->GiveAbility(Engine::GA_Dodge::StaticClass());
            const Engine::UCharacterBaseAttributeSet* Attributes = AbilitySystem->InitAttributeSet<Engine::UCharacterBaseAttributeSet>();
            if (Attributes != nullptr && Attributes->GetMaxHealth() <= 0.0f) {
                Engine::FGameplayEffectSpec InitialHealth = AbilitySystem->MakeOutgoingSpec(Engine::GE_CharacterBase_Init::StaticClass());
                InitialHealth.SetSetByCallerMagnitude(TAG_Data_MaxHealth, 1000.0f);
                AbilitySystem->ApplyGameplayEffectSpecToSelf(InitialHealth);
            }

            if (Attributes != nullptr) {
                AbilitySystem->GetGameplayAttributeValueChangeDelegate(Engine::UCharacterBaseAttributeSet::GetHealthAttribute()).Add(
                    [this, AbilitySystem, DodgeHandle](const Engine::FGameplayAttribute&, float Previous, float Current) {
                        if (Current >= Previous) {
                            return;
                        }
                        if (Engine::FGameplayAbilitySpec* Spec = AbilitySystem->FindAbilitySpecFromHandle(DodgeHandle)) {
                            static_cast<Engine::GA_Dodge*>(Spec->Instance.get())->RecordDamage(Previous - Current);
                        }
                        if (Current > 0.0f) {
                            PlayHitReaction(*AbilitySystem);
                        }
                    });
            }
        }

        // 체력과 피격 처리는 입장 즉시 준비하고, 자동 시작을 끈 배치는 전투 명령까지 대기
        if (mStartCombatOnBeginPlay) {
            StartCombat();
        }
    }

    bool AEnemyCharacter::StartCombat() {
        if (!HasBegunPlay() || mDeathStarted || mInitialApproachDistance <= 0.0f) {
            return false;
        }
        // 회피 도중에는 트리가 잠시 정지하므로 IsRunning 대신 최초로 시작한 트리의 소유권으로 중복 호출 판정
        if (mInitialTree != nullptr) {
            return true;
        }

        Engine::UWorld* World = GetWorld();
        const Engine::ACharacter* Target = CoreUObject::Cast<Engine::ACharacter>(World->GetInputTarget());
        if (Target == nullptr || Target == this) {
            return false;
        }

        Engine::UBehaviorTreeComponent* BehaviorTree = GetComponentByClass<Engine::UBehaviorTreeComponent>();
        if (BehaviorTree == nullptr) {
            return false;
        }

        Engine::UNavigationSystem* Navigation = World->GetSubsystem<Engine::UNavigationSystem>();
        Core::FString Error;
        if (Navigation != nullptr && Navigation->GetDefaultNavData() == nullptr && !Navigation->BuildNavigation(Error)) {
            MACAW_LOG(LogEnemyCharacter, Warning, "Cannot prepare startup movement: {}", Error);
        }

        auto Tree = CoreUObject::NewObject<Asset::UBehaviorTree>();
        mCombatSelector = CoreUObject::NewObject<Asset::UBTComposite_Selector>();
        Tree->SetRootNode(mCombatSelector.get());
        mWaterfowlDance = CoreUObject::NewObject<Engine::UBTTask_ActivateAbility>();
        mWaterfowlDance->SetAbilityTag(TAG_Character_Ability_Attack_WaterfowlDance);
        mCombatSelector->AddChild(*mWaterfowlDance);
        mApproach = CoreUObject::NewObject<Engine::UBTTask_ActivateAbility>();
        mApproach->SetAbilityTag(TAG_Character_Ability_Approach);
        mCombatSelector->AddChild(*mApproach);
        mInitialSequence = CoreUObject::NewObject<Asset::UBTComposite_Sequence>();
        mCombatSelector->AddChild(*mInitialSequence);

        mInitialStrafe = CoreUObject::NewObject<Engine::UBTTask_Strafe>();
        mInitialSequence->AddChild(*mInitialStrafe);

        mInitialMoveTo = CoreUObject::NewObject<Engine::UBTTask_MoveTo>();
        mInitialMoveTo->SetPlayerApproachDistance(mInitialApproachDistance);
        mInitialMoveTo->SetPlayerApproachDistanceProvider([this](float DefaultDistance, bool InRangeOnly) {
            Engine::UAbilitySystemComponent* AbilitySystem = GetComponentByClass<Engine::UAbilitySystemComponent>();
            Engine::FGameplayAbilitySpec* Spec = AbilitySystem != nullptr ? AbilitySystem->FindAbilitySpecByTag(TAG_Character_Ability_Attack_Melee) : nullptr;
            Engine::GA_MeleeAttack* Attack = Spec != nullptr ? CoreUObject::Cast<Engine::GA_MeleeAttack>(Spec->Instance.get()) : nullptr;
            if (Attack == nullptr) {
                return InRangeOnly ? 0.0f : DefaultDistance;
            }

            Attack->SetTrackSlashMinimumDistances(mTrackSlashMinimumDistance, mTrackSlash1MinimumDistance);
            Attack->SetAttackChainLimits(mMaxAttackChainCount, mMaxAttackChainTime, mAttackRestTime);
            return Attack->PrepareAttack(DefaultDistance, InRangeOnly);
        });
        mInitialSequence->AddChild(*mInitialMoveTo);

        mInitialAttack = CoreUObject::NewObject<Engine::UBTTask_ActivateAbility>();
        mInitialAttack->SetAbilityTag(TAG_Character_Ability_Attack_Melee);
        mInitialSequence->AddChild(*mInitialAttack);

        // 트리를 실제로 기동한 뒤에만 시작 완료로 기록. 실패 시 다음 호출에서 기동 재시도
        if (!BehaviorTree->StartTree(*Tree, Engine::EBTExecutionMode::Looped)) {
            return false;
        }
        mInitialTree = std::move(Tree);
        return true;
    }

    void AEnemyCharacter::Tick(float DeltaTime) {
        Engine::ACharacter::Tick(DeltaTime);
        if (mDeathStarted || !HasBegunPlay()) {
            return;
        }

        Engine::UAbilitySystemComponent* AbilitySystem = GetComponentByClass<Engine::UAbilitySystemComponent>();
        Engine::UBehaviorTreeComponent* BehaviorTree = GetComponentByClass<Engine::UBehaviorTreeComponent>();
        if (AbilitySystem == nullptr || !AbilitySystem->IsPlaying()) {
            return;
        }

        const Engine::UCharacterBaseAttributeSet* Attributes = AbilitySystem->GetAttributeSet<Engine::UCharacterBaseAttributeSet>();
        if (Attributes != nullptr && Attributes->GetHealth() <= 0.0f) {
            mDeathStarted = true;
            if (!AbilitySystem->HasMatchingGameplayTag(TAG_State_Dead)) {
                AbilitySystem->AddLooseGameplayTag(TAG_State_Dead);
            }
            if (BehaviorTree != nullptr) {
                BehaviorTree->StopLogic();
            }
            AbilitySystem->CancelAbilities();
            ConsumeMovementInputVector();
            GetCharacterMovement()->StopMovementImmediately();
            if (Engine::USkeletalMeshComponent* Mesh = GetMesh()) {
                Mesh->SetAnimGraphBool("Dead", true);
            }
            return;
        }

        if (mInitialTree == nullptr || BehaviorTree == nullptr) {
            return;
        }

        constexpr float WaterfowlDanceYawRate = 300.0f;
        constexpr float DodgeYawRate = 150.0f;
        if (AbilitySystem->IsAbilityActive(TAG_Character_Ability_Attack_WaterfowlDance) || AbilitySystem->IsAbilityActive(TAG_Character_Ability_Approach)) {
            UpdateFacingTowardsTarget(DeltaTime, WaterfowlDanceYawRate);
            return;
        }
        if (AbilitySystem->IsAbilityActive(TAG_Character_Ability_Dodge)) {
            UpdateFacingTowardsTarget(DeltaTime, DodgeYawRate);
            return;
        }
        if (AbilitySystem->IsAbilityActive(TAG_Character_Ability_Attack_Melee)) {
            const Engine::FGameplayAbilitySpec* Spec = AbilitySystem->FindAbilitySpecByTag(TAG_Character_Ability_Attack_Melee);
            if (Engine::GA_MeleeAttack* Attack = Spec != nullptr ? CoreUObject::Cast<Engine::GA_MeleeAttack>(Spec->Instance.get()) : nullptr) {
                Attack->TickAttackFacing(DeltaTime);
            }
            return;
        }
        if (mBehaviorPausedForDodge) {
            mBehaviorPausedForDodge = false;
            if (!AbilitySystem->HasMatchingGameplayTag(TAG_State_Dead) && !AbilitySystem->HasMatchingGameplayTag(TAG_Character_State_Dead)) {
                BehaviorTree->StartLogic();
            }
            return;
        }

        const float Now = GetWorld()->GetTimeSeconds();
        if (!BehaviorTree->IsRunning() || Now < mNextDodgeCheckTime) {
            return;
        }

        constexpr float DodgeCheckInterval = 0.35f;
        mNextDodgeCheckTime = Now + DodgeCheckInterval;
        static thread_local std::mt19937 Random = std::mt19937{std::random_device{}()};
        std::bernoulli_distribution TryDodge{0.45};
        if (TryDodge(Random) && AbilitySystem->TryActivateAbilityByTag(TAG_Character_Ability_Dodge) == Engine::EAbilityActivationResult::Success
            && AbilitySystem->IsAbilityActive(TAG_Character_Ability_Dodge)) {
            BehaviorTree->StopLogic();
            ConsumeMovementInputVector();
            GetCharacterMovement()->StopMovementImmediately();
            mBehaviorPausedForDodge = true;
            UpdateFacingTowardsTarget(DeltaTime, DodgeYawRate);
        }
    }

    void UAnimNotifyState_LockStumble::NotifyBegin(Engine::USkeletalMeshComponent& Mesh, const Core::FString&, double) {
        Engine::AEnemyCharacter* Enemy = CoreUObject::Cast<Engine::AEnemyCharacter>(Mesh.GetOwner());
        if (Enemy != nullptr && Enemy->GetMesh() == &Mesh) {
            ++Enemy->mStumbleLockCount;
        }
    }

    void UAnimNotifyState_LockStumble::NotifyEnd(Engine::USkeletalMeshComponent& Mesh, const Core::FString&) {
        Engine::AEnemyCharacter* Enemy = CoreUObject::Cast<Engine::AEnemyCharacter>(Mesh.GetOwner());
        if (Enemy != nullptr && Enemy->GetMesh() == &Mesh && Enemy->mStumbleLockCount > 0) {
            --Enemy->mStumbleLockCount;
        }
    }

    void AEnemyCharacter::PlayHitReaction(Engine::UAbilitySystemComponent& AbilitySystem) {
        if (mStumbleLockCount > 0) {
            return;
        }

        const Engine::AActor* Player = GetWorld()->GetInputTarget();
        Engine::USkeletalMeshComponent* Mesh = GetMesh();
        if (Player == nullptr || Player == this || Player->IsPendingDestroy() || Mesh == nullptr) {
            return;
        }

        const FTransform Transform = GetActorTransform();
        const FVector Offset = Player->GetActorLocation() - Transform.mLocation;
        const FVector AwayFromPlayer = FVector{-Offset.x, -Offset.y, 0.0f};
        const float Forward = AwayFromPlayer.Dot(Transform.mRotation.ForwardVector());
        const float Right = AwayFromPlayer.Dot(Transform.mRotation.RightVector());

        // HitReactionDirection in AG_Malenia: 0 = none, 1 = left, 2 = right, 3 = back, 4 = forward.
        const Int32 Direction = std::abs(Right) > std::abs(Forward) ? (Right < 0.0f ? 1 : 2) : (Forward > 0.0f ? 4 : 3);
        mHitReactionRequested = Mesh->SetAnimGraphInt("HitReactionDirection", Direction);
        if (mHitReactionRequested && IsCombatAbilityActive(AbilitySystem)) {
            FGameplayTagContainer CombatTags;
            CombatTags.AddTag(TAG_Character_Ability_Attack);
            CombatTags.AddTag(TAG_Character_Ability_Approach);
            CombatTags.AddTag(TAG_Character_Ability_Dodge);
            AbilitySystem.CancelAbilities(&CombatTags);
        }
    }

    void AEnemyCharacter::OnSkeletalPoseUpdated(const Engine::USkeletalMeshComponent& Mesh) {
        if (mHitReactionRequested && &Mesh == GetMesh()) {
            const Engine::UAnimInstance* Instance = Mesh.GetAnimInstance();
            const Engine::FAnimNode_StateMachine* StateMachine = Instance != nullptr ? dynamic_cast<const Engine::FAnimNode_StateMachine*>(Instance->GetRootNode()) : nullptr;
            const Engine::UAbilitySystemComponent* AbilitySystem = GetComponentByClass<Engine::UAbilitySystemComponent>();

            // AG_Malenia assigns state IDs 30 through 33 to the four stumble clips.
            const Int32 Current = StateMachine != nullptr ? StateMachine->GetCurrentState() : -1;
            const Int32 Target = StateMachine != nullptr ? StateMachine->GetTargetState() : -1;
            const bool StumbleStarted = (Current >= 30 && Current <= 33) || (Target >= 30 && Target <= 33);
            if (StumbleStarted || mDeathStarted || StateMachine == nullptr || (AbilitySystem != nullptr && IsCombatAbilityActive(*AbilitySystem))) {
                GetMesh()->SetAnimGraphInt("HitReactionDirection", 0);
                mHitReactionRequested = false;
            }
        }

        Engine::USceneComponent* Pivot = mWeaponPivot.Get();
        FTransform BoneTransform;
        if (Pivot == nullptr || &Mesh != GetMesh() || !Mesh.GetBoneWorldTransform(mWeaponBoneIndex, BoneTransform)) {
            return;
        }

        FTransform PivotTransform = Pivot->GetTransform();
        PivotTransform.mLocation = BoneTransform.mLocation;
        PivotTransform.mRotation = BoneTransform.mRotation;
        Pivot->SetTransform(PivotTransform);
    }

    void AEnemyCharacter::ConstrainRootMotionTransform(FTransform& Transform) const {
        const Engine::UAbilitySystemComponent* AbilitySystem = GetComponentByClass<Engine::UAbilitySystemComponent>();
        if (AbilitySystem == nullptr) {
            return;
        }

        const bool Approaching = AbilitySystem->IsAbilityActive(TAG_Character_Ability_Approach);
        const bool WaterfowlDancing = AbilitySystem->IsAbilityActive(TAG_Character_Ability_Attack_WaterfowlDance);
        const FTransform ActorTransform = GetActorTransform();
        const FVector Origin = ActorTransform.mLocation;
        const FVector Move = Transform.mLocation - Origin;
        if (!Approaching && !WaterfowlDancing) {
            if (!AbilitySystem->IsAbilityActive(TAG_Character_Ability_Attack_Melee)) {
                return;
            }

            const Engine::USkeletalMeshComponent* Mesh = GetMesh();
            const Engine::UAnimInstance* AnimInstance = Mesh != nullptr ? Mesh->GetAnimInstance() : nullptr;
            const FVector Forward = ActorTransform.mRotation.ForwardVector();
            if (AnimInstance == nullptr || !AnimInstance->GetBoolVariable("Attacking")
                || Move.x * Forward.x + Move.y * Forward.y <= 0.0f) {
                return;
            }
        }

        const Engine::AActor* Target = GetWorld()->GetInputTarget();
        if (Target == nullptr || Target == this || Target->IsPendingDestroy()) {
            return;
        }

        const FVector Offset = Target->GetActorLocation() - Origin;
        const FVector HorizontalOffset = FVector{Offset.x, Offset.y, 0.0f};
        const float Distance = HorizontalOffset.Length();
        if (Distance <= 0.0001f) {
            Transform.mLocation.x = Origin.x;
            Transform.mLocation.y = Origin.y;
            return;
        }

        const float StopDistance = Approaching ? 2.0f : 1.0f;
        const FVector Direction = HorizontalOffset / Distance;
        const float Advance = Move.Dot(Direction);
        const float AllowedAdvance = std::max(Distance - StopDistance, 0.0f);
        Transform.mLocation -= Direction * std::max(Advance - AllowedAdvance, 0.0f);
    }

    void AEnemyCharacter::UpdateFacingTowardsTarget(float DeltaTime, float YawRate) {
        const Engine::AActor* Target = GetWorld()->GetInputTarget();
        if (Target == nullptr || Target == this || DeltaTime <= 0.0f) {
            return;
        }

        FTransform Transform = GetActorTransform();
        const FVector Offset = Target->GetActorLocation() - Transform.mLocation;
        if (Offset.x * Offset.x + Offset.y * Offset.y <= 0.0001f) {
            return;
        }

        constexpr float RadiansToDegrees = 180.0f / std::numbers::pi_v<float>;
        const FRotator Facing = FRotator{Transform.mRotation};
        const float TargetYaw = std::atan2(Offset.y, Offset.x) * RadiansToDegrees;
        const float YawError = std::remainder(TargetYaw - Facing.yaw, 360.0f);
        const float MaxTurn = YawRate * DeltaTime;
        if (std::abs(YawError) > 0.01f) {
            Transform.mRotation = FQuat{FRotator{Facing.pitch, Facing.yaw + std::clamp(YawError, -MaxTurn, MaxTurn), Facing.roll}};
            SetActorTransform(Transform);
        }
    }

}
