#include "Engine/UWorldSettings.h"

#include <algorithm>
#include <cmath>

namespace Engine {

	UWorldSettings::UWorldSettings() = default;

	UWorldSettings::~UWorldSettings() = default;

	void UWorldSettings::ResetToDefaults() {
		mGameModeOverride.clear();
		mDefaultPawnClass = "ACharacter";
		mPlayerControllerClass = "APlayerController";
		mHUDClass = "AGameHUD";
		mRespectGameInstancePawnSelection = true;
		mOverrideWorldGravity = false;
		mGlobalGravityZ = -9.81f;
		mEnableWorldBoundsChecks = false;
		mKillZ = -1000.0f;
		mTimeDilation = 1.0f;
		mDefaultTransitionMode = Engine::ELevelTransitionMode::Direct;
		mDefaultTargetMap.clear();
		mDefaultLoadingWidget.clear();
	}

	const Core::FString& UWorldSettings::GetGameModeOverride() const {
		return mGameModeOverride;
	}

	bool UWorldSettings::SetGameModeOverride(const Core::FString& ClassName) {
		if (ClassName.find('\0') != Core::FString::npos) {
			return false;
		}

		mGameModeOverride = ClassName;

		return true;
	}

	const Core::FString& UWorldSettings::GetDefaultPawnClass() const {
		return mDefaultPawnClass;
	}

	bool UWorldSettings::SetDefaultPawnClass(const Core::FString& ClassName) {
		if (ClassName.find('\0') != Core::FString::npos) {
			return false;
		}

		mDefaultPawnClass = ClassName;

		return true;
	}

	const Core::FString& UWorldSettings::GetPlayerControllerClass() const {
		return mPlayerControllerClass;
	}

	bool UWorldSettings::SetPlayerControllerClass(const Core::FString& ClassName) {
		if (ClassName.find('\0') != Core::FString::npos) {
			return false;
		}

		mPlayerControllerClass = ClassName;

		return true;
	}

	const Core::FString& UWorldSettings::GetHUDClass() const {
		return mHUDClass;
	}

	bool UWorldSettings::SetHUDClass(const Core::FString& ClassName) {
		if (ClassName.find('\0') != Core::FString::npos) {
			return false;
		}

		mHUDClass = ClassName;

		return true;
	}

	bool UWorldSettings::ShouldRespectGameInstancePawnSelection() const {
		return mRespectGameInstancePawnSelection;
	}

	bool UWorldSettings::SetRespectGameInstancePawnSelection(bool RespectSelection) {
		mRespectGameInstancePawnSelection = RespectSelection;

		return true;
	}

	bool UWorldSettings::IsOverrideWorldGravity() const {
		return mOverrideWorldGravity;
	}

	bool UWorldSettings::SetOverrideWorldGravity(bool OverrideGravity) {
		mOverrideWorldGravity = OverrideGravity;

		return true;
	}

	float UWorldSettings::GetGlobalGravityZ() const {
		return mGlobalGravityZ;
	}

	bool UWorldSettings::SetGlobalGravityZ(float GravityZ) {
		if (!std::isfinite(GravityZ)) {
			return false;
		}

		mGlobalGravityZ = GravityZ;

		return true;
	}

	bool UWorldSettings::IsWorldBoundsChecksEnabled() const {
		return mEnableWorldBoundsChecks;
	}

	bool UWorldSettings::SetWorldBoundsChecksEnabled(bool Enabled) {
		mEnableWorldBoundsChecks = Enabled;

		return true;
	}

	float UWorldSettings::GetKillZ() const {
		return mKillZ;
	}

	bool UWorldSettings::SetKillZ(float KillZ) {
		if (!std::isfinite(KillZ)) {
			return false;
		}

		mKillZ = KillZ;

		return true;
	}

	float UWorldSettings::GetTimeDilation() const {
		return mTimeDilation;
	}

	bool UWorldSettings::SetTimeDilation(float TimeDilation) {
		if (!std::isfinite(TimeDilation)) {
			return false;
		}

		mTimeDilation = std::clamp(TimeDilation, 0.01f, 20.0f);

		return true;
	}

	Engine::ELevelTransitionMode UWorldSettings::GetDefaultTransitionMode() const {
		return mDefaultTransitionMode;
	}

	bool UWorldSettings::SetDefaultTransitionMode(Engine::ELevelTransitionMode Mode) {
		mDefaultTransitionMode = Mode;

		return true;
	}

	const Core::FString& UWorldSettings::GetDefaultTargetMap() const {
		return mDefaultTargetMap;
	}

	bool UWorldSettings::SetDefaultTargetMap(const Core::FString& ScenePath) {
		if (ScenePath.find('\0') != Core::FString::npos) {
			return false;
		}

		mDefaultTargetMap = ScenePath;

		return true;
	}

	const Core::FString& UWorldSettings::GetDefaultLoadingWidget() const {
		return mDefaultLoadingWidget;
	}

	bool UWorldSettings::SetDefaultLoadingWidget(const Core::FString& WidgetPath) {
		if (WidgetPath.find('\0') != Core::FString::npos) {
			return false;
		}

		mDefaultLoadingWidget = WidgetPath;

		return true;
	}

}
