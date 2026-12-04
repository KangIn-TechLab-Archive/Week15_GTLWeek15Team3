#pragma once

#include "Asset/AI/UBTCompositeNode.h"
#include "UBTComposite_Sequence.generated.h"

namespace Asset {

    /** @brief 자식 노드를 순서대로 실행하는 Sequence 노드의 정의입니다. */
    UCLASS()
    class UBTComposite_Sequence : public Asset::UBTCompositeNode {
        GENERATED_BODY()

    public:
        Int32 GetNextChildHandler(Int32 PreviousChild, EBTNodeResult LastResult) const override;
    };

}
