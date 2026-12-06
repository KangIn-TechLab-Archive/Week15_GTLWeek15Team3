#include "FLuaRuntime.h"
#include "Audio/FLoopingMusic.h"

#include "Core/Literals/UnitLiterals.h"
#include "Core/Math/FBox.h"
#include "Core/Math/FRotator.h"
#include "Core/Math/FQuat.h"
#include "Core/Math/FTransform.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/FReflectionRegistry.h"
#include "Engine/AActor.h"
#include "Engine/ACharacter.h"
#include "Engine/AEnemyCharacter.h"
#include "Engine/AGameMode.h"
#include "Engine/AProjectGameModeBase.h"
#include "Engine/Animation/UAnimSingleNodeInstance.h"
#include "Engine/AHUD.h"
#include "Engine/ALevelSequenceActor.h"
#include "Engine/APawn.h"
#include "Engine/APlayerController.h"
#include "Engine/AStaticMeshActor.h"
#include "Engine/ATestCharacter.h"
#include "Engine/AbilitySystem/GA_HunterStance.h"
#include "Engine/Audio/UAudioSubsystem.h"
#include "Engine/UGameInstance.h"
#include "Engine/UI/UButton.h"
#include "Engine/UI/UImage.h"
#include "Engine/UI/UListBox.h"
#include "Engine/UI/UProgressBar.h"
#include "Engine/UI/UTextBlock.h"
#include "Engine/UI/UUserWidget.h"
#include "Engine/Component/UActorComponent.h"
#include "Engine/Component/UBillboardTextComponent.h"
#include "Engine/Component/UCameraComponent.h"
#include "Engine/Component/UHeightFogComponent.h"
#include "Engine/Component/UPathFollowingComponent.h"
#include "Engine/Component/UPrimitiveComponent.h"
#include "Engine/Component/UProjectileMovementComponent.h"
#include "Engine/Component/USimpleVehicleMovementComponent.h"
#include "Engine/Component/USkeletalMeshComponent.h"
#include "Engine/HunterPose.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "Engine/Component/UVehicleMovementComponent.h"
#include "Engine/FWorldHit.h"
#include "Engine/Navigation/UNavigationSystem.h"
#include "Engine/UWorld.h"
#include "PhysicsRuntime/CollisionTypes.h"
#include "PhysicsRuntime/FPhysicsRuntime.h"
#include "PhysicsRuntime/FVehicleManager.h"

#include "Asset/Animation/UAnimSequence.h"
#include "Asset/FAssetManager.h"
#include "Asset/USkeleton.h"
#include "Asset/Sequence/ULevelSequence.h"
#include "Core/FilePath.h"

#include <PxMaterial.h>
#include <PxPhysics.h>
#include <PxRigidActor.h>
#include <PxShape.h>

#include <cmath>
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <string>
#include <tuple>

// 배경 음악은 Windows에 기본으로 있는 MCI로 재생합니다(mp3, wav 지원). windows.h 매크로가 다른 코드와 부딪히지 않도록 함수 하나만 선언합니다.
struct HWND__;
extern "C" __declspec(dllimport) unsigned long __stdcall mciSendStringW(const wchar_t* Command, wchar_t* ReturnString, unsigned int ReturnLength, HWND__* Callback);
#pragma comment(lib, "winmm.lib")

using namespace Engine;
using namespace Core::Literals;

// Resolve a hierarchy transform without changing the pose being sampled.
static FTransform GetPoseTransform(const Core::TArray<FTransform>& Pose, const Core::TArray<Asset::FMeshImportBone>& Bones, Int32 Bone) {
    FTransform Transform{};
    for (; Bone >= 0; Bone = Bones[Bone].GetParentIndex()) {
        Transform *= Pose[Bone];
    }
    return Transform;
}

static FQuat SwingBetween(const FVector& Source, const FVector& Destination) {
    const FVector From{Source.Normalized()};
    const FVector To{Destination.Normalized()};
    const float Dot{std::clamp(From.Dot(To), -1.0f, 1.0f)};
    if (Dot < -0.9999f) {
        const FVector Axis{From.Cross(std::abs(From.z) > 0.8f ? FVector{1, 0, 0} : FVector{0, 0, 1}).Normalized()};
        return FQuat{Axis, std::acos(-1.0f)};
    }
    const FVector Cross{From.Cross(To)};
    return FQuat{Cross.x, Cross.y, Cross.z, 1.0f + Dot}.Normalized();
}

// Optional target fields: Plant (0..1) blends toward the clip's flat foot at GroundTime seconds, ToeDown (radians) pitches the planted foot.
static void PlaceAnimationFoot(const Engine::USkeletalMeshComponent& Mesh, const sol::table& Target, const Core::TArray<FTransform>& GroundPose, Core::TArray<FTransform>& Pose) {
    const auto FootName{Target.get<sol::optional<Core::FString>>("Foot")};
    const auto WorldPosition{Target.get<sol::optional<FVector>>("Position")};
    const auto* Skeleton{Mesh.GetSkeleton()};
    if (!FootName || !WorldPosition || !WorldPosition->IsFinite() || Skeleton == nullptr) {
        return;
    }

    const auto& Bones{Skeleton->GetBones()};
    const Index_t FootIndex{Mesh.GetBoneIndex(*FootName)};
    if (FootIndex >= Bones.size() || Bones.size() != Pose.size()) {
        return;
    }
    const Int32 Foot{static_cast<Int32>(FootIndex)};
    const Int32 Knee{Bones[Foot].GetParentIndex()};
    const Int32 Hip{Knee >= 0 ? Bones[Knee].GetParentIndex() : -1};
    if (Hip < 0) {
        return;
    }

    const FTransform Component{Mesh.GetTransform()};
    FTransform HipPose{GetPoseTransform(Pose, Bones, Hip)};
    FTransform KneePose{GetPoseTransform(Pose, Bones, Knee)};
    FTransform FootPose{GetPoseTransform(Pose, Bones, Foot)};
    const FVector Upper{KneePose.mLocation - HipPose.mLocation};
    const FVector Lower{FootPose.mLocation - KneePose.mLocation};
    const FVector ToTarget{Component.InverseTransformPosition(*WorldPosition) - HipPose.mLocation};
    const float UpperLength{Upper.Length()};
    const float LowerLength{Lower.Length()};
    const float TargetLength{ToTarget.Length()};
    if (std::min({UpperLength, LowerLength, TargetLength}) < 0.001f) {
        return;
    }

    const FVector Axis{ToTarget / TargetLength};
    const FVector AnimatedBend{Upper - Axis * Upper.Dot(Axis)};
    const FVector Forward{0.0f, 1.0f, 0.0f};
    const FVector ForwardBend{Forward - Axis * Forward.Dot(Axis)};
    const FVector Bend{(AnimatedBend.Normalized() + ForwardBend.Normalized() * 2.0f).Normalized()};
    const float Distance{std::clamp(TargetLength, std::abs(UpperLength - LowerLength) + 0.0001f, UpperLength + LowerLength - 0.0001f)};
    const float Along{(UpperLength * UpperLength - LowerLength * LowerLength + Distance * Distance) / (2 * Distance)};
    const float Height{std::sqrt(std::max(0.0f, UpperLength * UpperLength - Along * Along))};
    const FVector KneePosition{HipPose.mLocation + Axis * Along + Bend.Normalized() * Height};
    const FVector FootPosition{HipPose.mLocation + Axis * Distance};

    const float Plant{Target.get_or("Plant", 0.0f)};
    if (std::isfinite(Plant) && Plant > 0.0f) {
        const FQuat GroundRotation{GetPoseTransform(GroundPose, Bones, Foot).mRotation};
        FootPose.mRotation = FootPose.mRotation.Slerp(GroundRotation, std::min(Plant, 1.0f));
    }
    const float ToeDown{Target.get_or("ToeDown", 0.0f)};
    if (std::isfinite(ToeDown) && ToeDown != 0.0f) {
        FootPose.mRotation = FQuat{FVector{1.0f, 0.0f, 0.0f}, -ToeDown} * FootPose.mRotation;
    }
    HipPose.mRotation = SwingBetween(Upper, KneePosition - HipPose.mLocation) * HipPose.mRotation;
    KneePose.mRotation = SwingBetween(Lower, FootPosition - KneePosition) * KneePose.mRotation;
    KneePose.mLocation = KneePosition;
    FootPose.mLocation = FootPosition;

    Pose[Hip] = HipPose.GetRelativeTransform(GetPoseTransform(Pose, Bones, Bones[Hip].GetParentIndex()));
    Pose[Knee] = KneePose.GetRelativeTransform(HipPose);
    Pose[Foot] = FootPose.GetRelativeTransform(KneePose);
}

// Turns one bone in component space (Yaw about up, Pitch about the side axis, Roll about forward; degrees) and keeps its children attached.
static void RotateAnimationBone(const Engine::USkeletalMeshComponent& Mesh, const sol::table& Entry, Core::TArray<FTransform>& Pose) {
    const auto BoneName{Entry.get<sol::optional<Core::FString>>("Bone")};
    const auto* Skeleton{Mesh.GetSkeleton()};
    if (!BoneName || Skeleton == nullptr) {
        return;
    }
    const auto& Bones{Skeleton->GetBones()};
    const Index_t Index{Mesh.GetBoneIndex(*BoneName)};
    if (Index >= Bones.size() || Bones.size() != Pose.size()) {
        return;
    }
    constexpr float Radians{3.14159265f / 180.0f};
    const float Yaw{Entry.get_or("Yaw", 0.0f) * Radians};
    const float Pitch{Entry.get_or("Pitch", 0.0f) * Radians};
    const float Roll{Entry.get_or("Roll", 0.0f) * Radians};
    if (!std::isfinite(Yaw) || !std::isfinite(Pitch) || !std::isfinite(Roll)) {
        return;
    }
    const Int32 Bone{static_cast<Int32>(Index)};
    const Int32 Parent{Bones[Bone].GetParentIndex()};
    FTransform BonePose{GetPoseTransform(Pose, Bones, Bone)};
    const FQuat Turn{FQuat{FVector{0.0f, 0.0f, 1.0f}, Yaw} * FQuat{FVector{1.0f, 0.0f, 0.0f}, Pitch} * FQuat{FVector{0.0f, 1.0f, 0.0f}, Roll}};
    BonePose.mRotation = Turn * BonePose.mRotation;
    Pose[Bone] = Parent >= 0 ? BonePose.GetRelativeTransform(GetPoseTransform(Pose, Bones, Parent)) : BonePose;
}



namespace {

    // 구간 반복 시 루프 끝에서 LoopStart 직전 소리로 넘어가는 교차 길이(초)
    constexpr float LoopCrossfadeSeconds{0.6f};

    bool SendMusicCommand(const std::wstring& Command) {
        return mciSendStringW(Command.c_str(), nullptr, 0, nullptr) == 0;
    }

