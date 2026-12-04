#include "Asset/AI/UBTCompositeNode.h"
#include "CoreUObject/Reflection/Cast.h"

#include <limits>
#include <unordered_set>

namespace Asset {

    bool UBTCompositeNode::AddChild(Asset::UBTNode& Child) {
        if (GetChildrenNum() == std::numeric_limits<Int32>::max()) {
            return false;
        }

        const Asset::UBTCompositeNode* ChildComposite = CoreUObject::Cast<Asset::UBTCompositeNode>(&Child);
        if (ChildComposite != nullptr) {
            Core::TArray<const Asset::UBTCompositeNode*> Pending = {ChildComposite};
            std::unordered_set<const Asset::UBTCompositeNode*> Visited;

            while (!Pending.empty()) {
                const Asset::UBTCompositeNode* Node = Pending.back();
                Pending.pop_back();

                if (Node == this) {
                    return false;
                }
                if (!Visited.insert(Node).second) {
                    continue;
                }

                for (const CoreUObject::TObjectRef<Asset::UBTNode>& Entry : Node->mChildren) {
                    if (const Asset::UBTCompositeNode* Composite = CoreUObject::Cast<Asset::UBTCompositeNode>(Entry.Get())) {
                        Pending.push_back(Composite);
                    }
                }
            }
        }

        mChildren.emplace_back(&Child);
        return true;
    }

}
