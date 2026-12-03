/**
 * @file
 * @brief 씬의 대기 산란 파라미터와 렌더 등록을 담당하는 컴포넌트를 선언합니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/Literals/UnitLiterals.h"
#include "Engine/Component/USceneComponent.h"
#include "USkyAtmosphereComponent.generated.h"

namespace Engine {

    /** @brief 구형 지면과 대기층의 파라미터를 보관하고 렌더 씬의 대기 산란 프록시를 갱신합니다. */
    UCLASS()
    class USkyAtmosphereComponent final : public Engine::USceneComponent {
        GENERATED_BODY()

    public:
        /** @brief 지면 반지름과 대기 높이, 산란 계수를 지구 대기의 기본값으로 초기화합니다. */
        USkyAtmosphereComponent();
        /** @brief 컴포넌트가 소멸하기 전에 씬에서 대기 프록시를 제거합니다. */
        ~USkyAtmosphereComponent() override;

    public:
        /**
         * @brief 산란 모델의 구형 지면 반지름을 조회합니다.
         * @return 지면 반지름입니다.
         */
        Core::FLength GetGroundRadius() const;
        /**
         * @brief 지면 반지름을 바꾸고 등록된 대기 프록시를 갱신합니다.
         * @param[in] Value 유한한 1 km 이상의 반지름입니다.
         * @return 값을 수락했으면 true입니다.
         */
        bool SetGroundRadius(Core::FLength Value);

        /**
         * @brief 지면 기준으로 설정한 대기층 높이를 조회합니다.
         * @return 대기층의 두께입니다.
         */
        Core::FLength GetAtmosphereHeight() const;
        /**
         * @brief 대기층 두께를 바꾸고 등록된 대기 프록시를 갱신합니다.
         * @param[in] Value 유한한 1 m 이상의 두께입니다.
         * @return 값을 수락했으면 true입니다.
         */
        bool SetAtmosphereHeight(Core::FLength Value);

        /**
         * @brief 레일리 산란 밀도의 지수 감쇠 길이를 조회합니다.
         * @return 레일리 산란 스케일 높이입니다.
         */
        Core::FLength GetRayleighScaleHeight() const;
        /**
         * @brief 레일리 산란 밀도의 감쇠 길이를 바꿉니다.
         * @param[in] Value 유한한 1 m 이상의 스케일 높이입니다.
         * @return 값을 수락했으면 true입니다.
         */
        bool SetRayleighScaleHeight(Core::FLength Value);

        /**
         * @brief 레일리 산란 계수에 적용하는 배율을 조회합니다.
         * @return 0 이상의 산란 배율입니다.
         */
        float GetRayleighScatteringScale() const;
        /**
         * @brief 레일리 산란 계수에 곱할 배율을 지정합니다.
         * @param[in] Value 유한한 0 이상의 배율입니다.
         * @return 값을 수락했으면 true입니다.
         */
        bool SetRayleighScatteringScale(float Value);

        /**
         * @brief 미 산란 입자 밀도의 지수 감쇠 길이를 조회합니다.
         * @return 미 산란 스케일 높이입니다.
         */
        Core::FLength GetMieScaleHeight() const;
        /**
         * @brief 미 산란 입자 밀도의 감쇠 길이를 바꿉니다.
         * @param[in] Value 유한한 1 m 이상의 스케일 높이입니다.
         * @return 값을 수락했으면 true입니다.
         */
        bool SetMieScaleHeight(Core::FLength Value);

        /**
         * @brief 미 산란 계수에 적용하는 배율을 조회합니다.
         * @return 0 이상의 산란 배율입니다.
         */
        float GetMieScatteringScale() const;
        /**
         * @brief 미 산란 계수에 곱할 배율을 지정합니다.
         * @param[in] Value 유한한 0 이상의 배율입니다.
         * @return 값을 수락했으면 true입니다.
         */
        bool SetMieScatteringScale(float Value);

        /**
         * @brief 미 산란 위상 함수의 비등방성 계수를 조회합니다.
         * @return -1보다 크고 1보다 작은 비등방성 계수입니다.
         */
        float GetMieAnisotropy() const;
        /**
         * @brief 미 산란 위상 함수의 비등방성 계수를 지정합니다.
         * @param[in] Value -1보다 크고 1보다 작은 유한한 계수입니다.
         * @return 값을 수락했으면 true입니다.
         */
        bool SetMieAnisotropy(float Value);

        /**
         * @brief 오존 흡수 계수에 적용하는 배율을 조회합니다.
         * @return 0 이상의 흡수 배율입니다.
         */
        float GetOzoneAbsorptionScale() const;
        /**
         * @brief 기본 오존 흡수 계수에 곱할 배율을 지정합니다.
         * @param[in] Value 유한한 0 이상의 배율입니다.
         * @return 값을 수락했으면 true입니다.
         */
        bool SetOzoneAbsorptionScale(float Value);

        /**
         * @brief 씬 컴포넌트의 월드 변환을 적용하고 대기 프록시의 지면 기준점을 갱신합니다.
         * @param[in] Transform 적용할 월드 변환입니다.
         * @return 변환 적용에 성공하면 true입니다.
         */
        bool SetTransform(const FTransform& Transform) override;
        /** @brief 월드 씬의 대기 프록시를 제거하고 기반 컴포넌트의 등록을 해제합니다. */
        void UnregisterComponent() override;
        /** @brief 씬이 연결되어 있으면 현재 가시성, 배치와 산란 설정을 대기 프록시에 제출합니다. */
        void SynchronizeSkyAtmosphere();

    private:
        /** @brief 월드 등록 시 현재 대기 파라미터를 렌더 씬에 전달합니다. */
        void OnRegister() override;
        /** @brief 소유 액터의 가시성 변경을 대기 프록시에 전달합니다. */
        void OnOwnerVisibilityChanged() override;

    private:
        UPROPERTY(Edit, Serialize, Category = "Planet", Getter = GetGroundRadius, Setter = SetGroundRadius, Meta = (SerializeUnit = "km"))
        Core::FLength mGroundRadius{}; ///< 지면 구의 반지름입니다. 저장 단위는 km입니다.

        UPROPERTY(Edit, Serialize, Category = "Planet", Getter = GetAtmosphereHeight, Setter = SetAtmosphereHeight, Meta = (SerializeUnit = "km"))
        Core::FLength mAtmosphereHeight{}; ///< 지면 위 대기층의 두께입니다. 저장 단위는 km입니다.

        UPROPERTY(Edit, Serialize, Category = "Rayleigh", Getter = GetRayleighScaleHeight, Setter = SetRayleighScaleHeight, Meta = (SerializeUnit = "km"))
        Core::FLength mRayleighScaleHeight{}; ///< 레일리 산란 밀도의 감쇠 스케일 높이입니다. 저장 단위는 km입니다.

        UPROPERTY(Edit, Serialize, Category = "Rayleigh", Getter = GetRayleighScatteringScale, Setter = SetRayleighScatteringScale)
        float mRayleighScatteringScale{1.0f}; ///< 레일리 산란 계수의 무차원 배율입니다.

        UPROPERTY(Edit, Serialize, Category = "Mie", Getter = GetMieScaleHeight, Setter = SetMieScaleHeight, Meta = (SerializeUnit = "km"))
        Core::FLength mMieScaleHeight{}; ///< 미 산란 입자 밀도의 감쇠 스케일 높이입니다. 저장 단위는 km입니다.

        UPROPERTY(Edit, Serialize, Category = "Mie", Getter = GetMieScatteringScale, Setter = SetMieScatteringScale)
        float mMieScatteringScale{1.0f}; ///< 미 산란 계수의 무차원 배율입니다.

        UPROPERTY(Edit, Serialize, Category = "Mie", Getter = GetMieAnisotropy, Setter = SetMieAnisotropy)
        float mMieAnisotropy{0.8f}; ///< 미 산란의 방향성을 지정하는 무차원 계수입니다.

        UPROPERTY(Edit, Serialize, Category = "Absorption", Getter = GetOzoneAbsorptionScale, Setter = SetOzoneAbsorptionScale)
        float mOzoneAbsorptionScale{1.0f}; ///< 오존 흡수 계수의 무차원 배율입니다.
    };

}