    void SetMusicVolume(float Volume) {
        // MCI 음량은 0~1000입니다.
        SendMusicCommand(L"setaudio macaw_bgm volume to " + std::to_wstring(static_cast<int>(std::clamp(Volume, 0.0f, 1.0f) * 1000.0f)));
        FLoopingMusic::SetVolume(Volume);
    }

    Engine::UActorComponent* FindComponent(const Engine::AActor& Actor, const CoreUObject::UClass* Class) {
        return Actor.GetComponentByClass(Class);
    }

    Engine::UProjectileMovementComponent& ResolveMovement(const Engine::AActor& Actor) {
        if (auto* Movement{static_cast<Engine::UProjectileMovementComponent*>(FindComponent(Actor, Engine::UProjectileMovementComponent::StaticClass()))}) {
            return *Movement;
        }
        throw sol::error{"Actor needs a Projectile Movement component for Velocity"};
    }

    physx::PxShape* GetSinglePhysicsShape(const Engine::UPrimitiveComponent* Component) {
        const auto* Body{Component != nullptr ? Component->GetBodyInstance().GetPxRigidActor() : nullptr};
        physx::PxShape* Shape{};
        return Body != nullptr && Body->getNbShapes() == 1 && Body->getShapes(&Shape, 1) == 1 ? Shape : nullptr;
    }

}

void Engine::StopLuaMusic() {
    SendMusicCommand(L"close macaw_bgm");
    FLoopingMusic::Stop();
}

AActor& FLuaRuntime::FActorRef::Resolve() const {
    auto* Actor{mActor.Get()};
    if (Actor == nullptr || Actor->IsPendingDestroy()) {
        throw sol::error{"Actor is no longer valid"};
    }
    return *Actor;
}

FLuaRuntime::FLuaComponentRef::FLuaComponentRef(UActorComponent* Component)
    : mComponent(CoreUObject::MakeObjectRef(Component)) {
}

UActorComponent* FLuaRuntime::FLuaComponentRef::Get() const {
    auto* Component{mComponent.Get()};
    const auto* Owner{Component != nullptr ? Component->GetOwner() : nullptr};
    return Owner != nullptr && !Owner->IsPendingDestroy() ? Component : nullptr;
}

UActorComponent& FLuaRuntime::FLuaComponentRef::Resolve() const {
    auto* Component{Get()};
    if (Component == nullptr) {
        throw sol::error{"Component is no longer valid"};
    }
    return *Component;
}

