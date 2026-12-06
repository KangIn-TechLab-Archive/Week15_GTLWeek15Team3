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
#include "Engine/Component/UBoxComponent.h"
#include "Engine/Component/USphereComponent.h"
#include "Engine/AbilitySystem/GA_MeleeAttack.h"
#include "Engine/AbilitySystem/GA_WaterfowlDance.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/MaleniaCombatSound.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AI/UBTTask_ActivateAbility.h"
#include "Engine/AI/UBTTask_MoveTo.h"
#include "Engine/AI/UBTTask_Strafe.h"
#include "Engine/Animation/FAnimNode_StateMachine.h"
#include "Engine/Animation/UAnimInstance.h"
#include "Engine/Collision/FHitResult.h"
#include "Engine/Component/UParticleSystemComponent.h"
#include "Engine/Component/UPointLightComponent.h"
#include "Engine/Component/UBehaviorTreeComponent.h"
#include "Engine/Component/UBlackboardComponent.h"
#include "Engine/Component/UPathFollowingComponent.h"
#include "Engine/Navigation/UNavigationSystem.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <numbers>
#include <random>
#include <string_view>
#include <utility>

namespace Engine {

    DEFINE_LOG_CATEGORY_STATIC(LogEnemyCharacter, Log, All);

    namespace {
        constexpr float HiltLightDuration = 0.10f;
        constexpr float HiltLightIntensity = 1.25f;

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
        mDodgeCompleted = false;
        mSideDodgeAfterStumble = false;
        mDeathStarted = false;
        mStumbleInterruptedAttacks = 0;
        mRecentHitTimes[0] = mRecentHitTimes[1] = -2.0f;
        mQuickCounterReadyAt = 0.0f;
        mQuickCounterPending = false;
        mBackstepAfterStumble = false;
        mCounterAttackAfterStumble = false;
        mHitReactionRequested = false;
        mHitReactionOwnsStunnedTag = false;
        mInitialTree.reset();
        mWeaponPivot.Reset();
        mHiltLight.Reset();
        mHiltLightTimeRemaining = 0.0f;
        mWeaponBoneIndex = InvalidIndex;

