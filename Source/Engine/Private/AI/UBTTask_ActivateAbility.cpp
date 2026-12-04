#include "Engine/AI/UBTTask_ActivateAbility.h"

#include "Core/Log/Log.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/AbilitySystem/UAbilitySystemComponent.h"

#include <utility>

namespace Engine {
    namespace {
        DEFINE_LOG_CATEGORY_STATIC(LogBTActivateAbility, Log, All);

        struct FActivateAbilityTaskMemory {
            CoreUObject::TObjectRef<Engine::UAbilitySystemComponent> AbilitySystem;
            Engine::FGameplayAbilitySpecHandle AbilityHandle;
            CoreUObject::FDelegateHandle EndedHandle = 0;
            Asset::EBTNodeResult Result = Asset::EBTNodeResult::InProgress;

            ~FActivateAbilityTaskMemory() {
                if (Engine::UAbilitySystemComponent* ASC = AbilitySystem.Get()) {
                    ASC->mOnAbilityEnded.Remove(EndedHandle);
                }
            }
        };

    }

    Asset::EBTNodeResult UBTTask_ActivateAbility::ExecuteTask(const Asset::FBTTaskContext& Context) const {
        Engine::UAbilitySystemComponent* ASC = Engine::UAbilitySystemComponent::Find(Context.Owner);
        if (ASC == nullptr || !mAbilityTag.IsValid()) {
            MACAW_LOG(LogBTActivateAbility, Warning, "ActivateAbility requires an ASC and a valid ability tag.");
            return Asset::EBTNodeResult::Failed;
        }

        const Engine::FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecByTag(mAbilityTag);
        if (Spec == nullptr || Spec->Instance->IsActive()) {
            MACAW_LOG(LogBTActivateAbility, Warning, "ActivateAbility skipped: {}", Spec == nullptr ? "NotGranted" : "AlreadyActive");
            return Asset::EBTNodeResult::Failed;
        }

        const std::shared_ptr<FActivateAbilityTaskMemory> State = std::make_shared<FActivateAbilityTaskMemory>();
        State->AbilitySystem = CoreUObject::MakeObjectRef(ASC);
        State->AbilityHandle = Spec->Handle;
        State->EndedHandle = ASC->mOnAbilityEnded.Add([WeakState = std::weak_ptr<FActivateAbilityTaskMemory>{State}](Engine::FGameplayAbilitySpecHandle Handle, bool Cancelled) {
            const std::shared_ptr<FActivateAbilityTaskMemory> Active = WeakState.lock();
            if (Active && Handle == Active->AbilityHandle) {
                Active->Result = Cancelled ? Asset::EBTNodeResult::Failed : Asset::EBTNodeResult::Succeeded;
            }
        });
        Context.TaskMemory = State;

        const Engine::EAbilityActivationResult Activation = ASC->TryActivateAbility(State->AbilityHandle);
        MACAW_LOG(LogBTActivateAbility, Log, "ActivateAbility: {}, task result={}", ToString(Activation), static_cast<Int32>(State->Result));
        if (Activation != Engine::EAbilityActivationResult::Success) {
            return Asset::EBTNodeResult::Failed;
        }

        return State->Result;
    }

    Asset::EBTNodeResult UBTTask_ActivateAbility::TickTask(const Asset::FBTTaskContext& Context, float, float) const {
        const std::shared_ptr<FActivateAbilityTaskMemory> State = std::static_pointer_cast<FActivateAbilityTaskMemory>(Context.TaskMemory);
        return State->AbilitySystem.Get() != nullptr ? State->Result : Asset::EBTNodeResult::Failed;
    }

    void UBTTask_ActivateAbility::AbortTask(const Asset::FBTTaskContext& Context) const {
        const std::shared_ptr<FActivateAbilityTaskMemory> State = std::static_pointer_cast<FActivateAbilityTaskMemory>(std::move(Context.TaskMemory));
        if (!State || State->Result != Asset::EBTNodeResult::InProgress) {
            return;
        }

        Engine::UAbilitySystemComponent* ASC = State->AbilitySystem.Get();
        Engine::FGameplayAbilitySpec* Spec = ASC != nullptr ? ASC->FindAbilitySpecFromHandle(State->AbilityHandle) : nullptr;
        if (Spec != nullptr) {
            Spec->Instance->CancelAbility();
        }
    }

}