void FLuaRuntime::RegisterBindings(sol::state_view Lua) {
    auto Vector{Lua.new_usertype<FVector>("Vector", sol::constructors<FVector(), FVector(float, float, float)>())};
    Vector["x"] = &FVector::x;
    Vector["y"] = &FVector::y;
    Vector["z"] = &FVector::z;
    Vector["Length"] = &FVector::Length;
    Vector["LengthSquared"] = &FVector::LengthSquared;
    Vector["Normalized"] = &FVector::Normalized;
    Vector[sol::meta_function::addition] = [](const FVector& Left, const FVector& Right) {
        return Left + Right;
    };
    Vector[sol::meta_function::subtraction] = [](const FVector& Left, const FVector& Right) {
        return Left - Right;
    };
    Vector[sol::meta_function::multiplication] = sol::overload([](const FVector& Value, float Scalar) {
        return Value * Scalar;
    }, [](float Scalar, const FVector& Value) {
        return Value * Scalar;
    });

    auto Rotator{Lua.new_usertype<FRotator>("Rotator", sol::constructors<FRotator(), FRotator(float, float, float)>())};
    Rotator["Pitch"] = &FRotator::pitch;
    Rotator["Yaw"] = &FRotator::yaw;
    Rotator["Roll"] = &FRotator::roll;

    auto Quat{Lua.new_usertype<FQuat>("Quat", sol::constructors<FQuat(), FQuat(const FVector&, float)>())};
    Quat["Normalized"] = &FQuat::Normalized;
    Quat["RotateVector"] = &FQuat::RotateVector;
    Quat[sol::meta_function::multiplication] = [](const FQuat& Left, const FQuat& Right) {
        return Left * Right;
    };

    auto Transform{Lua.new_usertype<FTransform>("Transform", sol::constructors<FTransform()>())};
    Transform["Location"] = &FTransform::mLocation;
    Transform["Rotation"] = &FTransform::mRotation;
    Transform["Scale"] = &FTransform::mScale;
    Transform["GetRotator"] = &FTransform::GetRotator;
    Transform["SetRotator"] = &FTransform::SetRotator;

    Lua.new_enum<Engine::EDepthOfFieldApertureShape>("DepthOfFieldApertureShape", {
        {"Circle", Engine::EDepthOfFieldApertureShape::Circle},
        {"Pentagon", Engine::EDepthOfFieldApertureShape::Pentagon},
        {"Hexagon", Engine::EDepthOfFieldApertureShape::Hexagon}
    });

    // 액터·컴포넌트에 지정할 수 있는 그룹만 노출합니다. 내부 경계 그룹은 SetTickGroup이 거부합니다.
    Lua.new_enum<Engine::ETickingGroup>("TickGroup", {
        {"PrePhysics", Engine::ETickingGroup::PrePhysics},
        {"DuringPhysics", Engine::ETickingGroup::DuringPhysics},
        {"PostPhysics", Engine::ETickingGroup::PostPhysics},
        {"PostUpdateWork", Engine::ETickingGroup::PostUpdateWork}
    });

    Lua.new_enum<Engine::EPathFollowingStatus>("PathFollowingStatus", {
        {"Idle", Engine::EPathFollowingStatus::Idle},
        {"Moving", Engine::EPathFollowingStatus::Moving},
        {"Arrived", Engine::EPathFollowingStatus::Arrived},
        {"Blocked", Engine::EPathFollowingStatus::Blocked}
    });

    // 쿼리와 시뮬레이션 참여 여부를 Lua에서도 각각 보존하기 위해 네이티브 충돌 모드를 그대로 노출
    using PhysicsRuntime::ECollisionEnabled;
    Lua.new_enum<ECollisionEnabled>("CollisionEnabled", {
        {"NoCollision", ECollisionEnabled::NoCollision},
        {"QueryOnly", ECollisionEnabled::QueryOnly},
        {"PhysicsOnly", ECollisionEnabled::PhysicsOnly},
        {"QueryAndPhysics", ECollisionEnabled::QueryAndPhysics}
    });

    auto DepthOfField{Lua.new_usertype<Engine::FDepthOfFieldSettings>("DepthOfFieldSettings", sol::constructors<Engine::FDepthOfFieldSettings()>())};
    DepthOfField["Enabled"] = &Engine::FDepthOfFieldSettings::mEnabled;
    DepthOfField["FocalDistance"] = sol::property([](const Engine::FDepthOfFieldSettings& Settings) {
        return Settings.mFocalDistance.GetBase();
    }, [](Engine::FDepthOfFieldSettings& Settings, float Meters) {
        Settings.mFocalDistance = Core::FLength::FromBase(Meters);
    });
    DepthOfField["MaxBlurRadius"] = &Engine::FDepthOfFieldSettings::mMaxBlurRadius;
    DepthOfField["FStop"] = &Engine::FDepthOfFieldSettings::mFStop;
    DepthOfField["ApertureShape"] = &Engine::FDepthOfFieldSettings::mApertureShape;
    DepthOfField["NearBlur"] = &Engine::FDepthOfFieldSettings::mNearBlur;
    DepthOfField["FarBlur"] = &Engine::FDepthOfFieldSettings::mFarBlur;

    auto Hit{Lua.new_usertype<Engine::FHitResult>("HitResult", sol::no_constructor)};
    Hit["BlockingHit"] = sol::readonly(&Engine::FHitResult::mBlockingHit);
    Hit["ImpactPoint"] = sol::readonly(&Engine::FHitResult::mImpactPoint);
    Hit["Normal"] = sol::readonly(&Engine::FHitResult::mNormal);
    Hit["Time"] = sol::readonly(&Engine::FHitResult::mTime);
    Hit["Distance"] = sol::property([](const Engine::FHitResult& Value) {
        return Value.mDistance.GetBase();
    });
    Hit["Location"] = sol::readonly(&Engine::FHitResult::mLocation);
    Hit["ImpactNormal"] = sol::readonly(&Engine::FHitResult::mImpactNormal);
    Hit["StartPenetrating"] = sol::readonly(&Engine::FHitResult::mStartPenetrating);
    Hit["PenetrationDepth"] = sol::property([](const Engine::FHitResult& Value) {
        return Value.mPenetrationDepth.GetBase();
    });
    Hit["SurfaceFriction"] = sol::property([](const Engine::FHitResult& Value) -> sol::optional<float> {
        const auto* Shape{GetSinglePhysicsShape(Value.GetComponent())};
        physx::PxMaterial* Material{};
        if (Shape != nullptr && Shape->getMaterials(&Material, 1) == 1 && Material != nullptr) {
            return Material->getDynamicFriction();
        }
        return sol::nullopt;
    });

    auto RaycastHit{Lua.new_usertype<Engine::FWorldHit>("RaycastHit", sol::no_constructor)};
    RaycastHit["IsHit"] = sol::property([](const Engine::FWorldHit& Value) {
        return Value.mActor.Get() != nullptr;
    });
    RaycastHit["Position"] = sol::readonly(&Engine::FWorldHit::mPosition);
    RaycastHit["Distance"] = sol::property([](const Engine::FWorldHit& Value) {
        return Value.mDistance.GetBase();
    });

    auto Component{Lua.new_usertype<FLuaComponentRef>("Component", sol::no_constructor)};
    Component["IsValid"] = [](const FLuaComponentRef& Ref) {
        return Ref.Get() != nullptr;
    };
    Component["Name"] = sol::property([](const FLuaComponentRef& Ref) {
        return Ref.Resolve().GetName();
    });
    Component["Owner"] = sol::property([](const FLuaComponentRef& Ref) {
        return FActorRef{CoreUObject::MakeObjectRef(Ref.Resolve().GetOwner())};
    });
    Component["GetTickGroup"] = [](const FLuaComponentRef& Ref) {
        return Ref.Resolve().GetTickGroup();
    };
    // 변경은 다음 프레임 배치부터 적용됩니다.
    Component["SetTickGroup"] = [](const FLuaComponentRef& Ref, Engine::ETickingGroup Group) {
        return Ref.Resolve().SetTickGroup(Group);
    };
    // 충돌을 잠시 끈 뒤 원래 모드로 복구할 수 있도록 프리미티브의 현재 바디 설정을 조회
    Component["GetCollisionEnabled"] = [](const FLuaComponentRef& Ref) -> sol::optional<ECollisionEnabled> {
        if (const auto* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(&Ref.Resolve())}) {
            return Primitive->GetCollisionEnabled();
        }
        return sol::nullopt;
    };
    Component["SetCollisionEnabled"] = [](const FLuaComponentRef& Ref, sol::stack_object Mode) {
        auto* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(&Ref.Resolve())};
        // LuaJIT이 숫자 형태의 문자열도 숫자로 변환하므로 실제 숫자로 전달된 모드만 허용
        if (Primitive == nullptr || Mode.get_type() != sol::type::number) {
            return false;
        }
        const double Value{Mode.as<double>()};
        // 8비트 열거형으로 좁히기 전에 소수와 범위 밖 값이 다른 모드로 변환되는 것을 방지
        if (Value < static_cast<double>(ECollisionEnabled::NoCollision) ||
            Value > static_cast<double>(ECollisionEnabled::QueryAndPhysics) || Value != std::trunc(Value)) {
            return false;
        }

        // 기존 차단·겹침 응답을 유지하면서 실제 물리 형상에 모드를 반영하는 작업은 바디에 위임
        Primitive->SetCollisionEnabled(static_cast<ECollisionEnabled>(Value));
        return true;
    };
    Component["RequestPathMove"] = [](const FLuaComponentRef& Ref, const FVector& Goal) {
        Engine::UPathFollowingComponent* PathFollowing{CoreUObject::Cast<Engine::UPathFollowingComponent>(&Ref.Resolve())};
        Engine::ACharacter* Character{PathFollowing != nullptr ? CoreUObject::Cast<Engine::ACharacter>(PathFollowing->GetOwner()) : nullptr};
        return Character != nullptr && Goal.IsFinite() && PathFollowing->RequestMove(*Character, Goal);
    };
    Component["AdvancePathMove"] = [](const FLuaComponentRef& Ref, float DeltaTime) {
        Engine::UPathFollowingComponent* PathFollowing{CoreUObject::Cast<Engine::UPathFollowingComponent>(&Ref.Resolve())};
        Engine::ACharacter* Character{PathFollowing != nullptr ? CoreUObject::Cast<Engine::ACharacter>(PathFollowing->GetOwner()) : nullptr};
        return Character != nullptr ? PathFollowing->Advance(*Character, DeltaTime) : Engine::EPathFollowingStatus::Idle;
    };
    Component["CancelPathMove"] = [](const FLuaComponentRef& Ref, sol::optional<bool> StopCharacter) {
        auto* PathFollowing{CoreUObject::Cast<Engine::UPathFollowingComponent>(&Ref.Resolve())};
        if (PathFollowing == nullptr) {
            return;
        }
        // 경로 재탐색 시 기존 경유점과 진행도만 해제. 새 경로로 이어 걸을 수 있도록 현재 속도 유지
        PathFollowing->CancelMove();
        if (!StopCharacter.value_or(false)) {
            return;
        }
        // 추적 종료 시 이미 누적된 이동 입력까지 소비한 뒤 감속 대기 없이 정지
        // 입력을 남겨 두면 속도를 0으로 만들어도 다음 이동 틱에서 다시 가속할 가능성
        if (auto* Character{CoreUObject::Cast<Engine::ACharacter>(PathFollowing->GetOwner())}) {
            Character->ConsumeMovementInputVector();
            if (auto* Movement{Character->GetCharacterMovement()}) {
                Movement->StopMovementImmediately();
            }
        }
    };
    Component["SetAnimGraphFloat"] =[](const FLuaComponentRef& Ref, const Core::FString& Name, float Value) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->SetAnimGraphFloat(Name, Value);
    };
    Component["SetAnimGraphBool"] = [](const FLuaComponentRef& Ref, const Core::FString& Name, bool Value) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->SetAnimGraphBool(Name, Value);
    };
    Component["RestartAnimGraphPlayer"] = [](const FLuaComponentRef& Ref, const Core::FString& Name) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->RestartAnimGraphPlayer(Name);
    };
    Component["IsAnimGraphPlayerFinished"] = [](const FLuaComponentRef& Ref, const Core::FString& Name) {
        const auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->IsAnimGraphPlayerFinished(Name);
    };
    Component["GetDepthOfFieldSettings"] = [](const FLuaComponentRef& Ref) -> sol::optional<Engine::FDepthOfFieldSettings> {
        if (const auto* Camera{CoreUObject::Cast<Engine::UCameraComponent>(&Ref.Resolve())}) {
            return Camera->GetDepthOfFieldSettings();
        }

        return sol::nullopt;
    };
    Component["SetDepthOfFieldSettings"] = [](const FLuaComponentRef& Ref, const Engine::FDepthOfFieldSettings& Settings) {
        auto* Camera{CoreUObject::Cast<Engine::UCameraComponent>(&Ref.Resolve())};
        return Camera != nullptr && Camera->SetDepthOfFieldSettings(Settings);
    };
    Component["SetDepthOfFieldFocalDistance"] = [](const FLuaComponentRef& Ref, float Distance) {
        auto* Camera{CoreUObject::Cast<Engine::UCameraComponent>(&Ref.Resolve())};
        return Camera != nullptr && Camera->SetDepthOfFieldFocalDistance(Core::FLength::FromBase(Distance));
    };
    // 렌즈 값은 mm 단위로 주고받습니다. 카메라 컴포넌트가 아니면 nil 또는 false를 반환합니다.
    Component["GetFocalLength"] = [](const FLuaComponentRef& Ref) -> sol::optional<float> {
        if (const auto* Camera{CoreUObject::Cast<Engine::UCameraComponent>(&Ref.Resolve())}) {
            return Camera->GetFocalLength().GetBase() * 1000.0f;
        }

        return sol::nullopt;
    };
    Component["SetFocalLength"] = [](const FLuaComponentRef& Ref, float Millimeters) {
        auto* Camera{CoreUObject::Cast<Engine::UCameraComponent>(&Ref.Resolve())};
        return Camera != nullptr && Camera->SetFocalLength(Core::FLength::FromBase(Millimeters * 0.001f));
    };
    Component["GetSensorHeight"] = [](const FLuaComponentRef& Ref) -> sol::optional<float> {
        if (const auto* Camera{CoreUObject::Cast<Engine::UCameraComponent>(&Ref.Resolve())}) {
            return Camera->GetSensorHeight().GetBase() * 1000.0f;
        }

        return sol::nullopt;
    };
    Component["SetSensorHeight"] = [](const FLuaComponentRef& Ref, float Millimeters) {
        auto* Camera{CoreUObject::Cast<Engine::UCameraComponent>(&Ref.Resolve())};
        return Camera != nullptr && Camera->SetSensorHeight(Core::FLength::FromBase(Millimeters * 0.001f));
    };
    Component["SetUseFieldOfView"] = [](const FLuaComponentRef& Ref, bool UseFieldOfView) {
        auto* Camera{CoreUObject::Cast<Engine::UCameraComponent>(&Ref.Resolve())};
        return Camera != nullptr && Camera->SetUseFieldOfView(UseFieldOfView);
    };
    Component["SetDriveTorque"] = [](const FLuaComponentRef& Ref, float Torque, Uint32 WheelIndex) {
        auto* Movement{CoreUObject::Cast<Engine::USimpleVehicleMovementComponent>(&Ref.Resolve())};
        return Movement != nullptr && Movement->SetDriveTorque(Torque * 1_Nm, WheelIndex);
    };
    Component["SetBrakeTorque"] = [](const FLuaComponentRef& Ref, float Torque, Uint32 WheelIndex) {
        auto* Movement{CoreUObject::Cast<Engine::USimpleVehicleMovementComponent>(&Ref.Resolve())};
        return Movement != nullptr && Movement->SetBrakeTorque(Torque * 1_Nm, WheelIndex);
    };
    Component["SetSteerAngle"] = [](const FLuaComponentRef& Ref, float AngleDegrees, Uint32 WheelIndex) {
        auto* Movement{CoreUObject::Cast<Engine::USimpleVehicleMovementComponent>(&Ref.Resolve())};
        return Movement != nullptr && Movement->SetSteerAngle(AngleDegrees * 1_deg, WheelIndex);
    };
    Component["SetDriveInput"] = [](const FLuaComponentRef& Ref, float Throttle, float Brake, float Steering) {
        auto* Movement{CoreUObject::Cast<Engine::UVehicleMovementComponent>(&Ref.Resolve())};
        return Movement != nullptr && Movement->SetDriveInput(Throttle, Brake, Steering);
    };
    Component["ResetDrive"] = [](const FLuaComponentRef& Ref) {
        auto* Movement{CoreUObject::Cast<Engine::UVehicleMovementComponent>(&Ref.Resolve())};
        return Movement != nullptr && Movement->ResetDrive();
    };
    Component["SetWheelMesh"] = [](const FLuaComponentRef& Ref, Uint32 WheelIndex, sol::optional<FLuaComponentRef> MeshRef) {
        auto* Movement{CoreUObject::Cast<Engine::UVehicleMovementComponent>(&Ref.Resolve())};
        auto* Mesh{MeshRef ? CoreUObject::Cast<Engine::UStaticMeshComponent>(&MeshRef->Resolve()) : nullptr};

        // nil은 연결 해제이고, 스태틱 메시가 아닌 컴포넌트는 거부합니다.
        return Movement != nullptr && (!MeshRef || Mesh != nullptr) && Movement->SetWheelMesh(WheelIndex, Mesh);
    };
    Component["SetWheelSkeletalMesh"] = [](const FLuaComponentRef& Ref, sol::optional<FLuaComponentRef> MeshRef) {
        auto* Movement{CoreUObject::Cast<Engine::UVehicleMovementComponent>(&Ref.Resolve())};
        auto* Mesh{MeshRef ? CoreUObject::Cast<Engine::USkeletalMeshComponent>(&MeshRef->Resolve()) : nullptr};

        return Movement != nullptr && (!MeshRef || Mesh != nullptr) && Movement->SetWheelSkeletalMesh(Mesh);
    };
    Component["SetWheelBone"] = [](const FLuaComponentRef& Ref, Uint32 WheelIndex, sol::optional<Core::FString> BoneName) {
        auto* Movement{CoreUObject::Cast<Engine::UVehicleMovementComponent>(&Ref.Resolve())};

        return Movement != nullptr && Movement->SetWheelBone(WheelIndex, BoneName.value_or(Core::FString{}));
    };
    // 차종 교체용입니다. 바퀴 수와 서스펜션 값은 유지하고 위치·반지름·폭만 바꾸며, 값이 바뀌면 차량을 다시 등록합니다.
    Component["SetWheelGeometry"] = [](const FLuaComponentRef& Ref, const sol::table& Wheels) {
        auto* Movement{CoreUObject::Cast<Engine::UVehicleMovementComponent>(&Ref.Resolve())};
        if (Movement == nullptr || Wheels.size() != Movement->GetWheelSettings().size()) {
            return false;
        }

        auto Settings{Movement->GetWheelSettings()};
        for (Index_t Index{}; Index < Settings.size(); ++Index) {
            const auto Wheel{Wheels.get<sol::optional<sol::table>>(Index + 1)};
            if (!Wheel) {
                return false;
            }

            const auto Offset{Wheel->get<sol::optional<FVector>>("Offset")};
            const auto Radius{Wheel->get<sol::optional<float>>("Radius")};
            const auto Width{Wheel->get<sol::optional<float>>("Width")};
            if (!Offset || !Radius || !Width || !Offset->IsFinite()) {
                return false;
            }

            Settings[Index].mCenterOffset = *Offset;
            Settings[Index].mRadius = Core::FLength::FromBase(*Radius);
            Settings[Index].mWidth = Core::FLength::FromBase(*Width);
        }

        return Movement->SetWheelSettings(Settings);
    };
    // 스켈레톤을 먼저 바꿔 새 메시가 이전 스켈레톤과 짝지어진 포즈를 거치지 않게 합니다.
    Component["SetSkeletalMesh"] = [](const FLuaComponentRef& Ref, const Core::FString& MeshPath, const Core::FString& SkeletonPath) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};

        return Mesh != nullptr && Mesh->SetSkeletonPath(SkeletonPath) && Mesh->SetMeshPath(MeshPath) && Mesh->GetSkeletalMesh() != nullptr && Mesh->GetSkeleton() != nullptr;
    };
    Component["SetSkeletalCollisionEnabled"] = [](const FLuaComponentRef& Ref, bool Enabled) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        if (Mesh == nullptr) {
            return false;
        }

        Mesh->SetCollisionEnabled(Enabled);
        return true;
    };
    Component["SetStaticMeshCollisionEnabled"] = [](const FLuaComponentRef& Ref, bool Enabled) {
        auto* Mesh{CoreUObject::Cast<Engine::UStaticMeshComponent>(&Ref.Resolve())};
        if (Mesh == nullptr) {
            return false;
        }

        Mesh->SetCollisionEnabled(Enabled);
        return true;
    };
    // Targets: foot IK goals (see PlaceAnimationFoot). Rotations: { {Bone=, Yaw=, Pitch=, Roll=}, ... } applied afterwards, parents first.
    Component["SetAutomaticClothTickEnabled"] = [](const FLuaComponentRef& Ref, bool Enabled) {
        if (Engine::USkeletalMeshComponent* Mesh = CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())) {
            Mesh->SetAutomaticClothTickEnabled(Enabled);
        }
    };
    Component["TickClothing"] = [](const FLuaComponentRef& Ref, float DeltaTime) {
        if (Engine::USkeletalMeshComponent* Mesh = CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())) {
            Mesh->TickClothing(DeltaTime);
        }
    };
    Component["SampleInPlaceAnimation"] = [](const FLuaComponentRef& Ref, double Seconds, const Core::FString& MotionBone, sol::optional<sol::table> Targets, sol::optional<sol::table> Rotations) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        auto* Player{Mesh != nullptr ? CoreUObject::Cast<Engine::UAnimSingleNodeInstance>(Mesh->GetAnimInstance()) : nullptr};
        const auto* Sequence{Player != nullptr ? Player->GetAnimation() : nullptr};
        const auto* Skeleton{Mesh != nullptr ? Mesh->GetSkeleton() : nullptr};
        if (Sequence == nullptr || Skeleton == nullptr || !Sequence->IsValid() || !std::isfinite(Seconds)) {
            return false;
        }

        Core::TArray<FTransform> Pose{Skeleton->GetReferencePose()};
        Player->EvaluateSequence(*Sequence, std::max(0.0, Seconds), true, Pose);
        const Index_t Bone{Mesh->GetBoneIndex(MotionBone)};
        if (Pose.empty() || Bone >= Pose.size()) {
            return false;
        }

        // Hunter clips may carry ground travel in Cog instead of the root bone.
        const FVector Offset{Bone == 0 ? Pose.front().mLocation : Pose.front().TransformPosition(Pose[Bone].mLocation)};
        Pose.front().mLocation -= FVector{Offset.x, Offset.y, 0.0f};

        if (Targets) {
            for (Index_t Index{1}; Index <= Targets->size(); ++Index) {
                if (const auto Target{Targets->get<sol::optional<sol::table>>(Index)}) {
                    Core::TArray<FTransform> GroundPose{Skeleton->GetReferencePose()};
                    const double GroundTime{Target->get_or("GroundTime", 0.0)};
                    Player->EvaluateSequence(*Sequence, std::isfinite(GroundTime) ? std::max(0.0, GroundTime) : 0.0, false, GroundPose);
                    PlaceAnimationFoot(*Mesh, *Target, GroundPose, Pose);
                }
            }
        }
        if (Rotations) {
            for (Index_t Index{1}; Index <= Rotations->size(); ++Index) {
                if (const auto Entry{Rotations->get<sol::optional<sol::table>>(Index)}) {
                    RotateAnimationBone(*Mesh, *Entry, Pose);
                }
            }
        }

        Core::TArray<FMatrix> Matrices{};
        Matrices.reserve(Pose.size());
        for (const FTransform& BoneTransform : Pose) {
            Matrices.push_back(BoneTransform.ToMatrix());
        }
        return Mesh->SetAnimatedLocalPose(std::move(Matrices));
    };
    Component["GetFogInscatteringColor"] = [](const FLuaComponentRef& Ref) -> std::tuple<sol::optional<float>, sol::optional<float>, sol::optional<float>> {
        const auto* Fog{CoreUObject::Cast<Engine::UHeightFogComponent>(&Ref.Resolve())};
        if (Fog == nullptr) {
            return {sol::nullopt, sol::nullopt, sol::nullopt};
        }
        const FVector4& Color{Fog->GetFogInscatteringColor()};
        return {Color.x, Color.y, Color.z};
    };
    Component["SetFogInscatteringColor"] = [](const FLuaComponentRef& Ref, float Red, float Green, float Blue) {
        auto* Fog{CoreUObject::Cast<Engine::UHeightFogComponent>(&Ref.Resolve())};
        return Fog != nullptr && std::isfinite(Red) && std::isfinite(Green) && std::isfinite(Blue) && Fog->SetFogInscatteringColor(FVector4{Red, Green, Blue, 1.0f});
    };
    Component["GetBoneWorldLocation"] = [](const FLuaComponentRef& Ref, const Core::FString& BoneName) -> sol::optional<FVector> {
        const auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        FTransform Transform{};
        if (Mesh != nullptr && Mesh->GetBoneWorldTransform(Mesh->GetBoneIndex(BoneName), Transform)) {
            return Transform.mLocation;
        }
        return sol::nullopt;
    };
    // Hunter 대역 메시의 기본 자세 태도·칼집 변환. 컷씬 스크립트가 소품 액터를 손과 등에 붙일 때 사용
    Component["GetHunterStanceProps"] = [](const FLuaComponentRef& Ref) -> std::tuple<sol::optional<FTransform>, sol::optional<FTransform>> {
        const auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        FTransform Sword{}, Saya{};
        if (Mesh != nullptr && Engine::FHunterPose::StanceProps(*Mesh, Sword, Saya)) {
            return {Sword, Saya};
        }
        return {sol::nullopt, sol::nullopt};
    };
    Component["GetDriveState"] = [](const FLuaComponentRef& Ref) {
        const auto* Movement{CoreUObject::Cast<Engine::UVehicleMovementComponent>(&Ref.Resolve())};
        return Movement != nullptr ? std::tuple{Movement->GetCurrentGear(), Movement->GetForwardSpeed().GetBase()} : std::tuple{Int32{}, 0.0f};
    };
    Component["SetText"] = [](const FLuaComponentRef& Ref, const Core::FString& Text) {
        auto* Billboard{CoreUObject::Cast<Engine::UBillboardTextComponent>(&Ref.Resolve())};
        return Billboard != nullptr && Billboard->SetText(Text);
    };
    Component["SetVehicleDrivable"] = [](const FLuaComponentRef& Ref, bool Drivable) {
        const auto* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(&Ref.Resolve())};
        auto* Body{Primitive != nullptr ? Primitive->GetBodyInstance().GetPxRigidActor() : nullptr};
        const auto Count{Body != nullptr ? Body->getNbShapes() : 0u};

        for (physx::PxU32 Index{}; Index < Count; ++Index) {
            physx::PxShape* Shape{};
            if (Body->getShapes(&Shape, 1, Index) == 1) {
                PhysicsRuntime::FVehicleManager::SetDrivableSurface(*Shape, Drivable);
            }
        }

        return Count != 0;
    };
    Component["SetPhysicsVelocity"] = [](const FLuaComponentRef& Ref, const FVector& Linear, const FVector& Angular) {
        auto* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(&Ref.Resolve())};
        return Primitive != nullptr && Linear.IsFinite() && Angular.IsFinite() &&
               Primitive->SetPhysicsLinearVelocity(Linear) && Primitive->SetPhysicsAngularVelocity(Angular);
    };
    Component["GetPhysicsVelocity"] = [](const FLuaComponentRef& Ref) -> std::tuple<sol::optional<FVector>, sol::optional<FVector>> {
        const auto* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(&Ref.Resolve())};
        if (Primitive == nullptr || !Primitive->IsSimulatingPhysics()) {
            return {};
        }

        return {Primitive->GetPhysicsLinearVelocity(), Primitive->GetPhysicsAngularVelocity()};
    };
    Component["GetWorldBounds"] = [](const FLuaComponentRef& Ref) -> std::tuple<sol::optional<FVector>, sol::optional<FVector>> {
        const auto* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(&Ref.Resolve())};
        if (Primitive == nullptr) {
            return {};
        }

        const FBox Bounds{Primitive->GetWorldBounds()};
        return {Bounds.mMinimum, Bounds.mMaximum};
    };
    Component["SetPhysicsFriction"] = [](const FLuaComponentRef& Ref, float StaticFriction, float DynamicFriction) {
        auto& Target{Ref.Resolve()};
        auto* Shape{GetSinglePhysicsShape(CoreUObject::Cast<Engine::UPrimitiveComponent>(&Target))};
        auto* World{Target.GetWorld()};
        auto* Runtime{World != nullptr ? World->GetPhysicsRuntime() : nullptr};
        auto* Physics{Runtime != nullptr ? Runtime->GetPhysics() : nullptr};
        if (Shape == nullptr || Physics == nullptr || !std::isfinite(StaticFriction) || !std::isfinite(DynamicFriction) || DynamicFriction < 0.0f || StaticFriction < DynamicFriction) {
            return false;
        }

        auto* Material{Physics->createMaterial(StaticFriction, DynamicFriction, 0.0f)};
        if (Material == nullptr) {
            return false;
        }

        Material->setFrictionCombineMode(physx::PxCombineMode::eMIN);
        Shape->setMaterials(&Material, 1);
        Material->release();
        return true;
    };
    Component["AddForce"] = [](const FLuaComponentRef& Ref, const FVector& Force) {
        auto* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(&Ref.Resolve())};
        return Primitive != nullptr && Primitive->IsSimulatingPhysics() && Force.IsFinite() && Primitive->AddForce(Force);
    };
    Component["SetSimulatePhysics"] = [](const FLuaComponentRef& Ref, bool Simulate) {
        auto* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(&Ref.Resolve())};
        if (Primitive == nullptr) {
            return false;
        }

        Primitive->SetSimulatePhysics(Simulate);
        return true;
    };
    Component["SetBodySimulatePhysics"] = [](const FLuaComponentRef& Ref, const Core::FString& BoneName, bool Simulate) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->SetBodySimulatePhysics(BoneName, Simulate);
    };
    Component["SetAllBodiesBelowSimulatePhysics"] = [](const FLuaComponentRef& Ref, const Core::FString& BoneName, bool Simulate, sol::optional<bool> IncludeSelf) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->SetAllBodiesBelowSimulatePhysics(BoneName, Simulate, IncludeSelf.value_or(true));
    };
    Component["IsBodySimulatingPhysics"] = [](const FLuaComponentRef& Ref, const Core::FString& BoneName) {
        const auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->IsBodySimulatingPhysics(BoneName);
    };
    Component["SetBodyPhysicsBlendWeight"] = [](const FLuaComponentRef& Ref, const Core::FString& BoneName, float Weight) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->SetBodyPhysicsBlendWeight(BoneName, Weight);
    };
    Component["SetAllBodiesBelowPhysicsBlendWeight"] = [](const FLuaComponentRef& Ref, const Core::FString& BoneName, float Weight, sol::optional<bool> IncludeSelf) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->SetAllBodiesBelowPhysicsBlendWeight(BoneName, Weight, IncludeSelf.value_or(true));
    };
    Component["AddImpulseToBody"] = [](const FLuaComponentRef& Ref, const Core::FString& BoneName, const FVector& Impulse, sol::optional<bool> VelocityChange) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->AddImpulseToBody(BoneName, Impulse, VelocityChange.value_or(false));
    };
    Component["AddImpulseAtLocationToBody"] = [](const FLuaComponentRef& Ref, const Core::FString& BoneName, const FVector& Impulse, const FVector& Location) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->AddImpulseAtLocationToBody(BoneName, Impulse, Location);
    };
    Component["SetHiddenInGame"] = [](const FLuaComponentRef& Ref, bool Hidden) {
        auto* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(&Ref.Resolve())};
        if (Primitive == nullptr) {
            return false;
        }

        Primitive->SetHiddenInGame(Hidden);
        return true;
    };
    // 이 컴포넌트의 스케일만 바꿉니다. Actor:SetActorTransform과 달리 다른 컴포넌트에 비율을 전파하지 않으며,
    // 물리 바디가 있으면 새 크기로 다시 만듭니다(차량이면 바디 재생성 이벤트로 다시 등록됩니다).
    Component["SetComponentScale"] = [](const FLuaComponentRef& Ref, const FVector& Scale) {
        auto* Scene{CoreUObject::Cast<Engine::USceneComponent>(&Ref.Resolve())};
        if (Scene == nullptr || !Scale.IsFinite() || Scale.x <= 0.0f || Scale.y <= 0.0f || Scale.z <= 0.0f) {
            return false;
        }

        FTransform Transform{Scene->GetTransform()};
        Transform.mScale = Scale;
        return Scene->SetTransform(Transform);
    };
    Lua["SkeletalMeshComponent"] = Lua.get<sol::table>("Component");
    Lua["CameraComponent"] = Lua.get<sol::table>("Component");

    auto Actor{Lua.new_usertype<FActorRef>("Actor", sol::no_constructor)};
    RegisterGASBindings(Lua, Actor);
    Lua.new_usertype<Engine::FHunterView>("HunterHUDState", sol::no_constructor,
        "Hammer", &Engine::FHunterView::Hammer,
        "ChargeStage", &Engine::FHunterView::ChargeStage,
        "ChargeQueued", &Engine::FHunterView::ChargeQueued,
        "Whirlwind", &Engine::FHunterView::Whirlwind,
        "QuickSheath", &Engine::FHunterView::QuickSheath,
        "WireSeconds", &Engine::FHunterView::WireSeconds,
        "WireDuration", &Engine::FHunterView::WireDuration,
        "CanForesight", &Engine::FHunterView::CanForesight,
        "CanSheathe", &Engine::FHunterView::CanSheathe,
        "DrawReady", &Engine::FHunterView::DrawReady,
        "CanHelmBreaker", &Engine::FHunterView::CanHelmBreaker,
        "ForesightHasGuard", &Engine::FHunterView::ForesightHasGuard,
        "HasSpiritSlashResource", &Engine::FHunterView::HasSpiritSlashResource,
        "CanChainMovingAttack", &Engine::FHunterView::CanChainMovingAttack,
        "CanChainSlam", &Engine::FHunterView::CanChainSlam,
        "HasEvadeStamina", &Engine::FHunterView::HasEvadeStamina,
        "ColorSeconds", &Engine::FHunterView::ColorSeconds,
        "ColorDuration", &Engine::FHunterView::ColorDuration,
        "CanWire", &Engine::FHunterView::CanWire);
    Actor["GetHunterHUDState"] = [](const FActorRef& Ref) -> sol::optional<Engine::FHunterView> {
        const auto* Player{CoreUObject::Cast<Engine::ATestCharacter>(&Ref.Resolve())};
        const auto* Stance{Player != nullptr ? Player->Stance() : nullptr};
        if (Stance != nullptr && Stance->Ready()) {
            return Stance->View();
        }
        return sol::nullopt;
    };
    Actor["IsValid"] = [](const FActorRef& Ref) {
        const auto* Target{Ref.mActor.Get()};
        return Target != nullptr && !Target->IsPendingDestroy();
    };
    Actor["GetName"] = [](const FActorRef& Ref) {
        return Ref.Resolve().GetName();
    };
    Actor["UUID"] = sol::property([](const FActorRef& Ref) {
        return Ref.mActor.GetGuid().ToString();
    });
    Actor["GetTickGroup"] = [](const FActorRef& Ref) {
        return Ref.Resolve().GetTickGroup();
    };
    Actor["SetTickGroup"] = [](const FActorRef& Ref, Engine::ETickingGroup Group) {
        return Ref.Resolve().SetTickGroup(Group);
    };
    // 전투 시작 시점은 레벨 스크립트, 타깃 확인과 트리 소유권은 적 캐릭터가 담당
    Actor["StartCombat"] = [](const FActorRef& Ref) {
        auto* Enemy = CoreUObject::Cast<Engine::AEnemyCharacter>(&Ref.Resolve());
        return Enemy != nullptr && Enemy->StartCombat();
    };
    Actor["GetActorTransform"] =[](const FActorRef& Ref) {
        return Ref.Resolve().GetActorTransform();
    };
    Actor["SetActorTransform"] = [](const FActorRef& Ref, const FTransform& Value) {
        return Ref.Resolve().SetActorTransform(Value);
    };
    Actor["GetActorLocation"] = [](const FActorRef& Ref) {
        return Ref.Resolve().GetActorLocation();
    };
    Actor["SetActorLocation"] = [](const FActorRef& Ref, const FVector& NewLocation, sol::optional<bool> Sweep) {
        if (!NewLocation.IsFinite()) {
            throw sol::error{"Invalid actor location"};
        }

        Engine::FHitResult Hit{};
        const bool Moved{Ref.Resolve().SetActorLocation(NewLocation, Sweep.value_or(false), &Hit)};

        return std::make_tuple(Moved, Hit);
    };
    Actor["AddActorWorldOffset"] = [](const FActorRef& Ref, const FVector& DeltaLocation, sol::optional<bool> Sweep) {
        if (!DeltaLocation.IsFinite()) {
            throw sol::error{"Invalid actor offset"};
        }

        Engine::FHitResult Hit{};
        const bool Moved{Ref.Resolve().AddActorWorldOffset(DeltaLocation, Sweep.value_or(false), &Hit)};

        return std::make_tuple(Moved, Hit);
    };
    Actor["GetComponentByClass"] = [](const FActorRef& Ref, const Core::FString& ClassName) -> sol::optional<FLuaComponentRef> {
        const auto* Class{CoreUObject::FReflectionRegistry::FindClass(ClassName)};
        if (Class == nullptr || !Class->IsChildOf(Engine::UActorComponent::StaticClass())) {
            throw sol::error{"Invalid component class: " + ClassName};
        }
        if (auto* Found{FindComponent(Ref.Resolve(), Class)}) {
            return FLuaComponentRef{Found};
        }
        return sol::nullopt;
    };
    Actor["GetComponentByName"] = [](const FActorRef& Ref, const Core::FString& Name) -> sol::optional<FLuaComponentRef> {
        for (const auto& Component : Ref.Resolve().GetComponents()) {
            if (Component->GetName() == Name) {
                return FLuaComponentRef{Component.get()};
            }
        }
        return sol::nullopt;
    };
    Actor["GetSkeletalMeshComponent"] =[](const FActorRef& Ref) -> sol::optional<FLuaComponentRef> {
        if (auto* Found{FindComponent(Ref.Resolve(), Engine::USkeletalMeshComponent::StaticClass())}) {
            return FLuaComponentRef{Found};
        }
        return sol::nullopt;
    };
    Actor["GetCameraComponent"] = [](const FActorRef& Ref) -> sol::optional<FLuaComponentRef> {
        if (auto* Found{FindComponent(Ref.Resolve(), Engine::UCameraComponent::StaticClass())}) {
            return FLuaComponentRef{Found};
        }
        return sol::nullopt;
    };
    Actor["Location"] = sol::property([](const FActorRef& Ref) {
        return Ref.Resolve().GetActorTransform().mLocation;
    }, [](const FActorRef& Ref, const FVector& Value) {
        auto& Target{Ref.Resolve()};
        auto Pose{Target.GetActorTransform()};
        Pose.mLocation = Value;
        if (!Target.SetActorTransform(Pose)) {
            throw sol::error{"Invalid actor transform"};
        }
    });
    Actor["Velocity"] = sol::property([](const FActorRef& Ref) {
        return ResolveMovement(Ref.Resolve()).GetVelocity();
    }, [](const FActorRef& Ref, const FVector& Value) {
        if (!ResolveMovement(Ref.Resolve()).SetVelocity(Value)) {
            throw sol::error{"Invalid movement velocity"};
        }
    });
    Actor["StopMovement"] = [](const FActorRef& Ref) {
        ResolveMovement(Ref.Resolve()).StopMovement();
    };
    Actor["PrintLocation"] = [](const FActorRef& Ref) {
        const auto& Target{Ref.Resolve()};
        const auto Location{Target.GetActorTransform().mLocation};
        std::clog << Target.GetName() << " Location " << Location.x << ' ' << Location.y << ' ' << Location.z << '\n';
    };

    auto World{Lua.create_named_table("World")};
    World["FindActor"] = [this](const Core::FString& Name) -> sol::optional<FActorRef> {
        if (auto* Found{mWorld.FindActor(Name)}) {
            return FActorRef{CoreUObject::MakeObjectRef(Found)};
        }
        return sol::nullopt;
    };
    World["SpawnStaticMesh"] = [this](const Core::FString& Name, const Core::FString& MeshPath, const FTransform& Transform, sol::optional<bool> CollisionEnabled) -> sol::optional<FActorRef> {
        if (MeshPath.empty() || mWorld.GetAssets() == nullptr) {
            return sol::nullopt;
        }

        auto* MeshActor{CoreUObject::Cast<Engine::AStaticMeshActor>(mWorld.SpawnActor(Engine::AStaticMeshActor::StaticClass()))};
        if (MeshActor == nullptr) {
            return sol::nullopt;
        }

        const auto Handle{CoreUObject::MakeObjectRef<Engine::AActor>(MeshActor)};
        auto* Mesh{MeshActor->GetStaticMeshComponent()};
        Mesh->SetCollisionEnabled(CollisionEnabled.value_or(false));
        if (!MeshActor->SetName(Name) || !MeshActor->SetActorTransform(Transform) || !Mesh->SetMeshPath(MeshPath)) {
            mWorld.DestroyActor(Handle);
            return sol::nullopt;
        }

        return FActorRef{Handle};
    };
    World["DestroyActor"] = [this](const FActorRef& Ref) {
        return mWorld.DestroyActor(Ref.mActor);
    };
    // 점프나 경사면의 목표 위치를 각 게임의 수직 탐색 범위로 투영. 보행면을 찾지 못하면 Lua에 nil 반환
    World["ProjectPointToNavigation"] = [this](const FVector& Point, float VerticalHalfExtent) -> sol::optional<FVector> {
        const auto* Navigation{mWorld.GetSubsystem<Engine::UNavigationSystem>()};
        FVector Projected{};
        if (Navigation != nullptr && Navigation->ProjectPointToNavigation(Point, VerticalHalfExtent, Projected)) {
            return Projected;
        }
        return sol::nullopt;
    };
    World["FindReachableNavigationPoint"] = [this](const FVector& Start, const FVector& Goal) -> sol::optional<FVector> {
        const auto* Navigation{mWorld.GetSubsystem<Engine::UNavigationSystem>()};
        if (Navigation == nullptr) {
            return sol::nullopt;
        }

        const Engine::FNavigationPath Path{Navigation->FindPath(Start, Goal)};
        if (Path.mStatus != Engine::ENavigationPathStatus::Complete || Path.mPoints.empty()) {
            return sol::nullopt;
        }

        return Path.mPoints.back();
    };
    World["Raycast"] = [this](const FVector& Origin, const FVector& Direction, const sol::optional<FActorRef>& Ignored) {
        return mWorld.Raycast(Origin, Direction, Ignored ? &Ignored->Resolve() : nullptr);
    };
    World["SetActiveCamera"] = [this](const FActorRef& Ref) {
        auto* Camera{static_cast<Engine::UCameraComponent*>(FindComponent(Ref.Resolve(), Engine::UCameraComponent::StaticClass()))};
        return Camera != nullptr && mWorld.SetActiveCamera(Camera);
    };
	World["OpenScene"] = [this](const Core::FString& ScenePath) {
		return mWorld.OpenScene(ScenePath);
	};
	World["EndPlay"] = [this]() {
		mWorld.EndPlay();
	};
	World["RequestLevelTransition"] = [this](const Core::FString& TargetScenePath, sol::optional<Core::FString> TargetTag) {
		return mWorld.RequestLevelTransition(TargetScenePath, TargetTag.value_or(Core::FString{}));
	};
	// Lua에서 요청해도 C++ HUD 버튼과 동일한 시작 맵 선택·중복 접수 규칙 적용
	World["RequestNewRun"] = [this]() {
		return mWorld.RequestNewRun();
	};
	// 현재 월드와 세션을 공유하는 게임 인스턴스에서 마지막 로더 오류를 반복 조회
	World["GetLastLevelTransitionError"] = [this]() -> sol::optional<Core::FString> {
		const Engine::UGameInstance* GameInstance{mWorld.GetGameInstance()};
		if (GameInstance == nullptr || GameInstance->GetLastLevelTransitionError().empty()) {
			return sol::nullopt;
		}
		return GameInstance->GetLastLevelTransitionError();
	};
	World["RequestLevelTransitionWithLoadingScreen"] = [this](const Core::FString& TargetScenePath, sol::optional<Core::FString> TargetTag, sol::optional<Core::FString> WidgetAssetPath) {
		Engine::FLevelTransitionRequest Request{};
		Request.mMode = Engine::ELevelTransitionMode::LoadingScreen;
		Request.mTargetScenePath = TargetScenePath;
		Request.mTargetPlayerStartTag = TargetTag.value_or(Core::FString{});
		Request.mLoadingWidgetAssetPath = WidgetAssetPath.value_or(Core::FString{});

		return mWorld.RequestLevelTransitionWithConfig(Request);
	};
	World["GetGameMode"] = [this]() -> sol::optional<FActorRef> {
		if (Engine::AGameMode* Mode{mWorld.GetAuthGameMode()}) {
			return FActorRef{CoreUObject::MakeObjectRef(Mode)};
		}

		return sol::nullopt;
	};
	World["NotifyFieldNewGameReady"] = [this]() {
		auto* Mode = CoreUObject::Cast<Engine::AFieldGameMode>(mWorld.GetAuthGameMode());
		return Mode != nullptr && Mode->NotifyNewGameReady();
	};
	World["CaptureBossDoorCamera"] = [this]() {
		if (auto* Mode = CoreUObject::Cast<Engine::AFieldGameMode>(mWorld.GetAuthGameMode())) {
			Mode->CaptureBossDoorCamera();
		}
	};
	World["TryRespawnPlayer"] = [this]() {
		auto* Mode = CoreUObject::Cast<Engine::AFieldGameMode>(mWorld.GetAuthGameMode());
		return Mode != nullptr && Mode->TryRespawnPlayer();
	};
	World["NotifyBossArenaEntered"] = [this]() {
		auto* Mode = CoreUObject::Cast<Engine::ABossArenaGameMode>(mWorld.GetAuthGameMode());
		return Mode != nullptr && Mode->NotifyArenaEntered();
	};
	World["GetProjectPhase"] = [this]() -> sol::optional<Core::FString> {
		const auto* Mode = CoreUObject::Cast<Engine::AProjectGameModeBase>(mWorld.GetAuthGameMode());
		if (!Mode) {
			return sol::nullopt;
		}
		return Core::FString{Mode->GetPhaseName()};
	};

    // Enter를 누른 프레임에 재생 중인 시퀀스를 멈춤. 게임 모드는 시퀀스가 멈추면 다음 단계로 넘어감
    const auto SkipSequence = [this](const Core::FString& ActorName) {
        if (!mFrameInput.WasPressed(Core::EKey::Enter, Core::EInputRoute::Application)) {
            return false;
        }
        Engine::ALevelSequenceActor* Sequence = CoreUObject::Cast<Engine::ALevelSequenceActor>(mWorld.FindActor(ActorName));
        if (Sequence == nullptr || Sequence->GetPlayer().GetState() != Engine::ESequencePlayState::Playing) {
            return false;
        }
        Sequence->GetPlayer().Stop();
        return true;
    };
    World["SkipBossIntro"] = [SkipSequence]() { return SkipSequence("BossIntro"); };
    World["SkipSequence"] = SkipSequence;
    World["GetSequencePlaybackTime"] = [this](const Core::FString& ActorName) -> sol::optional<double> {
        auto* Sequence = CoreUObject::Cast<Engine::ALevelSequenceActor>(mWorld.FindActor(ActorName));
        if (Sequence == nullptr || Sequence->GetPlayer().GetState() != Engine::ESequencePlayState::Playing) {
            return sol::nullopt;
        }
        return Sequence->GetPlayer().GetTick() / Asset::ULevelSequence::TicksPerSecond;
    };
	World["GetPlayerController"] = [this]() -> sol::optional<FActorRef> {
		if (Engine::APlayerController* Controller{mWorld.GetFirstPlayerController()}) {
			return FActorRef{CoreUObject::MakeObjectRef(Controller)};
		}

		return sol::nullopt;
	};
	World["GetPlayerPawn"] = [this]() -> sol::optional<FActorRef> {
		// 맵 전환이나 재빙의 이후에도 현재 조종 대상을 얻기 위해 호출 시점의 월드에서 컨트롤러 조회
		const Engine::APlayerController* Controller{mWorld.GetFirstPlayerController()};
		if (Controller == nullptr) {
			return sol::nullopt;
		}

		// 미빙의 및 파괴 대기 상태의 판정은 GetPawn()에 위임하고, 유효한 Pawn만 Lua 액터 참조로 전달
		if (Engine::APawn* Pawn{Controller->GetPawn()}) {
			return FActorRef{CoreUObject::MakeObjectRef(Pawn)};
		}
		return sol::nullopt;
	};
	World["GetHUD"] = [this]() -> sol::optional<FActorRef> {
		if (Engine::AHUD* Hud{mWorld.GetHUD()}) {
			return FActorRef{CoreUObject::MakeObjectRef(Hud)};
		}

		return sol::nullopt;
	};
	// 인게임 HUD 위젯 에셋 제어. 경로는 Content 기준 위젯 에셋, 이름은 위젯 에디터의 노드 이름입니다.
	// 예: UI.Show("UI/QuarterViewHUD.masset", 10); UI.SetPercent("UI/QuarterViewHUD.masset", "HPBar", 0.8)
	auto UI{Lua.create_named_table("UI")};
	UI["SetMenuInputEnabled"] = [this](bool Enabled) {
		Engine::APlayerController* Controller{mWorld.GetFirstPlayerController()};
		if (Controller == nullptr) {
			return false;
		}
		Controller->SetInputMode(Enabled ? Engine::EPlayerInputMode::UIOnly : Engine::EPlayerInputMode::GameOnly);
		return true;
	};
	UI["Show"] = [this](const Core::FString& AssetPath, sol::optional<Int32> ZOrder) {
		Engine::AHUD* Hud{mWorld.EnsureHUD()};

		if (Hud == nullptr) {
			std::clog << "[Lua] UI.Show: cannot create a HUD actor\n";

			return false;
		}

		if (Hud->ShowWidgetAsset(AssetPath, ZOrder.value_or(0)) == nullptr) {
			std::clog << "[Lua] UI.Show: cannot load widget asset " << AssetPath << '\n';

			return false;
		}

		return true;
	};
	// HUD 기준 해상도 높이 (0이면 픽셀 그대로). 900이면 1600x900 기준 레이아웃을 창 높이에 맞춰 확대/축소
	UI["SetCinematicOverlay"] = [this](float AspectRatio, float FadeOpacity) {
		if (Engine::AHUD* Hud{mWorld.EnsureHUD()}) {
			Hud->SetCinematicOverlay(AspectRatio, FadeOpacity);
		}
	};
	UI["SetCinematicSubtitle"] = [this](const Core::FString& Text, sol::optional<float> Opacity) {
		if (Engine::AHUD* Hud{mWorld.EnsureHUD()}) {
			Hud->SetCinematicSubtitle(Text, Opacity.value_or(1.0f));
		}
	};
	UI["SetDesignHeight"] = [this](float Height) {
		Engine::AHUD* Hud{mWorld.EnsureHUD()};

		return Hud != nullptr && Hud->SetDesignHeight(Height);
	};
	UI["Hide"] = [this](const Core::FString& AssetPath) {
		Engine::AHUD* Hud{mWorld.GetHUD()};

		return Hud != nullptr && Hud->HideWidgetAsset(AssetPath);
	};
	UI["Remove"] = [this](const Core::FString& AssetPath) {
		Engine::AHUD* Hud{mWorld.GetHUD()};

		return Hud != nullptr && Hud->RemoveWidgetAsset(AssetPath);
	};
	UI["IsShown"] = [this](const Core::FString& AssetPath) {
		const Engine::AHUD* Hud{mWorld.GetHUD()};
		const Engine::UUserWidget* Widget{Hud != nullptr ? Hud->FindWidgetByAsset(AssetPath) : nullptr};

		return Widget != nullptr && Widget->IsRendered();
	};
	UI["SetText"] = [this](const Core::FString& AssetPath, const Core::FString& Name, const Core::FString& Text) {
		const Engine::AHUD* Hud{mWorld.GetHUD()};
		Engine::UWidget* Widget{Hud != nullptr ? Hud->FindWidget(AssetPath, Name) : nullptr};

		// 버튼 노드는 자동 생성된 라벨 텍스트를 대신 갱신
		if (const Engine::UButton* Button{CoreUObject::Cast<Engine::UButton>(Widget)}) {
			Widget = Button->GetContent();
		}

		Engine::UTextBlock* TextBlock{CoreUObject::Cast<Engine::UTextBlock>(Widget)};

		return TextBlock != nullptr && TextBlock->SetText(Text);
	};
	UI["SetPercent"] = [this](const Core::FString& AssetPath, const Core::FString& Name, float Percent, sol::optional<bool> Immediate) {
		const Engine::AHUD* Hud{mWorld.GetHUD()};
		Engine::UProgressBar* Bar{CoreUObject::Cast<Engine::UProgressBar>(Hud != nullptr ? Hud->FindWidget(AssetPath, Name) : nullptr)};

		if (Bar == nullptr) {
			return false;
		}

		return Immediate.value_or(false) ? Bar->SetPercentImmediate(Percent) : Bar->SetTargetPercent(Percent);
	};
	UI["SetVisible"] = [this](const Core::FString& AssetPath, const Core::FString& Name, bool Visible) {
		const Engine::AHUD* Hud{mWorld.GetHUD()};
		Engine::UWidget* Widget{Hud != nullptr ? Hud->FindWidget(AssetPath, Name) : nullptr};

		return Widget != nullptr && Widget->SetVisibility(Visible ? Engine::ESlateVisibility::Visible : Engine::ESlateVisibility::Collapsed);
	};
	UI["SetOpacity"] = [this](const Core::FString& AssetPath, const Core::FString& Name, float Opacity) {
		const Engine::AHUD* Hud{mWorld.GetHUD()};
		Engine::UWidget* Widget{Hud != nullptr ? Hud->FindWidget(AssetPath, Name) : nullptr};

		return Widget != nullptr && Widget->SetRenderOpacity(Opacity);
	};
	UI["SetImageTexture"] = [this](const Core::FString& AssetPath, const Core::FString& Name, const Core::FString& TexturePath) {
		const Engine::AHUD* Hud{mWorld.GetHUD()};
		Engine::UImage* Image{CoreUObject::Cast<Engine::UImage>(Hud != nullptr ? Hud->FindWidget(AssetPath, Name) : nullptr)};
		auto* Assets{mWorld.GetAssets()};
		if (Image == nullptr || Assets == nullptr) {
			return false;
		}
		Core::FString Error{};
		Asset::UTexture2D* Texture{Assets->LoadTexture(Core::FilePath::FromUtf8(TexturePath), Error)};
		if (Texture == nullptr) {
			return false;
		}
		Image->SetTexture(Texture);
		return true;
	};
	// 앵커 기준 왼쪽/위 오프셋만 옮깁니다. 크기는 유지 (미니맵 마커 등)
	UI["SetPosition"] = [this](const Core::FString& AssetPath, const Core::FString& Name, float Left, float Top) {
		const Engine::AHUD* Hud{mWorld.GetHUD()};
		Engine::UWidget* Widget{Hud != nullptr ? Hud->FindWidget(AssetPath, Name) : nullptr};

		if (Widget == nullptr) {
			return false;
		}

		const Engine::FWidgetAnchorData& Anchor{Widget->GetAnchorData()};
		Widget->SetOffsets(Left, Top, Anchor.mOffsetRight, Anchor.mOffsetBottom);

		return true;
	};
	// 앵커 한 점 기준 노드의 너비/높이를 바꿉니다. 위치는 유지 (키 아이콘처럼 그림 비율이 다른 경우)
	// 월드 위치를 HUD 기준 좌표(왼쪽 위 원점)로 변환. 화면 뒤쪽이면 nil. 예: local X, Y = UI.ProjectWorld(Actor:GetActorLocation())
	UI["ProjectWorld"] = [this](const FVector& Location) -> std::tuple<sol::optional<float>, sol::optional<float>> {
		const Engine::AHUD* Hud{mWorld.GetHUD()};
		FVector2 Position{};
		if (Hud == nullptr || !Hud->ProjectWorldToHUD(Location, Position)) {
			return {sol::nullopt, sol::nullopt};
		}
		return {Position.x, Position.y};
	};
	UI["SetSize"] = [this](const Core::FString& AssetPath, const Core::FString& Name, float Width, float Height) {
		const Engine::AHUD* Hud{mWorld.GetHUD()};
		Engine::UWidget* Widget{Hud != nullptr ? Hud->FindWidget(AssetPath, Name) : nullptr};

		if (Widget == nullptr || !std::isfinite(Width) || !std::isfinite(Height) || Width < 0.0f || Height < 0.0f) {
			return false;
		}

		const Engine::FWidgetAnchorData& Anchor{Widget->GetAnchorData()};
		Widget->SetOffsets(Anchor.mOffsetLeft, Anchor.mOffsetTop, Width, Height);

		return true;
	};
	// Image/TextBlock은 색, ProgressBar는 채움 색, Button은 기본 색을 바꿉니다.
	UI["SetColor"] = [this](const Core::FString& AssetPath, const Core::FString& Name, float R, float G, float B, sol::optional<float> A) {
		const Engine::AHUD* Hud{mWorld.GetHUD()};
		Engine::UWidget* Widget{Hud != nullptr ? Hud->FindWidget(AssetPath, Name) : nullptr};
		const FVector4 Color{R, G, B, A.value_or(1.0f)};

		if (Engine::UImage* Image{CoreUObject::Cast<Engine::UImage>(Widget)}) {
			return Image->SetColorAndOpacity(Color);
		}

		if (Engine::UTextBlock* Text{CoreUObject::Cast<Engine::UTextBlock>(Widget)}) {
			return Text->SetColorAndOpacity(Color);
		}

		if (Engine::UProgressBar* Bar{CoreUObject::Cast<Engine::UProgressBar>(Widget)}) {
			return Bar->SetFillColor(Color);
		}

		if (Engine::UButton* Button{CoreUObject::Cast<Engine::UButton>(Widget)}) {
			Button->SetNormalColor(Color);

			return true;
		}

		if (Engine::UListBox* List{CoreUObject::Cast<Engine::UListBox>(Widget)}) {
			return List->SetItemColor(Color);
		}

		return false;
	};
	// 목록(ListBox) 노드. Lua 쪽 인덱스는 1부터입니다.
	// 예: UI.ListNext("UI/TitleMenu.masset", "MainMenu") → 새 선택 인덱스, UI.ListConfirm(...) → 확정한 인덱스와 글자
	auto FindList{[this](const Core::FString& AssetPath, const Core::FString& Name) -> Engine::UListBox* {
		const Engine::AHUD* Hud{mWorld.GetHUD()};

		return CoreUObject::Cast<Engine::UListBox>(Hud != nullptr ? Hud->FindWidget(AssetPath, Name) : nullptr);
	}};
	auto SelectedOf{[](const Engine::UListBox* List) -> sol::optional<Int32> {
		if (List == nullptr || List->GetSelectedIndex() < 0) {
			return sol::nullopt;
		}

		return List->GetSelectedIndex() + 1;
	}};
	UI["ListSetItems"] = [FindList](const Core::FString& AssetPath, const Core::FString& Name, sol::table Items) {
		Engine::UListBox* List{FindList(AssetPath, Name)};

		if (List == nullptr) {
			return false;
		}

		Core::TArray<Core::FString> Values{};

		for (std::size_t Index = 1u; Index <= Items.size(); ++Index) {
			const sol::optional<Core::FString> Item{Items.get<sol::optional<Core::FString>>(Index)};
			Values.push_back(Item.value_or(Core::FString{}));
		}

		List->SetItems(Values);

		return true;
	};
	UI["ListSetItem"] = [FindList](const Core::FString& AssetPath, const Core::FString& Name, Int32 Index, const Core::FString& Text) {
		Engine::UListBox* List{FindList(AssetPath, Name)};

		return List != nullptr && List->SetItem(Index - 1, Text);
	};
	UI["ListGetCount"] = [FindList](const Core::FString& AssetPath, const Core::FString& Name) {
		const Engine::UListBox* List{FindList(AssetPath, Name)};

		return List != nullptr ? List->GetItemCount() : 0;
	};
	UI["ListGetSelected"] = [FindList, SelectedOf](const Core::FString& AssetPath, const Core::FString& Name) {
		return SelectedOf(FindList(AssetPath, Name));
	};
	UI["ListGetSelectedText"] = [FindList](const Core::FString& AssetPath, const Core::FString& Name) -> sol::optional<Core::FString> {
		const Engine::UListBox* List{FindList(AssetPath, Name)};
		const Core::FString* Item{List != nullptr ? List->GetItem(List->GetSelectedIndex()) : nullptr};

		return Item != nullptr ? sol::optional<Core::FString>{*Item} : sol::nullopt;
	};
	UI["ListSelect"] = [FindList](const Core::FString& AssetPath, const Core::FString& Name, Int32 Index) {
		Engine::UListBox* List{FindList(AssetPath, Name)};

		return List != nullptr && List->SetSelectedIndex(Index - 1);
	};
	UI["ListNext"] = [FindList, SelectedOf](const Core::FString& AssetPath, const Core::FString& Name) {
		Engine::UListBox* List{FindList(AssetPath, Name)};

		if (List != nullptr) {
			List->SelectNext();
		}

		return SelectedOf(List);
	};
	UI["ListPrevious"] = [FindList, SelectedOf](const Core::FString& AssetPath, const Core::FString& Name) {
		Engine::UListBox* List{FindList(AssetPath, Name)};

		if (List != nullptr) {
			List->SelectPrevious();
		}

		return SelectedOf(List);
	};
	UI["ListSetWrap"] = [FindList](const Core::FString& AssetPath, const Core::FString& Name, bool Wrap) {
		Engine::UListBox* List{FindList(AssetPath, Name)};

		if (List != nullptr) {
			List->SetWrapSelection(Wrap);
		}

		return List != nullptr;
	};
	// 현재 선택을 확정(OnConfirmed 호출)하고 확정한 인덱스와 글자를 돌려줌. 항목이 없으면 nil
	UI["ListConfirm"] = [FindList](const Core::FString& AssetPath, const Core::FString& Name) -> std::tuple<sol::optional<Int32>, sol::optional<Core::FString>> {
		Engine::UListBox* List{FindList(AssetPath, Name)};

		if (List == nullptr || !List->Confirm()) {
			return {sol::nullopt, sol::nullopt};
		}

		const Core::FString* Item{List->GetItem(List->GetSelectedIndex())};

		return {List->GetSelectedIndex() + 1, Item != nullptr ? sol::optional<Core::FString>{*Item} : sol::nullopt};
	};
	World["GetSelectedPlayerPawnClass"] = [this]() -> Core::FString {
		const Engine::UGameInstance* GameInstance{mWorld.GetGameInstance()};

		return GameInstance != nullptr ? GameInstance->GetSelectedPlayerPawnClassName() : Core::FString{};
	};
	World["SetSelectedPlayerPawnClass"] = [this](const Core::FString& ClassName) {
		Engine::UGameInstance* GameInstance{mWorld.GetGameInstance()};

		return GameInstance != nullptr && GameInstance->SetSelectedPlayerPawnClassName(ClassName);
	};
	World["GetSessionValue"] = [this](const Core::FString& Key) -> sol::optional<Core::FString> {
		const Engine::UGameInstance* GameInstance{mWorld.GetGameInstance()};
		Core::FString Value{};

		if (GameInstance != nullptr && GameInstance->TryGetSessionValue(Key, Value)) {
			return Value;
		}

		return sol::nullopt;
	};
	World["SetSessionValue"] = [this](const Core::FString& Key, const Core::FString& Value) {
		Engine::UGameInstance* GameInstance{mWorld.GetGameInstance()};

		return GameInstance != nullptr && GameInstance->SetSessionValue(Key, Value);
	};
	World["CapturePlayerTravelState"] = [this]() {
		auto* Session = mWorld.GetGameInstance();
		auto* Controller = mWorld.GetFirstPlayerController();
		auto* State = Controller ? Controller->GetPlayerState() : nullptr;
		return Session && State && Session->CapturePlayerState(*State);
	};
	World["RestorePlayerTravelState"] = [this]() {
		auto* Session = mWorld.GetGameInstance();
		auto* Controller = mWorld.GetFirstPlayerController();
		auto* State = Controller ? Controller->GetPlayerState() : nullptr;
		if (!Session || !State || !Session->RestorePlayerState(*State)) {
			return false;
		}
		// 보스방 인계 성공 후 장착과 저장값을 야도로 맞춤. 실패로 재생성된 필드는 출발 당시 장비 복원
		if (CoreUObject::Cast<ABossArenaGameMode>(mWorld.GetAuthGameMode())) {
			if (auto* Player = CoreUObject::Cast<ATestCharacter>(Controller->GetPawn())) {
				if (auto* Stance = Player->Stance()) {
					Stance->SetHammerEquipped(false);
				}
			}
		}
		return true;
	};
	World["DiscardPlayerTravelState"] = [this]() {
		if (auto* Session = mWorld.GetGameInstance()) Session->DiscardPlayerState();
	};

    Lua.new_enum<Core::EKey>("Key", {{"W", Core::EKey::W}, {"A", Core::EKey::A}, {"S", Core::EKey::S}, {"D", Core::EKey::D}, {"C", Core::EKey::C}, {"V", Core::EKey::V}, {"F", Core::EKey::F}, {"Q", Core::EKey::Q}, {"R", Core::EKey::R}, {"E", Core::EKey::E}, {"X", Core::EKey::X}, {"K", Core::EKey::K}, {"H", Core::EKey::H}, {"M", Core::EKey::M}, {"Z", Core::EKey::Z}, {"Space", Core::EKey::Space}, {"Tab", Core::EKey::Tab}, {"Backspace", Core::EKey::Backspace}, {"Delete", Core::EKey::Delete}, {"Shift", Core::EKey::Shift}, {"LeftShift", Core::EKey::LeftShift}, {"RightShift", Core::EKey::RightShift}, {"MouseLeft", Core::EKey::MouseLeft}, {"MouseRight", Core::EKey::MouseRight},
        {"Up", Core::EKey::Up}, {"Down", Core::EKey::Down}, {"Enter", Core::EKey::Enter}, {"Escape", Core::EKey::Escape},
        {"GamepadUp", Core::EKey::GamepadUp}, {"GamepadDown", Core::EKey::GamepadDown},
        {"GamepadA", Core::EKey::GamepadA}, {"GamepadB", Core::EKey::GamepadB}});

    auto Audio{Lua.create_named_table("Audio")};
    // 전투 시작 전 월드에 PCM과 재생 채널 준비. 같은 효과음을 공유하는 액터는 저장된 준비 결과 재사용
    Audio["PreloadSound"] = [this](const Core::FString& Path) {
        auto* Sound = mWorld.GetSubsystem<UAudioSubsystem>();
        return Sound != nullptr && Sound->PreloadSound(Path);
    };
    // Lua의 단발 효과음도 게임플레이 큐와 같은 월드 음성을 사용. 음성 수 제한과 월드 종료 시 정리는 서브시스템 담당
    Audio["PlaySound"] = [this](const Core::FString& Path, sol::optional<float> Volume) {
        auto* Sound = mWorld.GetSubsystem<UAudioSubsystem>();
        return Sound != nullptr && Sound->PlaySound(Path, Volume.value_or(1.0f)).IsValid();
    };
    // 컷신을 건너뛸 때 재생 중인 대사 등 Lua 단발 효과음을 모두 멈춤
    Audio["StopAllSounds"] = [this]() {
        if (auto* Sound = mWorld.GetSubsystem<UAudioSubsystem>()) {
            Sound->StopAllSounds();
        }
    };
    const auto ResolveMusic = [this](const Core::FString& Path) {
        Core::FString Error{};
        const auto* Assets{mWorld.GetAssets()};
        const auto Resolved{Assets != nullptr ? Assets->ResolvePath(Core::FilePath::FromUtf8(Path), Error) : std::filesystem::path{}};
        std::error_code Missing{};

        if (Resolved.empty() || !std::filesystem::is_regular_file(Resolved, Missing)) {
            throw sol::error{"Cannot find music file: " + Path};
        }
        return Resolved;
    };
    // 배경 음악 하나를 틀고 끕니다. 경로는 스크립트처럼 Content 기준입니다. 예: Audio.PlayMusic("Audio/BGM.mp3", 0.8, true, 5) — 5초 지점부터
    // LoopStart/LoopEnd(초)를 주면 처음부터 한 번 재생한 뒤 그 구간만 끊김 없이 반복. 예: Audio.PlayMusic("Audio/Boss.mp3", 0.8, true, 0, 23.15, 97.97)
    Audio["PlayMusic"] = [ResolveMusic](const Core::FString& Path, sol::optional<float> Volume, sol::optional<bool> Loop, sol::optional<float> StartSeconds,
                                        sol::optional<float> LoopStart, sol::optional<float> LoopEnd) {
        const auto Resolved{ResolveMusic(Path)};

        StopLuaMusic();

        if (LoopStart && LoopEnd && Loop.value_or(true)) {
            return FLoopingMusic::Play(Resolved, Volume.value_or(1.0f), StartSeconds.value_or(0.0f), *LoopStart, *LoopEnd, LoopCrossfadeSeconds);
        }

        if (!SendMusicCommand(L"open \"" + Resolved.wstring() + L"\" type mpegvideo alias macaw_bgm")) {
            return false;
        }

        SetMusicVolume(Volume.value_or(1.0f));

        // 시작 위치(초)부터 재생합니다. 반복하면 곡 처음부터 다시 돕니다.
        SendMusicCommand(L"set macaw_bgm time format milliseconds");
        const auto From{std::to_wstring(static_cast<long long>(std::max(StartSeconds.value_or(0.0f), 0.0f) * 1000.0f))};

        return SendMusicCommand(L"play macaw_bgm from " + From + (Loop.value_or(true) ? L" repeat" : L""));
    };
    // PlayMusic의 구간 반복용 디코딩을 미리 수행. 맵 시작 시 불러 두면 전투 시작 프레임이 멈추지 않음
    Audio["PreloadMusic"] = [ResolveMusic](const Core::FString& Path, float LoopStart, float LoopEnd) {
        return FLoopingMusic::Preload(ResolveMusic(Path), LoopStart, LoopEnd, LoopCrossfadeSeconds);
    };
    Audio["SetMusicVolume"] = [](float Volume) {
        SetMusicVolume(Volume);
    };
    Audio["StopMusic"] = [] {
        StopLuaMusic();
    };

    auto Input{Lua.create_named_table("Input")};
    Input["IsDown"] = [this](Core::EKey Key) {
        return mFrameInput.IsDown(Key, Core::EInputRoute::Game);
    };
    Input["WasPressed"] = [this](Core::EKey Key) {
        return mFrameInput.WasPressed(Key, Core::EInputRoute::Game);
    };
    Input["GetMouseDelta"] = [this] {
        const auto Delta{mFrameInput.GetMouseDelta(Core::EInputRoute::Game)};
        return std::tuple{Delta.x, Delta.y};
    };
    // HUD 키 안내용. 키·마우스 버튼을 누르면 "KeyboardMouse", 패드 버튼이나 반 이상 기운 스틱이면 "Gamepad"입니다.
    Input["GetLastDevice"] = [this] {
        return mFrameInput.GetLastDevice() == Core::FInput::EDevice::Gamepad ? "Gamepad" : "KeyboardMouse";
    };
    // 연결된 패드 종류. DualShock 4는 "PlayStation", XInput 패드는 "Xbox", 없으면 "None"입니다.
    Input["GetPadType"] = [this] {
        const auto& Pad{mFrameInput.Pad};
        return !Pad.Connected ? "None" : Pad.PlayStation ? "PlayStation" : "Xbox";
    };
}
