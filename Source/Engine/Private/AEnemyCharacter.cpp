#include "Engine/AEnemyCharacter.h"

#include "Asset/AI/UBehaviorTree.h"
#include "Asset/AI/UBTComposite_Sequence.h"
#include "Core/Log/Log.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/AbilitySystem/GA_MeleeAttack.h"
#include "Engine/AbilitySystem/EnemyCombat.h"
#include "Engine/AbilitySystem/GameplayTags.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"
#include "Engine/AI/UBTTask_ActivateAbility.h"
#include "Engine/AI/UBTTask_MoveTo.h"
#include "Engine/AI/UBTTask_Strafe.h"
#include "Engine/Component/UBehaviorTreeComponent.h"
#include "Engine/Component/UBlackboardComponent.h"
#include "Engine/Component/UPathFollowingComponent.h"
#include "Engine/Navigation/UNavigationSystem.h"
#include "Engine/UWorld.h"

namespace Engine {

    DEFINE_LOG_CATEGORY_STATIC(LogEnemyCharacter, Log, All);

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

        if (Engine::UAbilitySystemComponent* AbilitySystem = GetComponentByClass<Engine::UAbilitySystemComponent>()) {
            AbilitySystem->GiveAbility(Engine::GA_MeleeAttack::StaticClass());
            if (GetName() == "Malenia") FEnemyCombat::Enable(*this);
        }

        if (mInitialApproachDistance <= 0.0f) {
            return;
        }

        Engine::UWorld* World = GetWorld();
        const Engine::ACharacter* Target = CoreUObject::Cast<Engine::ACharacter>(World->GetInputTarget());
        if (Target == nullptr || Target == this) {
            return;
        }

        Engine::UBehaviorTreeComponent* BehaviorTree = GetComponentByClass<Engine::UBehaviorTreeComponent>();
        if (BehaviorTree == nullptr) {
            return;
        }

        Engine::UNavigationSystem* Navigation = World->GetSubsystem<Engine::UNavigationSystem>();
        Core::FString Error;
        if (Navigation != nullptr && Navigation->GetDefaultNavData() == nullptr && !Navigation->BuildNavigation(Error)) {
            MACAW_LOG(LogEnemyCharacter, Warning, "Cannot prepare startup movement: {}", Error);
        }

        mInitialTree = CoreUObject::NewObject<Asset::UBehaviorTree>();
        mInitialSequence = CoreUObject::NewObject<Asset::UBTComposite_Sequence>();
        mInitialTree->SetRootNode(mInitialSequence.get());

        mInitialStrafe = CoreUObject::NewObject<Engine::UBTTask_Strafe>();
        mInitialSequence->AddChild(*mInitialStrafe);

        mInitialMoveTo = CoreUObject::NewObject<Engine::UBTTask_MoveTo>();
        mInitialMoveTo->SetPlayerApproachDistance(mInitialApproachDistance);
        mInitialMoveTo->SetPlayerApproachDistanceProvider([this](float DefaultDistance) {
            Engine::UAbilitySystemComponent* AbilitySystem = GetComponentByClass<Engine::UAbilitySystemComponent>();
            Engine::FGameplayAbilitySpec* Spec = AbilitySystem != nullptr ? AbilitySystem->FindAbilitySpecByTag(TAG_Character_Ability_Attack_Melee) : nullptr;
            Engine::GA_MeleeAttack* Attack = Spec != nullptr ? CoreUObject::Cast<Engine::GA_MeleeAttack>(Spec->Instance.get()) : nullptr;
            if (Attack == nullptr) {
                return DefaultDistance;
            }

            Attack->SetTrackSlashMinimumDistances(mTrackSlashMinimumDistance, mTrackSlash1MinimumDistance);
            return Attack->PrepareAttack(DefaultDistance);
        });
        mInitialSequence->AddChild(*mInitialMoveTo);

        mInitialAttack = CoreUObject::NewObject<Engine::UBTTask_ActivateAbility>();
        mInitialAttack->SetAbilityTag(TAG_Character_Ability_Attack_Melee);
        mInitialSequence->AddChild(*mInitialAttack);

        BehaviorTree->StartTree(*mInitialTree, Engine::EBTExecutionMode::Looped);
    }

}
