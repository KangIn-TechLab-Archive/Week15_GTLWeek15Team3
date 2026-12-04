#pragma once

#include "Asset/AI/UBTCompositeNode.h"
#include "UBTComposite_Selector.generated.h"

namespace Asset {

    /** @brief 자식이 실패하면 다음 자식을 시도하는 Composite 노드입니다. */
    UCLASS()
    class UBTComposite_Selector : public Asset::UBTCompositeNode {
        GENERATED_BODY()

    public:
        Int32 GetNextChildHandler(Int32 PreviousChild, EBTNodeResult LastResult) const override;
        EBTNodeResult GetEmptyResult() const override { return EBTNodeResult::Failed; }
    };

}
