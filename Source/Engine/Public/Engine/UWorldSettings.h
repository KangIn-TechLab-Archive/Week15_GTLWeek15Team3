#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "CoreUObject/UObject.h"
#include "Engine/ELevelTransitionMode.h"
#include "UWorldSettings.generated.h"

namespace Engine {

	// 레벨별 게임 모드 재정의, 중력, 시간 배속, 기본 전환 방식을 보관하는 월드 설정 객체
	UCLASS()
	class UWorldSettings : public CoreUObject::UObject {
		GENERATED_BODY()

	public:
		UWorldSettings();
		~UWorldSettings() override;

	public:
		void ResetToDefaults();

		const Core::FString& GetGameModeOverride() const;
		bool SetGameModeOverride(const Core::FString& ClassName);

		const Core::FString& GetDefaultPawnClass() const;
		bool SetDefaultPawnClass(const Core::FString& ClassName);

		const Core::FString& GetPlayerControllerClass() const;
		bool SetPlayerControllerClass(const Core::FString& ClassName);

		const Core::FString& GetHUDClass() const;
		bool SetHUDClass(const Core::FString& ClassName);

		bool ShouldRespectGameInstancePawnSelection() const;
		bool SetRespectGameInstancePawnSelection(bool RespectSelection);

		bool IsOverrideWorldGravity() const;
		bool SetOverrideWorldGravity(bool OverrideGravity);

		float GetGlobalGravityZ() const;
		bool SetGlobalGravityZ(float GravityZ);

		bool IsWorldBoundsChecksEnabled() const;
		bool SetWorldBoundsChecksEnabled(bool Enabled);

		float GetKillZ() const;
		bool SetKillZ(float KillZ);

		float GetTimeDilation() const;
		bool SetTimeDilation(float TimeDilation);

		Engine::ELevelTransitionMode GetDefaultTransitionMode() const;
		bool SetDefaultTransitionMode(Engine::ELevelTransitionMode Mode);

		const Core::FString& GetDefaultTargetMap() const;
		bool SetDefaultTargetMap(const Core::FString& ScenePath);

		const Core::FString& GetDefaultLoadingWidget() const;
		bool SetDefaultLoadingWidget(const Core::FString& WidgetPath);

	private:
		UPROPERTY(Edit, Serialize, Category = "Game Mode", Getter = GetGameModeOverride, Setter = SetGameModeOverride)
		Core::FString mGameModeOverride{};

		UPROPERTY(Edit, Serialize, Category = "Game Mode", Getter = GetDefaultPawnClass, Setter = SetDefaultPawnClass)
		Core::FString mDefaultPawnClass{"ACharacter"};

		UPROPERTY(Edit, Serialize, Category = "Game Mode", Getter = GetPlayerControllerClass, Setter = SetPlayerControllerClass)
		Core::FString mPlayerControllerClass{"APlayerController"};

		UPROPERTY(Edit, Serialize, Category = "Game Mode", Getter = GetHUDClass, Setter = SetHUDClass)
		Core::FString mHUDClass{"AGameHUD"};

		UPROPERTY(Edit, Serialize, Category = "Game Mode", Getter = ShouldRespectGameInstancePawnSelection, Setter = SetRespectGameInstancePawnSelection)
		bool mRespectGameInstancePawnSelection{true};

		UPROPERTY(Edit, Serialize, Category = "World", Getter = IsOverrideWorldGravity, Setter = SetOverrideWorldGravity)
		bool mOverrideWorldGravity{};

		UPROPERTY(Edit, Serialize, Category = "World", Getter = GetGlobalGravityZ, Setter = SetGlobalGravityZ)
		float mGlobalGravityZ{-9.81f};

		UPROPERTY(Edit, Serialize, Category = "World", Getter = IsWorldBoundsChecksEnabled, Setter = SetWorldBoundsChecksEnabled)
		bool mEnableWorldBoundsChecks{};

		UPROPERTY(Edit, Serialize, Category = "World", Getter = GetKillZ, Setter = SetKillZ)
		float mKillZ{-1000.0f};

		UPROPERTY(Edit, Serialize, Category = "Time", Getter = GetTimeDilation, Setter = SetTimeDilation)
		float mTimeDilation{1.0f};

		UPROPERTY(Edit, Serialize, Category = "Level Transition", Getter = GetDefaultTransitionMode, Setter = SetDefaultTransitionMode)
		Engine::ELevelTransitionMode mDefaultTransitionMode{Engine::ELevelTransitionMode::Direct};

		UPROPERTY(Edit, Serialize, Category = "Level Transition", Meta = (AssetType = "Scene", EmptyLabel = "None"), Getter = GetDefaultTargetMap, Setter = SetDefaultTargetMap)
		Core::FString mDefaultTargetMap{};

		UPROPERTY(Edit, Serialize, Category = "Level Transition", Meta = (AssetType = "Widget", EmptyLabel = "Default Loading Screen"), Getter = GetDefaultLoadingWidget, Setter = SetDefaultLoadingWidget)
		Core::FString mDefaultLoadingWidget{};
	};

}
