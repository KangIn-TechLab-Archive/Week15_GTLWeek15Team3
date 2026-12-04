#include "Engine/Component/ULuaScriptComponent.h"

#include "Asset/FAssetManager.h"
#include "Core/Base/ErrorHandler.h"
#include "Core/FilePath.h"
#include "Engine/UWorld.h"
#include "FLuaRuntime.h"

#include <utility>

using namespace Engine;

ULuaScriptComponent::ULuaScriptComponent() = default;
ULuaScriptComponent::~ULuaScriptComponent() = default;

void ULuaScriptComponent::BeginPlay() {
    if (!mExternallyDriven) {
        StartScript();
    }
}

void ULuaScriptComponent::StartScript() {
    if (!mEnabled || mScriptPath.empty()) {
        return;
    }

    const auto Path{ResolveScriptPath()};
    if (Path.empty()) {
        Core::ErrorHandler::Report("Lua", "Invalid script path: " + mScriptPath, Core::ErrorHandler::EErrorLevel::Warning);
        return;
    }

    // 같은 월드의 컴포넌트가 Lua 런타임을 공유하고, 실행 상태는 컴포넌트별 인스턴스로 구분
    auto& Runtime{GetWorld()->mLuaRuntime};
    if (Runtime == nullptr) {
        Runtime = std::make_unique<Engine::FLuaRuntime>(*GetWorld());
    }

    mRuntimeInstance = Runtime->Start(*this, Path);
}

void ULuaScriptComponent::Tick(float DeltaTime) {
    if (!mExternallyDriven && mRuntimeInstance != nullptr && HasBegunPlay()) {
        Engine::FLuaRuntime::Tick(*mRuntimeInstance, DeltaTime);
    }
}

bool ULuaScriptComponent::TickFromDriver(float DeltaTime) {
    if (!mExternallyDriven || !HasBegunPlay()) {
        return false;
    }
    // 첫 구동 시 충돌·애니메이션 알림 구독 연결. 이후 호출은 같은 인스턴스에 쌓인 이벤트와 경과 시간 전달
    if (mRuntimeInstance == nullptr) {
        StartScript();
        if (mRuntimeInstance == nullptr) {
            return false;
        }
    }
    Engine::FLuaRuntime::Tick(*mRuntimeInstance, DeltaTime);
    return true;
}

void ULuaScriptComponent::EndPlay() {
    StopScript();
}

void ULuaScriptComponent::StopScript() {
    // 런타임이 이벤트 구독을 해제하고 Lua EndPlay를 호출하기 전에 비소유 포인터를 먼저 분리
    // BT 중단 뒤 월드가 EndPlay를 호출해도 이미 반납한 인스턴스의 중복 종료 방지
    auto* Instance{std::exchange(mRuntimeInstance, nullptr)};
    if (Instance != nullptr) {
        GetWorld()->mLuaRuntime->Stop(*this, *Instance);
    }
}

const Core::FString& ULuaScriptComponent::GetScriptPath() const {
    return mScriptPath;
}

bool ULuaScriptComponent::SetScriptPath(const Core::FString& Path) {
    if (HasBegunPlay()) {
        return false;
    }

    if (Path.empty()) {
        mScriptPath.clear();
        return true;
    }

    const auto Relative{Core::FilePath::FromUtf8(Path).lexically_normal()};
    if (Relative.has_root_path() || Relative.begin() == Relative.end() || *Relative.begin() == L".." || _wcsicmp(Relative.extension().c_str(), L".lua") != 0) {
        return false;
    }

    mScriptPath = Core::FilePath::ToGenericUtf8(Relative);
    return true;
}

std::filesystem::path ULuaScriptComponent::ResolveScriptPath() const {
    const auto* World{GetWorld()};
    if (mScriptPath.empty() || World == nullptr || World->GetAssets() == nullptr) {
        return {};
    }

    Core::FString Error{};
    return World->GetAssets()->ResolvePath(Core::FilePath::FromUtf8(mScriptPath), Error);
}

bool ULuaScriptComponent::IsEnabled() const {
    return mEnabled;
}

bool ULuaScriptComponent::SetEnabled(bool Enabled) {
    if (HasBegunPlay()) {
        return false;
    }

    mEnabled = Enabled;
    return true;
}

bool ULuaScriptComponent::SetExternallyDriven(bool ExternallyDriven) {
    if (HasBegunPlay()) {
        return false;
    }
    mExternallyDriven = ExternallyDriven;
    return true;
}
