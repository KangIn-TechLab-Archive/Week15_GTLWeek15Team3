#include "Asset/AI/UStateTree.h"
#include "Asset/AI/UStateTreeTask.h"

namespace Asset {

    bool UStateTree::AddState(const Core::FName& Name, const Core::FName& Parent) {
        if (Name.IsNone() || FindState(Name) != nullptr || (!Parent.IsNone() && FindState(Parent) == nullptr)) {
            return false;
        }

        mStates.push_back({Name, Parent, Core::FName(), nullptr});
        return true;
    }

    Core::FName UStateTree::GetParentState(const Core::FName& Name) const {
        const FStateTreeState* State = FindState(Name);
        return State != nullptr ? State->Parent : Core::FName();
    }

    bool UStateTree::SetEnterTask(const Core::FName& State, const Asset::UStateTreeTask* Task) {
        for (FStateTreeState& Entry : mStates) {
            if (Entry.Name == State) {
                Entry.EnterTask = Task;
                return true;
            }
        }

        return false;
    }

    const Asset::UStateTreeTask* UStateTree::GetEnterTask(const Core::FName& State) const {
        const FStateTreeState* Entry = FindState(State);
        return Entry != nullptr ? Entry->EnterTask.Get() : nullptr;
    }

    bool UStateTree::SetInitialState(const Core::FName& Name) {
        const FStateTreeState* State = FindState(Name);

        if (State == nullptr || !State->Parent.IsNone()) {
            return false;
        }

        mInitialState = Name;
        return true;
    }

    bool UStateTree::SetInitialChild(const Core::FName& Parent, const Core::FName& Child) {
        if (Parent.IsNone() || GetParentState(Child) != Parent) {
            return false;
        }

        for (FStateTreeState& State : mStates) {
            if (State.Name == Parent) {
                State.InitialChild = Child;
                return true;
            }
        }

        return false;
    }

    Core::FName UStateTree::ResolveInitialState() const {
        return ResolveEntryState(mInitialState);
    }

    Core::FName UStateTree::ResolveEntryState(const Core::FName& Name) const {
        const FStateTreeState* State = FindState(Name);

        if (State == nullptr) {
            return Core::FName();
        }

        // 등록 시 직속 자식만 허용하므로 항상 아래 방향으로 진행합니다.
        while (!State->InitialChild.IsNone()) {
            State = FindState(State->InitialChild);
        }

        return State->Name;
    }

    bool UStateTree::AddTransition(const Core::FName& From, const Core::FName& Event, const Core::FName& To) {
        if (Event.IsNone() || FindState(From) == nullptr || FindState(To) == nullptr || !FindLocalTransitionTarget(From, Event).IsNone()) {
            return false;
        }

        mTransitions.push_back({From, Event, To});
        return true;
    }

    Core::FName UStateTree::FindTransitionTarget(const Core::FName& From, const Core::FName& Event) const {
        for (Core::FName State = From; !State.IsNone(); State = GetParentState(State)) {
            const Core::FName Target = FindLocalTransitionTarget(State, Event);

            if (!Target.IsNone()) {
                return Target;
            }
        }

        return Core::FName();
    }

    Core::FName UStateTree::FindLocalTransitionTarget(const Core::FName& From, const Core::FName& Event) const {
        for (const FStateTreeTransition& Transition : mTransitions) {
            if (Transition.From == From && Transition.Event == Event) {
                return Transition.To;
            }
        }

        return Core::FName();
    }

    bool UStateTree::AddCompletionTransition(const Core::FName& From, EStateTreeRunStatus Result, const Core::FName& To) {
        if (Result == EStateTreeRunStatus::Running || FindState(From) == nullptr || (!To.IsNone() && FindState(To) == nullptr)) {
            return false;
        }

        for (const FStateTreeCompletionTransition& Transition : mCompletionTransitions) {
            if (Transition.From == From && Transition.Result == Result) {
                return false;
            }
        }

        mCompletionTransitions.push_back({From, Result, To});
        return true;
    }

    bool UStateTree::FindCompletionTransition(const Core::FName& From, EStateTreeRunStatus Result, Core::FName& OutTarget) const {
        for (Core::FName State = From; !State.IsNone(); State = GetParentState(State)) {
            for (const FStateTreeCompletionTransition& Transition : mCompletionTransitions) {
                if (Transition.From == State && Transition.Result == Result) {
                    OutTarget = Transition.To;
                    return true;
                }
            }
        }

        return false;
    }

    const UStateTree::FStateTreeState* UStateTree::FindState(const Core::FName& Name) const {
        for (const FStateTreeState& State : mStates) {
            if (State.Name == Name) {
                return &State;
            }
        }

        return nullptr;
    }

}