        if (Engine::USkeletalMeshComponent* Mesh = GetMesh()) {
            Mesh->GetPrimaryComponentTick().AddPrerequisite(GetPrimaryActorTick());
            if (GetName() == "Malenia") {
                GetOnAnimNotify().Remove(mCombatSoundNotifyHandle);
                mCombatSoundNotifyHandle = GetOnAnimNotify().AddDynamic(this, &AEnemyCharacter::PlayCombatSoundNotify);

                const auto InitializeTrail = [this, Mesh](const char* Name, const char* TemplatePath) {
                    for (const std::unique_ptr<Engine::UActorComponent>& Component : GetComponents()) {
                        if (Component->GetName() != Name) {
                            continue;
                        }
                        if (Engine::UParticleSystemComponent* Trail = CoreUObject::Cast<Engine::UParticleSystemComponent>(Component.get())) {
                            Trail->SetAutoActivate(false);
                            Trail->DeactivateSystem();
                            Trail->GetPrimaryComponentTick().AddPrerequisite(Mesh->GetPrimaryComponentTick());
                            return;
                        }
                    }

                    std::unique_ptr<Engine::UParticleSystemComponent> Trail = CoreUObject::NewObject<Engine::UParticleSystemComponent>();
                    Trail->SetName(Name);
                    Trail->SetAutoActivate(false);
                    Trail->SetTemplatePath(TemplatePath);
                    Trail->GetPrimaryComponentTick().AddPrerequisite(Mesh->GetPrimaryComponentTick());
                    AddComponent(std::move(Trail));
                };
                const FTransform Transform = GetActorTransform();
                const auto AddAttackBox = [this, &Transform](const char* Name, const FVector& Extent, float ForwardOffset) {
                    std::unique_ptr<Engine::UBoxComponent> AttackBox = CoreUObject::NewObject<Engine::UBoxComponent>();
                    AttackBox->SetName(Name);
                    AttackBox->SetBoxExtent(Extent);
                    AttackBox->SetCollisionPreset(PhysicsRuntime::ECollisionPreset::OverlapAll);
                    AttackBox->SetGenerateOverlapEvents(false);
                    AttackBox->SetHiddenInGame(true);
                    AttackBox->SetTransform(FTransform{Transform.mLocation + Transform.mRotation.ForwardVector() * ForwardOffset, Transform.mRotation, {1.0f, 1.0f, 1.0f}});
                    AddComponent(std::move(AttackBox));
                };
                AddAttackBox("MeleeAttackOverlapBox", FVector{2.0f, 1.8f, 1.5f}, 2.0f);
                AddAttackBox("ThrustAttackOverlapBox", FVector{2.7f, 0.8f, 1.25f}, 2.7f);
                AddAttackBox("OverheadAttackOverlapBox", FVector{1.75f, 1.05f, 2.0f}, 1.75f);
                AddAttackBox("SpinningAttackOverlapBox", FVector{2.3f, 2.3f, 1.5f}, 0.35f);
                AddAttackBox("RetreatAttackOverlapBox", FVector{1.45f, 1.75f, 1.5f}, 1.45f);
                AddAttackBox("FlurryAttackOverlapBox", FVector{2.1f, 2.35f, 1.65f}, 2.1f);
                InitializeTrail("BladeTrail", "Particles/P_BladeTrail.masset");
                InitializeTrail("WaterfowlTrail", "Particles/P_WaterfowlTrail.masset");
                InitializeTrail("WaterfowlFinishBurst", "Particles/P_WaterfowlFinishBurst.masset");

                const bool HasFinishHit = std::ranges::any_of(GetComponents(), [](const std::unique_ptr<Engine::UActorComponent>& Component) {
                    return Component->GetName() == "WaterfowlFinishOverlap";
                });
                if (!HasFinishHit) {
                    std::unique_ptr<Engine::USphereComponent> FinishHit = CoreUObject::NewObject<Engine::USphereComponent>();
                    FinishHit->SetName("WaterfowlFinishOverlap");
                    FinishHit->SetSphereRadius(Core::FLength::FromBase(3.8f));
                    FinishHit->SetHiddenInGame(true);
                    FinishHit->SetGenerateOverlapEvents(false);
                    FinishHit->SetTransform(FTransform{GetActorLocation(), FQuat{}, {1.0f, 1.0f, 1.0f}});
                    AddComponent(std::move(FinishHit));
                }
                InitializeTrail("KickTrail", "Particles/P_KickTrail.masset");
                InitializeTrail("HiltSparks", "Particles/P_HiltSparks.masset");

                std::unique_ptr<Engine::UPointLightComponent> HiltLight = CoreUObject::NewObject<Engine::UPointLightComponent>();
                HiltLight->SetName("HiltLight");
                HiltLight->SetLightColor(FVector4{1.0f, 0.23f, 0.035f, 1.0f});
                HiltLight->SetAttenuationRadius(Core::FLength::FromBase(1.25f));
                HiltLight->SetCastShadows(false);
                HiltLight->SetIntensity(0.0f);
                Engine::UPointLightComponent* Light = HiltLight.get();
                if (AddComponent(std::move(HiltLight))) {
                    mHiltLight = CoreUObject::MakeObjectRef(Light);
                }
            }
            for (const std::unique_ptr<Engine::UActorComponent>& Component : GetComponents()) {
                if (Component->GetName() == "WeaponPivot") {
                    mWeaponPivot = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::USceneComponent>(Component.get()));
                    break;
                }
            }
            if (Engine::USceneComponent* Pivot = mWeaponPivot.Get()) {
                mWeaponBoneIndex = Mesh->GetBoneIndex("R_Blade");
                if (GetName() == "Malenia") {
                    for (const std::unique_ptr<Engine::UActorComponent>& Component : GetComponents()) {
                        if (Component->GetName() != "WeaponOverlapBox") {
                            continue;
                        }
                        Engine::UBoxComponent* WeaponBox = CoreUObject::Cast<Engine::UBoxComponent>(Component.get());
                        if (WeaponBox != nullptr) {
                            constexpr float ArmExtension = 1.3f;
                            constexpr float ThicknessScale = 1.8f;
                            FTransform BoxTransform = WeaponBox->GetTransform();
                            BoxTransform.mLocation -= Pivot->GetTransform().mRotation.UpVector() * (ArmExtension * 0.5f);
                            BoxTransform.mScale.x *= ThicknessScale;
                            BoxTransform.mScale.y *= ThicknessScale;
                            BoxTransform.mScale.z *= 1.0f + (ArmExtension * 0.5f) / WeaponBox->GetScaledBoxExtent().z;
                            WeaponBox->SetTransform(BoxTransform);
                        }
                        break;
                    }
                }
            }
        }

