#include "Asset/AI/UBTComposite_Sequence.h"

namespace Asset {

    Int32 UBTComposite_Sequence::GetNextChildHandler(Int32 PreviousChild, EBTNodeResult LastResult) const {
        if (PreviousChild >= 0 && LastResult != EBTNodeResult::Succeeded) {
            return InvalidChildIndex;
        }

        const Int32 ChildCount{GetChildrenNum()};
        if (ChildCount == 0 || PreviousChild >= ChildCount - 1) {
            return InvalidChildIndex;
        }

        return PreviousChild < 0 ? 0 : PreviousChild + 1;
    }

}
