#pragma once

#include "Engine/Animation/FAnimNode_Base.h"

namespace Engine {

    struct FAnimNode_ApplyAdditive : public FAnimNode_Base {
        void Update(const FAnimationUpdateContext& Context) override;
        void Evaluate(FPoseContext& Output) override;
        const Core::FString& GetNodeType() const override;
        void GetPoseInputs(Core::TArray<FAnimNodePoseInput>& OutInputs) override;
        void GetValueInputs(Core::TArray<FAnimNodeValueInput>& OutInputs) override;
        FTransform GetRootMotionDelta() const override;

        FPoseLink mBase;
        FPoseLink mAdditive;
        FAnimFloatLink mAlphaInput;
        float mAlpha = 1.0f;
        bool mExcludeRootBone = false;
        Core::FString mBranchBoneName;

    private:
        float mWeight = 0.0f;
    };

}
