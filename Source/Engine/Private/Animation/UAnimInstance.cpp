/**
 * @file UAnimInstance.cpp
 * @brief 컴포넌트 하나의 애니메이션 변수와 노드 그래프를 소유하고 포즈를 계산합니다.
 * @ingroup Engine
 */

#include "Core/Types.h"
#include "Engine/Animation/UAnimInstance.h"
#include "Asset/FAssetManager.h"
#include "Asset/USkeleton.h"
#include "Asset/Animation/UAnimSequence.h"
#include "Asset/Animation/UBlendSpace.h"
#include "Core/FilePath.h"
#include "Core/Base/ErrorHandler.h"
#include "Engine/UWorld.h"
#include "Engine/Audio/UAudioSubsystem.h"
#include <random>
#include "Engine/Animation/FAnimNode_Base.h"
#include "Engine/Animation/FAnimationRuntime.h"
#include "Engine/Component/USkeletalMeshComponent.h"
#include "Engine/AActor.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/FReflectionRegistry.h"
#include "CoreUObject/Reflection/UClass.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace Engine {

    void UAnimNotify_PlaySound::Notify(USkeletalMeshComponent& Mesh, const Asset::FAnimNotifyEvent& Event) const {
        if (Event.mSoundAssets.empty()) return;
        static thread_local std::mt19937 Random{std::random_device{}()};
        const std::size_t Index = std::uniform_int_distribution<std::size_t>{0, Event.mSoundAssets.size() - 1}(Random);
        Play(Mesh, Event.mSoundAssets[Index], Event.mSoundVolume);
    }

    void UAnimNotify_PlaySound::Play(USkeletalMeshComponent& Mesh, const Core::FString& SoundAsset, float Volume) const {
        UWorld* World = Mesh.GetWorld();
        if (UAudioSubsystem* Audio = World ? World->GetSubsystem<UAudioSubsystem>() : nullptr) {
            Audio->PlaySound(SoundAsset, Volume, false);
        }
    }

    void UAnimNotifyState::NotifyBegin(Engine::USkeletalMeshComponent& Mesh, const Core::FString& Name, double) {
        if (Engine::AActor* Owner = Mesh.GetOwner()) {
            Owner->GetOnAnimNotify().Broadcast(Name + ".Begin");
        }
    }

    void UAnimNotifyState::NotifyEnd(Engine::USkeletalMeshComponent& Mesh, const Core::FString& Name) {
        if (Engine::AActor* Owner = Mesh.GetOwner()) {
            Owner->GetOnAnimNotify().Broadcast(Name + ".End");
        }
    }

    UAnimInstance::UAnimInstance() = default;

    UAnimInstance::~UAnimInstance() = default;

    void UAnimInstance::InitializeAnimation(Engine::USkeletalMeshComponent* Owner) {
        EndNotifyStates();
        mOwner = Owner;
        mTrackToBone.clear();
        mPose.clear();
        mAnimNotifies.clear();
        mPointNotifies.clear();
        mOwnerVelocity = {};
        mHasLastOwnerLocation = false;
        ResetRootMotion();

        mDebugVisits.clear();
        mCurrentDebugVisit = -1;
        NativeInitializeAnimation();

        if (mRootNode != nullptr) {
            mRootNode->Initialize(*this);
        }
    }

    void UAnimInstance::UpdateAnimation(float DeltaSeconds) {
        DeltaSeconds = std::isfinite(DeltaSeconds) ? std::max(DeltaSeconds, 0.0f) : 0.0f;
        mRootMotionDelta = {};
        mAnimNotifies.clear();
        mPointNotifies.clear();
        for (FActiveNotifyState& State : mActiveNotifyStates) {
            State.Seen = false;
        }

        if (mOwner != nullptr) {
            const FVector Location{mOwner->GetWorldMatrix().Origin()};

            if (mHasLastOwnerLocation && DeltaSeconds > 0.0f) {
                mOwnerVelocity = (Location - mLastOwnerLocation) * (1.0f / DeltaSeconds);
            }

            mLastOwnerLocation = Location;
            mHasLastOwnerLocation = true;
        }

        mDebugVisits.clear();
        mCurrentDebugVisit = -1;
        mUpdatedNodes.clear();
        NativeUpdateAnimation(DeltaSeconds);

        if (mRootNode != nullptr) {
            const Engine::FAnimationUpdateContext Context{*this, DeltaSeconds};
            UpdateNode(*mRootNode, Context);
        }

        if (GetSkeleton() == nullptr) {
            mPose.clear();
            mExtractedRootMotion = {};

            return;
        }

        // 트랙이 없는 본은 스켈레톤의 레퍼런스 포즈를 그대로 씁니다.
        GetReferencePose(mPose);
        NativeEvaluateAnimation(mPose);

        if (mRootMotionMode == Engine::ERootMotionMode::RootMotionFromEverything && mRootNode != nullptr) {
            mRootMotionDelta = mRootNode->GetRootMotionDelta();
            mExtractedRootMotion = Engine::FAnimationRuntime::AccumulateRootMotion(mExtractedRootMotion, mRootMotionDelta);
        } else {
            mExtractedRootMotion = {};
        }
    }

    void UAnimInstance::UpdateNode(Engine::FAnimNode_Base& Node, const Engine::FAnimationUpdateContext& Context) {
        if (mUpdatedNodes.emplace(&Node, true).second) {
            Node.Update(Context);
        }
    }

    void UAnimInstance::ResetNodeUpdate(Engine::FAnimNode_Base& Node) {
        mUpdatedNodes.erase(&Node);
    }

    void UAnimInstance::QueueSequenceNotifies(const Engine::FAnimNode_Base& Player, const Asset::UAnimSequence& Sequence, double PreviousTime, double CurrentTime, double DeltaTime, bool Looping, bool PlaybackStarted) {
        const auto& Notifies{ Sequence.GetNotifies() };

        if (Notifies.empty() || mOwner == nullptr || !mOwner->HasBegunPlay()) {
            return;
        }

        const double Length{ Sequence.GetPlayLength() };
        if (Length <= 0.0) return;
        const bool Forward{ DeltaTime > 0.0 };
        const double LoopExit{ Forward ? Length : 0.0 };
        const double LoopEntry{ Forward ? 0.0 : Length };
        const double WrapCount{ Looping ? std::round(std::abs((PreviousTime + DeltaTime) - CurrentTime) / Length) : 0.0 };
        bool IncludeStart{ PlaybackStarted && PreviousTime == LoopEntry };

        if (WrapCount >= static_cast<double>(mAnimNotifies.max_size() / Notifies.size())) {
            return;
        }

        std::erase_if(mActiveNotifyStates, [this, &Player, &Sequence, PlaybackStarted](const FActiveNotifyState& State) {
            if (State.Player != &Player || (!PlaybackStarted && State.Sequence == &Sequence)) return false;
            mNotifyStateCalls.push_back({State, ENotifyStatePhase::End});
            return true;
        });

        auto QueueRange = [this, &Player, &Sequence, &Notifies, Forward](double Start, double End, bool IncludeStartTime, bool LoopBoundary) {
            const auto Lower{ [&Notifies](double Time) {
                return std::ranges::lower_bound(Notifies, Time, {}, &Asset::FAnimNotifyEvent::mTime);
            } };
            const auto Upper{ [&Notifies](double Time) {
                return std::ranges::upper_bound(Notifies, Time, {}, &Asset::FAnimNotifyEvent::mTime);
            } };

            if (Forward) {
                const auto First{ IncludeStartTime ? Lower(Start) : Upper(Start) };
                const auto Last{ Upper(End) };

                for (auto Notify{ First }; Notify < Last; ++Notify) {
                    if (Notify->mDuration != 0.0) continue;
                    if (Notify->mNotifyClass.empty()) mAnimNotifies.push_back(Notify->mName);
                    else mPointNotifies.push_back(*Notify);
                }
            } else {
                const auto First{ std::make_reverse_iterator(IncludeStartTime ? Upper(Start) : Lower(Start)) };
                const auto Last{ std::make_reverse_iterator(Lower(End)) };

                for (auto Notify{ First }; Notify < Last; ++Notify) {
                    if (Notify->mDuration != 0.0) continue;
                    if (Notify->mNotifyClass.empty()) mAnimNotifies.push_back(Notify->mName);
                    else mPointNotifies.push_back(*Notify);
                }
            }
            for (Index_t Index = 0; Index < Notifies.size(); ++Index) {
                const Asset::FAnimNotifyEvent& Notify = Notifies[Index];
                if (Notify.mDuration <= 0.0) continue;

                const double StateEnd = Notify.mTime + Notify.mDuration;
                const bool Traversed = Forward ? End >= Notify.mTime && Start < StateEnd
                    : End <= StateEnd && Start > Notify.mTime;
                auto Active = std::ranges::find_if(mActiveNotifyStates, [&Player, &Sequence, Index](const FActiveNotifyState& State) {
                    return State.Player == &Player && State.Sequence == &Sequence && State.Index == Index;
                });
                if (Active == mActiveNotifyStates.end() && Traversed) {
                    const CoreUObject::UClass* Class = Notify.mStateClass.empty() ? Engine::UAnimNotifyState::StaticClass()
                        : CoreUObject::FReflectionRegistry::FindClass(Notify.mStateClass);
                    if (Class == nullptr || !Class->IsChildOf(Engine::UAnimNotifyState::StaticClass()) || !Class->CanCreate()) continue;
                    std::unique_ptr<CoreUObject::UObject> Object = Class->CreateInstance();
                    Engine::UAnimNotifyState* State = CoreUObject::Cast<Engine::UAnimNotifyState>(Object.get());
                    if (State == nullptr) continue;
                    Object.release();
                    State->SetOuter(mOwner);
                    State->mSourceAbilityTag = Notify.mSourceAbilityTag;
                    State->mHitComponentName = Notify.mHitComponentName;
                    State->mDamageRatio = Notify.mDamageRatio;
                    mActiveNotifyStates.push_back({&Player, &Sequence, Index, std::shared_ptr<Engine::UAnimNotifyState>(State), Notify.mName, Notify.mDuration, true});
                    Active = std::prev(mActiveNotifyStates.end());
                    mNotifyStateCalls.push_back({*Active, ENotifyStatePhase::Begin});
                }
                if (Active == mActiveNotifyStates.end()) continue;

                Active->Seen = true;
                if (LoopBoundary || !Traversed || (Forward ? End >= StateEnd : End <= Notify.mTime)) {
                    mNotifyStateCalls.push_back({*Active, ENotifyStatePhase::End});
                    mActiveNotifyStates.erase(Active);
                }
            }
        };

        const auto Wraps{ static_cast<std::size_t>(WrapCount) };

        for (std::size_t Wrap{}; Wrap < Wraps; ++Wrap) {
            QueueRange(PreviousTime, LoopExit, IncludeStart, true);
            PreviousTime = LoopEntry;
            IncludeStart = true;
        }

        QueueRange(PreviousTime, CurrentTime, IncludeStart, false);
    }

    void UAnimInstance::DispatchNotifies() {
        Core::TArray<Asset::FAnimNotifyEvent> Calls = std::exchange(mPointNotifies, {});
        USkeletalMeshComponent* Mesh = GetOwningComponent();
        if (Mesh == nullptr) return;
        for (const Asset::FAnimNotifyEvent& Event : Calls) {
            const CoreUObject::UClass* Class = CoreUObject::FReflectionRegistry::FindClass(Event.mNotifyClass);
            if (Class == nullptr || !Class->IsChildOf(UAnimNotify::StaticClass()) || !Class->CanCreate()) continue;
            std::unique_ptr<CoreUObject::UObject> Object = Class->CreateInstance();
            if (UAnimNotify* Instance = CoreUObject::Cast<UAnimNotify>(Object.get())) Instance->Notify(*Mesh, Event);
        }
    }

    void UAnimInstance::DispatchNotifyStates(float DeltaSeconds) {
        for (const FActiveNotifyState& State : mActiveNotifyStates) {
            mNotifyStateCalls.push_back({State, State.Seen ? ENotifyStatePhase::Tick : ENotifyStatePhase::End});
        }
        std::erase_if(mActiveNotifyStates, [](const FActiveNotifyState& State) { return !State.Seen; });

        const auto Calls = std::exchange(mNotifyStateCalls, {});
        Engine::USkeletalMeshComponent* Mesh = mOwner;
        if (Mesh == nullptr) return;
        for (const FNotifyStateCall& Call : Calls) {
            const FActiveNotifyState& State = Call.State;
            switch (Call.Phase) {
            case ENotifyStatePhase::Begin: State.Instance->NotifyBegin(*Mesh, State.Name, State.Duration); break;
            case ENotifyStatePhase::Tick: State.Instance->NotifyTick(*Mesh, State.Name, DeltaSeconds); break;
            case ENotifyStatePhase::End: State.Instance->NotifyEnd(*Mesh, State.Name); break;
            }
        }
    }

    void UAnimInstance::EndNotifyStates() {
        for (FActiveNotifyState& State : mActiveNotifyStates) State.Seen = false;
        DispatchNotifyStates(0.0f);
    }

    Core::TArray<Core::FString> UAnimInstance::TakeAnimNotifies() {
        return std::exchange(mAnimNotifies, {});
    }

    const Core::TArray<FTransform>& UAnimInstance::GetPose() const {
        return mPose;
    }

    Engine::ERootMotionMode UAnimInstance::GetRootMotionMode() const {
        return mRootMotionMode;
    }

    void UAnimInstance::SetRootMotionMode(Engine::ERootMotionMode Mode) {
        if (Mode >= Engine::ERootMotionMode::NoRootMotionExtraction && Mode <= Engine::ERootMotionMode::RootMotionFromEverything && mRootMotionMode != Mode) {
            mRootMotionMode = Mode;
            ResetRootMotion();
        }
    }

    FTransform UAnimInstance::GetRootMotionDelta() const {
        return mRootMotionDelta;
    }

    FTransform UAnimInstance::ConsumeExtractedRootMotion() {
        return std::exchange(mExtractedRootMotion, FTransform{});
    }

    void UAnimInstance::ResetRootMotion() {
        mRootMotionDelta = {};
        mExtractedRootMotion = {};
    }

    FTransform UAnimInstance::ExtractSequenceRootMotion(const Asset::UAnimSequence& Sequence, double StartTime, double DeltaTime, bool Looping) {
        const Asset::USkeleton* Skeleton{GetSkeleton()};

        if (mRootMotionMode == Engine::ERootMotionMode::NoRootMotionExtraction || !Sequence.IsRootMotionEnabled() || Skeleton == nullptr || DeltaTime == 0.0) {
            return {};
        }

        const FSequenceBoneMapping& Mapping{GetSequenceBoneMapping(Sequence)};

        if (Mapping.mRootTrack < 0 || Mapping.mRootBone < 0) {
            return {};
        }

        const FTransform Delta{Sequence.ExtractRootMotion(Mapping.mRootTrack, StartTime, DeltaTime, Looping)};
        const FTransform Lock{Sequence.GetRootLockTransform(Mapping.mRootTrack, Skeleton->GetReferencePose()[static_cast<Index_t>(Mapping.mRootBone)])};
        const FQuat Rotation{(Lock.mRotation * Delta.mRotation * Lock.mRotation.Inverse()).Normalized()};

        return {Lock.mRotation.RotateVector(Delta.mLocation) + Lock.mLocation - Rotation.RotateVector(Lock.mLocation), Rotation, {1.0f, 1.0f, 1.0f}};
    }

    Engine::USkeletalMeshComponent* UAnimInstance::GetOwningComponent() const {
        return mOwner;
    }

    Engine::FAnimNode_Base* UAnimInstance::GetRootNode() const {
        return mRootNode;
    }

    const Core::TArray<Engine::FAnimNodeVisit>& UAnimInstance::GetDebugVisits() const {
        return mDebugVisits;
    }

    void UAnimInstance::BeginDebugVisit(const Engine::FAnimNode_Base& Node, const Engine::FPoseLink* Link, float Weight) {
        mDebugVisits.push_back({&Node, Link, Weight, mCurrentDebugVisit});
        mCurrentDebugVisit = static_cast<Int32>(mDebugVisits.size() - 1);
    }

    void UAnimInstance::EndDebugVisit() {
        mCurrentDebugVisit = mDebugVisits[static_cast<Index_t>(mCurrentDebugVisit)].mParentIndex;
    }

    void UAnimInstance::RecordDebugSample(const Engine::FAnimNode_Base& Node, Index_t SampleIndex, float Weight) {
        if (mCurrentDebugVisit >= 0) {
            mDebugVisits.push_back({&Node, nullptr, Weight, mCurrentDebugVisit, SampleIndex});
        }
    }

    const FVector& UAnimInstance::GetOwnerVelocity() const {
        return mOwnerVelocity;
    }

    void UAnimInstance::GetReferencePose(Core::TArray<FTransform>& OutPose) const {
        const Asset::USkeleton* Skeleton{GetSkeleton()};

        if (Skeleton == nullptr) {
            OutPose.clear();

            return;
        }

        OutPose = Skeleton->GetReferencePose();
    }

    void UAnimInstance::NativeInitializeAnimation() {
    }

    void UAnimInstance::NativeUpdateAnimation(float) {
    }

    void UAnimInstance::NativeEvaluateAnimation(Core::TArray<FTransform>& Pose) {
        if (mRootNode == nullptr) {
            return;
        }

        Engine::FPoseContext Output{*this};

        BeginDebugVisit(*mRootNode, nullptr, 1.0f);
        mRootNode->Evaluate(Output);
        EndDebugVisit();

        // 노드가 스켈레톤과 다른 길이의 포즈를 만들지 않도록 길이가 맞을 때만 받아들입니다.
        if (Output.mPose.size() == Pose.size()) {
            Pose = std::move(Output.mPose);
        }
    }

    void UAnimInstance::EvaluateSequence(const Asset::UAnimSequence& Sequence, double Time, bool Looping, Core::TArray<FTransform>& Pose,
        bool Additive, bool UseFirstFrameReference) {
        const Asset::USkeleton* Skeleton{GetSkeleton()};

        if (Skeleton == nullptr || !Sequence.IsValid()) {
            return;
        }

        const FSequenceBoneMapping& Mapping{GetSequenceBoneMapping(Sequence)};
        const Core::TArray<Int32>& TrackToBone{Mapping.mTrackToBone};

        Sequence.GetTrackPose(Time, Looping, mTrackPose);
        if (Additive && UseFirstFrameReference) {
            const auto& Tracks = Sequence.GetDataModel().GetBoneAnimationTracks();
            const auto ScaleRatio = [](float Sample, float Reference) {
                return std::abs(Reference) > 0.000001f ? Sample / Reference : 1.0f;
            };
            for (Index_t Track = 0; Track < std::min(mTrackPose.size(), Tracks.size()); ++Track) {
                const Asset::FRawAnimSequenceTrack& Keys = Tracks[Track].mInternalTrack;
                FTransform& Sample = mTrackPose[Track];
                Sample.mLocation -= Keys.mPosKeys.front();
                Sample.mRotation = (Sample.mRotation * Keys.mRotKeys.front().Inverse()).Normalized();
                const FVector& Scale = Keys.mScaleKeys.front();
                Sample.mScale = FVector{
                    ScaleRatio(Sample.mScale.x, Scale.x),
                    ScaleRatio(Sample.mScale.y, Scale.y),
                    ScaleRatio(Sample.mScale.z, Scale.z)
                };
            }
        }

        for (Index_t Track{}; Track < std::min(mTrackPose.size(), TrackToBone.size()); ++Track) {
            const Int32 Bone{TrackToBone[Track]};

            if (Bone >= 0 && Bone < Pose.size()) {
                Pose[Bone] = mTrackPose[Track];
            }
        }

        if (!Additive && Mapping.mRootTrack >= 0 && Mapping.mRootBone >= 0 && (Sequence.IsRootLockForced() || (Sequence.IsRootMotionEnabled() && mRootMotionMode != Engine::ERootMotionMode::NoRootMotionExtraction))) {
            const Int32 RootBone{Mapping.mRootBone};
            const FTransform Lock{Sequence.GetRootLockTransform(Mapping.mRootTrack, Skeleton->GetReferencePose()[RootBone])};

            Pose[RootBone].mLocation = Lock.mLocation;
            Pose[RootBone].mRotation = Lock.mRotation;
        }
    }

    const UAnimInstance::FSequenceBoneMapping& UAnimInstance::GetSequenceBoneMapping(const Asset::UAnimSequence& Sequence) {
        const CoreUObject::TObjectRef<const Asset::UAnimSequence> Handle{&Sequence};
        auto Mapping{mTrackToBone.find(Handle)};

        if (Mapping != mTrackToBone.end() && Mapping->second.mRootMotionBone == Sequence.GetRootMotionBone()) {
            return Mapping->second;
        }

        FSequenceBoneMapping Data{};

        Data.mRootMotionBone = Sequence.GetRootMotionBone();

        if (const Asset::USkeleton* Skeleton{GetSkeleton()}) {
            const auto& Bones{Skeleton->GetBones()};
            const auto& Tracks{Sequence.GetDataModel().GetBoneAnimationTracks()};
            Core::TMap<Core::FString, Index_t> BoneIndices{};
            std::size_t Matched{};
            Int32 RootCount{};

            Data.mTrackToBone.assign(Tracks.size(), -1);
            BoneIndices.reserve(Bones.size());

            for (Index_t Index{}; Index < Bones.size(); ++Index) {
                BoneIndices.emplace(Bones[Index].GetName(), Index);

                if (Bones[Index].GetParentIndex() < 0 && (Data.mRootMotionBone.empty() || Bones[Index].GetName() == Data.mRootMotionBone)) {
                    Data.mRootBone = static_cast<Int32>(Index);
                    ++RootCount;
                }
            }

            if (RootCount != 1) {
                Data.mRootBone = -1;
            }

            for (Index_t Track{}; Track < Tracks.size(); ++Track) {
                if (const auto Found{BoneIndices.find(Tracks[Track].mName)}; Found != BoneIndices.end()) {
                    Data.mTrackToBone[Track] = static_cast<Int32>(Found->second);
                    ++Matched;

                    if (Found->second == Data.mRootBone) {
                        Data.mRootTrack = static_cast<Int32>(Track);
                    }
                }
            }

            if (Matched == 0) {
                Core::ErrorHandler::Report("Animation", "No track of animation '" + Sequence.GetName() + "' matches a bone of the skeleton", Core::ErrorHandler::EErrorLevel::Warning);
            }
        }

        return mTrackToBone.insert_or_assign(Handle, std::move(Data)).first->second;
    }

    bool UAnimInstance::GetBoolVariable(const Core::FString&) const {
        return false;
    }

    bool UAnimInstance::HasGraphVariable(const Core::FString&, bool) const {
        return false;
    }

    void UAnimInstance::GetDebugVariables(Core::TArray<Engine::FAnimNodeValue>&) {
    }

    bool UAnimInstance::TryGetNumericVariable(const Core::FString& Name, double& Value) const {
        if (!HasGraphVariable(Name, false)) {
            return false;
        }

        Value = GetFloatVariable(Name);
        return true;
    }

    float UAnimInstance::GetFloatVariable(const Core::FString&) const {
        return 0.0f;
    }

    bool UAnimInstance::GetNodeLayout(const Engine::FAnimNode_Base*, float&, float&) const {
        return false;
    }

    void UAnimInstance::PostEditChangeProperty(const CoreUObject::FPropertyChangedEvent& Event) {
        CoreUObject::UObject::PostEditChangeProperty(Event);

        if (mOwner != nullptr) {
            InitializeAnimation(mOwner);
        }
    }

    const Asset::USkeleton* UAnimInstance::GetSkeleton() const {
        return mOwner != nullptr ? mOwner->GetSkeleton() : nullptr;
    }

    const Asset::UAnimSequence* UAnimInstance::LoadAnimSequence(const Core::FString& Path) const {
        Asset::FAssetManager* Assets{mOwner != nullptr && mOwner->GetWorld() != nullptr ? mOwner->GetWorld()->GetAssets() : nullptr};

        if (Assets == nullptr || Path.empty()) {
            return nullptr;
        }

        Core::FString Error{};
        const Asset::UAnimSequence* Sequence{Assets->LoadAnimSequence(Core::FilePath::FromUtf8(Path), Error)};

        if (Sequence == nullptr) {
            Core::ErrorHandler::Report("Animation", "Cannot load animation '" + Path + "': " + Error, Core::ErrorHandler::EErrorLevel::Warning);
        }

        return Sequence;
    }

    const Asset::UBlendSpace* UAnimInstance::LoadBlendSpace(const Core::FString& Path) const {
        Asset::FAssetManager* Assets{mOwner != nullptr && mOwner->GetWorld() != nullptr ? mOwner->GetWorld()->GetAssets() : nullptr};

        if (Assets == nullptr || Path.empty()) {
            return nullptr;
        }

        Core::FString Error{};
        const Asset::UBlendSpace* BlendSpace{Assets->LoadBlendSpace(Core::FilePath::FromUtf8(Path), Error)};

        if (BlendSpace == nullptr) {
            Core::ErrorHandler::Report("Animation", "Cannot load blend space '" + Path + "': " + Error, Core::ErrorHandler::EErrorLevel::Warning);
        }

        return BlendSpace;
    }

}
