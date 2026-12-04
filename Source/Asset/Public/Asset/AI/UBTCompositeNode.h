#pragma once

#include "Asset/AI/BehaviorTreeTypes.h"
#include "Asset/AI/UBTNode.h"
#include "Core/Types.h"
#include "CoreUObject/TObjectRef.h"

#include "UBTCompositeNode.generated.h"

namespace Asset {

    /** @brief 자식 노드의 실행 순서를 정하는 노드의 기반 타입입니다. */
    UCLASS(Abstract)
    class UBTCompositeNode : public Asset::UBTNode {
        GENERATED_BODY()

    public:
        static constexpr Int32 InvalidChildIndex{-1};

        /** @brief 순환 연결이 생기거나 인덱스 한도에 도달하면 false를 반환합니다. */
        bool AddChild(Asset::UBTNode& Child);

        /** @brief 지정한 위치의 자식 노드를 반환합니다. 조회할 수 없으면 nullptr입니다. */
        Asset::UBTNode* GetChildNode(Int32 Index) const {
            if (Index < 0 || Index >= GetChildrenNum()) {
                return nullptr;
            }

            return mChildren[static_cast<Index_t>(Index)].Get();
        }

        Int32 GetChildrenNum() const { return static_cast<Int32>(mChildren.size()); }

        /** @brief 실행 결과를 바탕으로 다음 자식의 인덱스를 선택합니다. */
        virtual Int32 GetNextChildHandler(Int32 PreviousChild, EBTNodeResult LastResult) const = 0;
        virtual EBTNodeResult GetEmptyResult() const { return EBTNodeResult::Succeeded; }

    private:
        Core::TArray<CoreUObject::TObjectRef<Asset::UBTNode>> mChildren{};
    };

}
