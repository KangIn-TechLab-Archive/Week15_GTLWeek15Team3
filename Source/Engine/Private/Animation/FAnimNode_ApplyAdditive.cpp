#include "Engine/Animation/FAnimNode_ApplyAdditive.h"
#include "Asset/USkeleton.h"
#include "Engine/Animation/UAnimInstance.h"
#include "Engine/Component/USkeletalMeshComponent.h"

#include <algorithm>
#include <cmath>

namespace Engine {

    void FAnimNode_ApplyAdditive::Update(const FAnimationUpdateContext& Context) {
        const float Alpha = mAlphaInput.Evaluate(Context, mAlpha);
        mWeight = std::isfinite(Alpha) ? std::clamp(Alpha, 0.0f, 1.0f) : 0.0f;
        mBase.Update(Context);
        if (mWeight > 0.0f) {
            mAdditive.Update(Context);
        }
    }

    void FAnimNode_ApplyAdditive::Evaluate(FPoseContext& Output) {
        mBase.Evaluate(Output);
        if (mWeight <= 0.0f || mAdditive.mLinkedNode == nullptr) {
            return;
        }

        const bool bFilterBranch = !mBranchBoneName.empty();
        const USkeletalMeshComponent* Mesh = (mExcludeRootBone || bFilterBranch) ? Output.GetAnimInstance().GetOwningComponent() : nullptr;
        const Asset::USkeleton* Skeleton = Mesh != nullptr ? Mesh->GetSkeleton() : nullptr;
        const Index_t BranchBoneIndex = bFilterBranch && Mesh != nullptr ? Mesh->GetBoneIndex(mBranchBoneName) : InvalidIndex;
        if (bFilterBranch && BranchBoneIndex == InvalidIndex) {
            return;
        }

        FPoseContext AdditivePose(Output.GetAnimInstance(), true);
        mAdditive.Evaluate(AdditivePose, mWeight);
        const FVector UnitScale = FVector{1.0f, 1.0f, 1.0f};
        const Index_t BoneCount = std::min(Output.mPose.size(), AdditivePose.mPose.size());
        for (Index_t Bone = 0; Bone < BoneCount; ++Bone) {
            if (mExcludeRootBone && Skeleton != nullptr && Bone < Skeleton->GetBones().size() && Skeleton->GetBones()[Bone].GetParentIndex() < 0) {
                continue;
            }
            if (bFilterBranch) {
                Int32 Ancestor = static_cast<Int32>(Bone);
                const Int32 BranchRoot = static_cast<Int32>(BranchBoneIndex);
                while (Ancestor > BranchRoot) {
                    Ancestor = Skeleton->GetBones()[Ancestor].GetParentIndex();
                }
                if (Ancestor != BranchRoot) {
                    continue;
                }
            }

            FTransform& Base = Output.mPose[Bone];
            const FTransform& Delta = AdditivePose.mPose[Bone];
            Base.mLocation += Delta.mLocation * mWeight;
            Base.mRotation = (FQuat{}.Slerp(Delta.mRotation, mWeight) * Base.mRotation).Normalized();
            Base.mScale = Base.mScale * (UnitScale + (Delta.mScale - UnitScale) * mWeight);
        }
    }

    const Core::FString& FAnimNode_ApplyAdditive::GetNodeType() const {
        static const Core::FString Type = "Apply Additive";
        return Type;
    }

    void FAnimNode_ApplyAdditive::GetPoseInputs(Core::TArray<FAnimNodePoseInput>& OutInputs) {
        OutInputs.push_back({"Base", &mBase});
        OutInputs.push_back({"Additive", &mAdditive});
    }

    void FAnimNode_ApplyAdditive::GetValueInputs(Core::TArray<FAnimNodeValueInput>& OutInputs) {
        OutInputs.push_back({"Alpha", &mAlphaInput});
    }

    FTransform FAnimNode_ApplyAdditive::GetRootMotionDelta() const {
        return mBase.mLinkedNode != nullptr ? mBase.mLinkedNode->GetRootMotionDelta() : FTransform{};
    }

}