        if (Engine::UAbilitySystemComponent* AbilitySystem = GetComponentByClass<Engine::UAbilitySystemComponent>()) {
            if (GetName() == "Malenia") {
                AbilitySystem->GiveAbility(Engine::GA_MaleniaCombatSound::StaticClass());
            }
            const Engine::FGameplayAbilitySpecHandle MeleeHandle = AbilitySystem->GiveAbility(Engine::GA_MeleeAttack::StaticClass());
            const Engine::FGameplayAbilitySpecHandle WaterfowlHandle = AbilitySystem->GiveAbility(Engine::GA_WaterfowlDance::StaticClass());
            AbilitySystem->mOnAbilityEnded.Add([this, MeleeHandle, WaterfowlHandle](Engine::FGameplayAbilitySpecHandle Handle, bool Cancelled) {
                if (!Cancelled && (Handle == MeleeHandle || Handle == WaterfowlHandle)) {
                    mStumbleInterruptedAttacks = 0;
                }
            });
            AbilitySystem->GiveAbility(Engine::GA_Approach::StaticClass());
            const Engine::FGameplayAbilitySpecHandle DodgeHandle = AbilitySystem->GiveAbility(Engine::GA_Dodge::StaticClass());
            AbilitySystem->mOnAbilityEnded.Add([this, DodgeHandle](Engine::FGameplayAbilitySpecHandle Handle, bool Cancelled) {
                if (Handle == DodgeHandle) {
                    mDodgeCompleted = !Cancelled;
                }
            });
            const Engine::UCharacterBaseAttributeSet* Attributes = AbilitySystem->InitAttributeSet<Engine::UCharacterBaseAttributeSet>();
            if (Attributes != nullptr && Attributes->GetMaxHealth() <= 0.0f) {
                Engine::FGameplayEffectSpec InitialHealth = AbilitySystem->MakeOutgoingSpec(Engine::GE_CharacterBase_Init::StaticClass());
                // 말레니아 체력 조정 코드
                InitialHealth.SetSetByCallerMagnitude(TAG_Data_MaxHealth, 1000.0f);
                AbilitySystem->ApplyGameplayEffectSpecToSelf(InitialHealth);
            }

            if (Attributes != nullptr) {
                if (GetName() == "Malenia") {
                    // 말레니아 데미지 조정 코드
                    AbilitySystem->SetNumericAttributeBase(Engine::UCharacterBaseAttributeSet::GetPowerAttribute(), mPatternTestMode ? 0.0f : 40.0f);
                }
                AbilitySystem->GetGameplayAttributeValueChangeDelegate(Engine::UCharacterBaseAttributeSet::GetHealthAttribute()).Add(
                    [this, AbilitySystem, DodgeHandle](const Engine::FGameplayAttribute&, float Previous, float Current) {
                        if (Current >= Previous) {
                            return;
                        }
                        if (Engine::FGameplayAbilitySpec* Spec = AbilitySystem->FindAbilitySpecFromHandle(DodgeHandle)) {
                            static_cast<Engine::GA_Dodge*>(Spec->Instance.get())->RecordDamage(Previous - Current);
                        }
                        if (Current > 0.0f && !mPatternTestMode) {
                            if (GetName() == "Malenia") {
                                const float Now = GetWorld()->GetTimeSeconds();
                                const bool RapidHits = Now >= mQuickCounterReadyAt && Now - mRecentHitTimes[0] <= 1.0f;
                                mRecentHitTimes[0] = mRecentHitTimes[1];
                                mRecentHitTimes[1] = Now;
                                if (RapidHits && mStumbleLockCount == 0) {
                                    if (mHitReactionOwnsStunnedTag) {
                                        mQuickCounterPending = true;
                                        return;
                                    }
                                    Engine::FGameplayAbilitySpec* Spec = AbilitySystem->FindAbilitySpecByTag(TAG_Character_Ability_Attack_Melee);
                                    Engine::GA_MeleeAttack* Attack = Spec != nullptr ? CoreUObject::Cast<Engine::GA_MeleeAttack>(Spec->Instance.get()) : nullptr;
                                    if (Attack != nullptr && (Attack->IsActive() || Attack->TryActivateCounterAttack(false, true))) {
                                        mQuickCounterReadyAt = Now + 4.0f;
                                        return;
                                    }
                                }
                            }
                            PlayHitReaction(*AbilitySystem);
                        }
                    });
            }
        }

