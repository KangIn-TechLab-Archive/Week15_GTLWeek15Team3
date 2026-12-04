#pragma once

#include "Asset/AI/UBTCompositeNode.h"
#include "Asset/AI/UBlackboardData.h"
#include "CoreUObject/TObjectRef.h"
#include "CoreUObject/UObject.h"
#include "UBehaviorTree.generated.h"

namespace Asset {

    /** @brief 행동 트리의 루트 노드와 선택적인 Blackboard 키 정의를 지정합니다. */
    UCLASS()
    class UBehaviorTree : public CoreUObject::UObject {
        GENERATED_BODY()

    public:
        void SetRootNode(Asset::UBTCompositeNode* RootNode) {
            mRootNode = RootNode;
        }

        Asset::UBTCompositeNode* GetRootNode() const {
            return mRootNode.Get();
        }

        void SetBlackboardAsset(Asset::UBlackboardData* BlackboardAsset) {
            mBlackboardAsset = BlackboardAsset;
        }

        Asset::UBlackboardData* GetBlackboardAsset() const {
            return mBlackboardAsset.Get();
        }

    private:
        CoreUObject::TObjectRef<Asset::UBTCompositeNode> mRootNode{};
        CoreUObject::TObjectRef<Asset::UBlackboardData> mBlackboardAsset{};
    };

}
