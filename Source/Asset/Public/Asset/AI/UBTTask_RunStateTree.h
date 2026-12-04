#pragma once

#include "Asset/AI/UBTTaskNode.h"
#include "Asset/AI/UStateTree.h"
#include "CoreUObject/TObjectRef.h"
#include "UBTTask_RunStateTree.generated.h"

namespace Asset {

    /** @brief 행동 트리에서 StateTree를 실행하는 Task 타입입니다. */
    UCLASS()
    class UBTTask_RunStateTree : public Asset::UBTTaskNode {
        GENERATED_BODY()

    public:
        void SetStateTree(const Asset::UStateTree* Tree) { mStateTree = Tree; }
        const Asset::UStateTree* GetStateTree() const { return mStateTree.Get(); }

    private:
        CoreUObject::TObjectRef<const Asset::UStateTree> mStateTree;
    };

}