        // 체력과 피격 처리는 입장 즉시 준비하고, 자동 시작을 끈 배치는 전투 명령까지 대기
        if (mPatternTestMode) {
            mTestPattern = 0;
            MACAW_LOG(LogEnemyCharacter, Log, "Pattern test: WaterfowlDance selected. 1 = next pattern, 2 = play.");
        } else if (mStartCombatOnBeginPlay) {
            StartCombat();
        }
    }

    bool AEnemyCharacter::StartCombat() {
        if (mPatternTestMode || !HasBegunPlay() || mDeathStarted || mInitialApproachDistance <= 0.0f) {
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

        if (GetName() != "Malenia") {
            mInitialStrafe = CoreUObject::NewObject<Engine::UBTTask_Strafe>();
            mInitialSequence->AddChild(*mInitialStrafe);
        }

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
            Attack->SetAttackChainLimits(mMaxAttackChainCount, mMaxAttackChainTime, GetName() == "Malenia" ? std::min(mAttackRestTime, 0.18f) : mAttackRestTime);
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

    void AEnemyCharacter::SelectNextTestPattern() {
        if (!mPatternTestMode) {
            return;
        }
        mTestPattern = (mTestPattern + 1) % (Engine::GA_MeleeAttack::GetTestPatternCount() + 1);
        const char* Name = mTestPattern == 0 ? "WaterfowlDance" : Engine::GA_MeleeAttack::GetTestPatternName(mTestPattern - 1);
        MACAW_LOG(LogEnemyCharacter, Log, "Pattern test: {} selected.", Name);
    }

    void AEnemyCharacter::PlayTestPattern() {
        Engine::UAbilitySystemComponent* AbilitySystem = GetComponentByClass<Engine::UAbilitySystemComponent>();
        if (!mPatternTestMode || mDeathStarted || AbilitySystem == nullptr || IsCombatAbilityActive(*AbilitySystem)) {
            return;
        }

        UpdateFacingTowardsTarget(1.0f, 360.0f);
        if (mTestPattern == 0) {
            if (AbilitySystem->TryActivateAbilityByTag(TAG_Character_Ability_Attack_WaterfowlDance) == Engine::EAbilityActivationResult::Success) {
                MACAW_LOG(LogEnemyCharacter, Log, "Pattern test: playing WaterfowlDance.");
            }
            return;
        }

        const Engine::FGameplayAbilitySpec* Spec = AbilitySystem->FindAbilitySpecByTag(TAG_Character_Ability_Attack_Melee);
        Engine::GA_MeleeAttack* Attack = Spec != nullptr ? CoreUObject::Cast<Engine::GA_MeleeAttack>(Spec->Instance.get()) : nullptr;
        if (Attack != nullptr && Attack->TryActivateTestPattern(mTestPattern - 1)) {
            MACAW_LOG(LogEnemyCharacter, Log, "Pattern test: playing {}.", Engine::GA_MeleeAttack::GetTestPatternName(mTestPattern - 1));
        }
    }

    void AEnemyCharacter::PlayCombatSoundNotify(const Core::FString& NotifyName) {
        constexpr std::string_view Prefix = "MaleniaSound.";
        std::string_view Variants = NotifyName;
        if (!Variants.starts_with(Prefix)) {
            return;
        }
        Variants.remove_prefix(Prefix.size());

        static thread_local std::mt19937 Random = std::mt19937{std::random_device{}()};
        Int32 Selected = 0;
        Int32 VariantCount = 0;
        while (!Variants.empty()) {
            const std::size_t Separator = Variants.find('.');
            const std::string_view MediaId = Variants.substr(0, Separator);
            Int32 Id = 0;
            if (MediaId.empty()) {
                return;
            }
            const std::from_chars_result Parsed = std::from_chars(MediaId.data(), MediaId.data() + MediaId.size(), Id);
            if (Parsed.ec != std::errc{} || Parsed.ptr != MediaId.data() + MediaId.size() || Id <= 0) {
                return;
            }
            if (std::uniform_int_distribution<Int32>{1, ++VariantCount}(Random) == 1) {
                Selected = Id;
            }
            if (Separator == std::string_view::npos) {
                break;
            }
            Variants.remove_prefix(Separator + 1);
        }

        if (Selected > 0) {
            Engine::FGameplayEventData Event;
            Event.Variant = Selected;
            Engine::SendGameplayEventToActor(this, TAG_Character_Event_Malenia_CombatSound, Event);
        }
    }

    void AEnemyCharacter::FlashHiltLight(const FVector& Position) {
        if (Engine::UPointLightComponent* Light = mHiltLight.Get()) {
            FTransform Transform = Light->GetTransform();
            Transform.mLocation = Position;
            Light->SetTransform(Transform);
            mHiltLightTimeRemaining = HiltLightDuration;
            Light->SetIntensity(HiltLightIntensity);
        }
    }

    void AEnemyCharacter::Tick(float DeltaTime) {
        Engine::ACharacter::Tick(DeltaTime);
        if (mHiltLightTimeRemaining > 0.0f) {
            mHiltLightTimeRemaining = std::max(0.0f, mHiltLightTimeRemaining - DeltaTime);
            if (Engine::UPointLightComponent* Light = mHiltLight.Get()) {
                const float Fade = mHiltLightTimeRemaining / HiltLightDuration;
                Light->SetIntensity(HiltLightIntensity * Fade * Fade);
            }
        }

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
            if (GetName() == "Malenia") {
                Engine::FGameplayCueParameters Sound;
                Sound.Variant = 212676866;
                AbilitySystem->ExecuteGameplayCue(TAG_GameplayCue_Malenia_CombatSound, Sound);
            }
            ConsumeMovementInputVector();
            GetCharacterMovement()->StopMovementImmediately();
            if (Engine::USkeletalMeshComponent* Mesh = GetMesh()) {
                Mesh->SetAnimGraphBool("Dead", true);
            }
            return;
        }

        if (!mPatternTestMode && (mInitialTree == nullptr || BehaviorTree == nullptr)) {
            return;
        }

        constexpr float ApproachYawRate = 300.0f;
        constexpr float TargetTrackingYawRate = 300.0f;
        constexpr float DodgeYawRate = 150.0f;
        if (AbilitySystem->IsAbilityActive(TAG_Character_Ability_Approach)) {
            UpdateFacingTowardsTarget(DeltaTime, ApproachYawRate);
            return;
        }
        if (AbilitySystem->IsAbilityActive(TAG_Character_Ability_Attack_WaterfowlDance)) {
            if (mTrackTargetCount > 0) {
                UpdateFacingTowardsTarget(DeltaTime, TargetTrackingYawRate);
            }
            return;
        }
        if (AbilitySystem->IsAbilityActive(TAG_Character_Ability_Dodge)) {
            UpdateFacingTowardsTarget(DeltaTime, DodgeYawRate);
            return;
        }
        if (AbilitySystem->IsAbilityActive(TAG_Character_Ability_Attack_Melee)) {
            const Engine::FGameplayAbilitySpec* Spec = AbilitySystem->FindAbilitySpecByTag(TAG_Character_Ability_Attack_Melee);
            if (Engine::GA_MeleeAttack* Attack = Spec != nullptr ? CoreUObject::Cast<Engine::GA_MeleeAttack>(Spec->Instance.get()) : nullptr) {
                const Engine::USkeletalMeshComponent* Mesh = GetMesh();
                const Engine::UAnimInstance* AnimInstance = Mesh != nullptr ? Mesh->GetAnimInstance() : nullptr;
                if (mTrackTargetCount > 0 && AnimInstance != nullptr && AnimInstance->GetBoolVariable("Attacking")) {
                    UpdateFacingTowardsTarget(DeltaTime, TargetTrackingYawRate);
                }
                Attack->TickAttackFacing(DeltaTime);
            }
            return;
        }
        if (mPatternTestMode) {
            return;
        }
        if (mBehaviorPausedForDodge) {
            if (mDodgeCompleted && !mHitReactionOwnsStunnedTag) {
                mDodgeCompleted = false;
                Engine::FGameplayAbilitySpec* Spec = AbilitySystem->FindAbilitySpecByTag(TAG_Character_Ability_Attack_Melee);
                Engine::GA_MeleeAttack* Attack = Spec != nullptr ? CoreUObject::Cast<Engine::GA_MeleeAttack>(Spec->Instance.get()) : nullptr;
                if (Attack != nullptr && Attack->TryActivateCounterAttack()) {
                    Attack->TickAttackFacing(DeltaTime);
                    return;
                }
            }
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

        if (AbilitySystem->TryActivateAbilityByTag(TAG_Character_Ability_Attack_WaterfowlDance) == Engine::EAbilityActivationResult::Success
            && AbilitySystem->IsAbilityActive(TAG_Character_Ability_Attack_WaterfowlDance)) {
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
            mDodgeCompleted = false;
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

    void UAnimNotifyState_TrackTarget::NotifyBegin(Engine::USkeletalMeshComponent& Mesh, const Core::FString&, double) {
        Engine::AEnemyCharacter* Enemy = CoreUObject::Cast<Engine::AEnemyCharacter>(Mesh.GetOwner());
        if (Enemy != nullptr && Enemy->GetMesh() == &Mesh) {
            ++Enemy->mTrackTargetCount;
        }
    }

    void UAnimNotifyState_TrackTarget::NotifyEnd(Engine::USkeletalMeshComponent& Mesh, const Core::FString&) {
        Engine::AEnemyCharacter* Enemy = CoreUObject::Cast<Engine::AEnemyCharacter>(Mesh.GetOwner());
        if (Enemy != nullptr && Enemy->GetMesh() == &Mesh && Enemy->mTrackTargetCount > 0) {
            --Enemy->mTrackTargetCount;
        }
    }

    void AEnemyCharacter::PlayHitReaction(Engine::UAbilitySystemComponent& AbilitySystem) {
        if (mStumbleLockCount > 0 || mHitReactionOwnsStunnedTag) {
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
        if (!mHitReactionRequested) {
            return;
        }

        if (AbilitySystem.IsAbilityActive(TAG_Character_Ability_Attack)) {
            ++mStumbleInterruptedAttacks;
        }

        mHitReactionOwnsStunnedTag = true;
        AbilitySystem.AddLooseGameplayTag(TAG_Character_State_Stunned);
        if (IsCombatAbilityActive(AbilitySystem)) {
            FGameplayTagContainer CombatTags;
            CombatTags.AddTag(TAG_Character_Ability_Attack);
            CombatTags.AddTag(TAG_Character_Ability_Approach);
            CombatTags.AddTag(TAG_Character_Ability_Dodge);
            AbilitySystem.CancelAbilities(&CombatTags);
        }
    }

    void AEnemyCharacter::OnSkeletalPoseUpdated(const Engine::USkeletalMeshComponent& Mesh) {
        if (&Mesh == GetMesh() && GetName() == "Malenia") {
            Engine::UAbilitySystemComponent* AbilitySystem = GetComponentByClass<Engine::UAbilitySystemComponent>();
            const Engine::FGameplayAbilitySpec* Spec = AbilitySystem != nullptr ? AbilitySystem->FindAbilitySpecByTag(TAG_Character_Ability_Attack_Melee) : nullptr;
            Engine::GA_MeleeAttack* Attack = Spec != nullptr ? CoreUObject::Cast<Engine::GA_MeleeAttack>(Spec->Instance.get()) : nullptr;
            if (Attack != nullptr && Attack->IsActive()) {
                Attack->UpdateKickTrail(Mesh);
                Attack->UpdateHiltSparks(Mesh);
            }
        }

        if (mHitReactionOwnsStunnedTag && &Mesh == GetMesh()) {
            const Engine::UAnimInstance* Instance = Mesh.GetAnimInstance();
            const Engine::FAnimNode_StateMachine* StateMachine = Instance != nullptr ? dynamic_cast<const Engine::FAnimNode_StateMachine*>(Instance->GetRootNode()) : nullptr;
            Engine::UAbilitySystemComponent* AbilitySystem = GetComponentByClass<Engine::UAbilitySystemComponent>();

            // AG_Malenia assigns state IDs 30 through 33 to the four stumble clips.
            const Int32 Current = StateMachine != nullptr ? StateMachine->GetCurrentState() : -1;
            const Int32 Target = StateMachine != nullptr ? StateMachine->GetTargetState() : -1;
            const bool StumbleStarted = (Current >= 30 && Current <= 33) || (Target >= 30 && Target <= 33);
            if (mHitReactionRequested && (StumbleStarted || mDeathStarted || StateMachine == nullptr)) {
                GetMesh()->SetAnimGraphInt("HitReactionDirection", 0);
                mHitReactionRequested = false;
                if (StumbleStarted && !mDeathStarted) {
                    static thread_local std::mt19937 Random = std::mt19937{std::random_device{}()};
                    constexpr double CounterAttackChance = 0.40;
                    std::bernoulli_distribution TryCounterAttack{CounterAttackChance};
                    constexpr Int32 InterruptsBeforeRetreat = 2;
                    mCounterAttackAfterStumble = mStumbleInterruptedAttacks < InterruptsBeforeRetreat && TryCounterAttack(Random);
                    if (!mQuickCounterPending && mStumbleInterruptedAttacks >= InterruptsBeforeRetreat) {
                        std::bernoulli_distribution PreferSideDodge{0.75};
                        mSideDodgeAfterStumble = PreferSideDodge(Random);
                        mBackstepAfterStumble = !mSideDodgeAfterStumble && GetMesh()->SetAnimGraphBool("Backstepping", true);
                        mStumbleInterruptedAttacks = 0;
                    }
                }
            }

            // State 12 is AG_Malenia's existing Backstep.
            const bool Backstepping = mBackstepAfterStumble && (Current == 12 || Target == 12);
            if (!mHitReactionRequested && !StumbleStarted && !Backstepping) {
                const bool FinishedBackstep = mBackstepAfterStumble;
                if (mBackstepAfterStumble) {
                    GetMesh()->SetAnimGraphBool("Backstepping", false);
                    mBackstepAfterStumble = false;
                }
                mHitReactionOwnsStunnedTag = false;
                AbilitySystem->RemoveLooseGameplayTag(TAG_Character_State_Stunned);
                if (mQuickCounterPending) {
                    mQuickCounterPending = false;
                    if (!mDeathStarted && StateMachine != nullptr) {
                        mQuickCounterReadyAt = GetWorld()->GetTimeSeconds() + 4.0f;
                        Engine::FGameplayAbilitySpec* Spec = AbilitySystem->FindAbilitySpecByTag(TAG_Character_Ability_Attack_Melee);
                        Engine::GA_MeleeAttack* Attack = Spec != nullptr ? CoreUObject::Cast<Engine::GA_MeleeAttack>(Spec->Instance.get()) : nullptr;
                        const bool CounterStarted = Attack != nullptr && Attack->TryActivateCounterAttack(false, true);
                        mSideDodgeAfterStumble = !CounterStarted;
                        mCounterAttackAfterStumble = false;
                    }
                }
                if (mSideDodgeAfterStumble && !mDeathStarted && StateMachine != nullptr) {
                    Engine::FGameplayAbilitySpec* Spec = AbilitySystem->FindAbilitySpecByTag(TAG_Character_Ability_Dodge);
                    Engine::GA_Dodge* Dodge = Spec != nullptr ? CoreUObject::Cast<Engine::GA_Dodge>(Spec->Instance.get()) : nullptr;
                    if (Dodge != nullptr && Dodge->TryActivateForCombo(true)) {
                        if (Engine::UBehaviorTreeComponent* BehaviorTree = GetComponentByClass<Engine::UBehaviorTreeComponent>()) {
                            BehaviorTree->StopLogic();
                        }
                        ConsumeMovementInputVector();
                        GetCharacterMovement()->StopMovementImmediately();
                        mBehaviorPausedForDodge = true;
                        mDodgeCompleted = false;
                    } else if (GetMesh()->SetAnimGraphBool("Backstepping", true)) {
                        mBackstepAfterStumble = true;
                        mHitReactionOwnsStunnedTag = true;
                        AbilitySystem->AddLooseGameplayTag(TAG_Character_State_Stunned);
                    }
                }
                mSideDodgeAfterStumble = false;

                bool PlayerClosingIn = false;
                if (FinishedBackstep && !mDeathStarted) {
                    const Engine::ACharacter* Player = CoreUObject::Cast<Engine::ACharacter>(GetWorld()->GetInputTarget());
                    if (Player != nullptr && Player->GetCharacterMovement() != nullptr) {
                        const FVector Offset = GetActorLocation() - Player->GetActorLocation();
                        const FVector Direction = FVector{Offset.x, Offset.y, 0.0f}.Normalized();
                        PlayerClosingIn = Player->GetCharacterMovement()->GetVelocity().Dot(Direction) >= 1.0f;
                    }
                }
                if ((mCounterAttackAfterStumble || PlayerClosingIn) && !mDeathStarted && StateMachine != nullptr) {
                    Engine::FGameplayAbilitySpec* Spec = AbilitySystem->FindAbilitySpecByTag(TAG_Character_Ability_Attack_Melee);
                    Engine::GA_MeleeAttack* Attack = Spec != nullptr ? CoreUObject::Cast<Engine::GA_MeleeAttack>(Spec->Instance.get()) : nullptr;
                    if (Attack != nullptr) {
                        Attack->TryActivateCounterAttack(PlayerClosingIn);
                    }
                }
                mCounterAttackAfterStumble = false;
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

    void AEnemyCharacter::ApplyRootMotionTransform(const FTransform& Transform) {
        Engine::UCharacterMovementComponent* Movement = GetCharacterMovement();
        if (Movement == nullptr || Movement->GetUpdatedComponent() != GetRootComponent()) {
            AActor::ApplyRootMotionTransform(Transform);
            return;
        }

        // 공격의 목표 거리 보정이 끝난 실제 변위로 루트 캡슐 전체를 스윕. 후방 회피와 큰 프레임 변위에도 같은 벽 판정 적용
        const FVector Delta = Transform.mLocation - GetActorLocation();
        Engine::FHitResult Hit{};
        Movement->SafeMoveUpdatedComponent(Delta, Transform.mRotation, true, Hit);
        const Engine::AActor* Target = GetWorld()->GetInputTarget();
        if (Hit.mBlockingHit && (Target == nullptr || Hit.GetActor() != Target)) {
            // 비스듬히 닿은 뒤 남은 이동은 벽을 따라 다시 스윕. 이음새 반대편으로 좌표를 덮어쓰는 이동 방지
            Movement->SlideAlongSurface(Delta, Hit);
        }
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
