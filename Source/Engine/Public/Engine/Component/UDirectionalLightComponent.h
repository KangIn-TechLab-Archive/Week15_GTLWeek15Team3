/**
 * @file UDirectionalLightComponent.h
 * @brief 방향광과 캐스케이드 그림자 설정을 관리합니다.
 * @ingroup Engine
 */

#pragma once

#include "Engine/Component/ULightComponent.h"
#include "Core/Literals/AngleFunctions.h"
#include "UDirectionalLightComponent.generated.h"

namespace Engine {

    /**
     * @brief 방향광과 캐스케이드 그림자 설정을 관리합니다.
     * @ingroup Engine
     */
    UCLASS()
    class UDirectionalLightComponent final : public Engine::ULightComponent {
        GENERATED_BODY()

    public:
        /**
         * @brief UDirectionalLightComponent의 기본 상태를 초기화합니다.
         */
        UDirectionalLightComponent();

        /**
         * @brief UDirectionalLightComponent 객체의 수명을 끝내고 소유 자원을 정리합니다.
         */
        ~UDirectionalLightComponent() override;

    public:
        /**
         * @brief 방향광 그림자의 캐스케이드 개수를 반환합니다.
         * @return 방향광 그림자의 캐스케이드 개수입니다.
         */
        Uint32 GetCascadeCount() const;

        /**
         * @brief 방향광 그림자의 캐스케이드 개수를 검증하고 변경합니다.
         * @param[in] Count 0 이상 10 이하인 캐스케이드 개수입니다.
         * @return 입력값을 수락하고 상태를 갱신하면 true이며 잘못된 값이면 false입니다.
         */
        bool SetCascadeCount(Uint32 Count);

        /**
         * @brief 방향광 그림자의 최대 표시 거리를 반환합니다.
         * @return 방향광 그림자의 최대 표시 거리입니다.
         */
        Core::FLength GetShadowDistance() const;

        /**
         * @brief 방향광 그림자의 최대 표시 거리를 검증하고 변경합니다.
         * @param[in] Distance 0 이상 100000 이하인 유한한 그림자 표시 거리입니다.
         * @return 입력값을 수락하고 상태를 갱신하면 true이며 잘못된 값이면 false입니다.
         */
        bool SetShadowDistance(Core::FLength Distance);

        /**
         * @brief 각 캐스케이드 구간에서 전환에 사용하는 비율을 반환합니다.
         * @return 각 캐스케이드 구간에서 전환에 사용하는 비율입니다.
         */
        float GetCascadeTransitionFraction() const;

        /**
         * @brief 각 캐스케이드 구간에서 전환에 사용하는 비율을 검증하고 변경합니다.
         * @param[in] Fraction 0 이상 0.3 이하인 유한한 캐스케이드 전환 비율입니다.
         * @return 입력값을 수락하고 상태를 갱신하면 true이며 잘못된 값이면 false입니다.
         */
        bool SetCascadeTransitionFraction(float Fraction);

        float GetCascadeDistributionExponent() const;
        bool SetCascadeDistributionExponent(float Value);

        float GetShadowDistanceFadeoutFraction() const;
        bool SetShadowDistanceFadeoutFraction(float Value);

        float GetShadowBias() const;
        bool SetShadowBias(float Value);

        float GetShadowSlopeBias() const;
        bool SetShadowSlopeBias(float Value);

        float GetShadowCascadeBiasDistribution() const;
        bool SetShadowCascadeBiasDistribution(float Value);

        Uint32 GetFarShadowCascadeCount() const;
        bool SetFarShadowCascadeCount(Uint32 Value);

        Core::FLength GetFarShadowDistance() const;
        bool SetFarShadowDistance(Core::FLength Value);

        Core::FAngle GetSourceAngle() const;
        bool SetSourceAngle(Core::FAngle Angle);

        /**
         * @brief PCSS 반그림자 계산에 쓰는 광원 각반지름을 반환합니다.
         * @return 방향광 광원의 각반지름(도)입니다.
         */
        Core::FAngle GetShadowSourceAngle() const;

        /**
         * @brief PCSS 반그림자 계산에 쓰는 광원 각반지름을 검증하고 변경합니다.
         * @param[in] Angle 0 이상 15 이하인 유한한 각반지름(도)입니다.
         * @return 입력값을 수락하고 상태를 갱신하면 true이며 잘못된 값이면 false입니다.
         */
        bool SetShadowSourceAngle(Core::FAngle Angle);

        bool IsAtmosphereSunLight() const;
        bool SetAtmosphereSunLight(bool Enabled);

        /**
         * @brief 현재 컴포넌트의 조명·그림자 설정으로 렌더 프록시를 생성합니다.
         * @return 렌더 장면에 복사할 광원 상태와 아이콘의 비소유 주소입니다.
         */
        Engine::FLightSceneProxy CreateLightProxy() const override;
        void Serialize(Core::FArchive& Archive) override;

    private:
        /**
         * @brief 방향광 그림자의 캐스케이드 개수입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Cascaded Shadow Maps", Getter = GetCascadeCount, Setter = SetCascadeCount)
        Uint32 mCascadeCount{4};

        /**
         * @brief 방향광 그림자의 최대 표시 거리입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Cascaded Shadow Maps", Getter = GetShadowDistance, Setter = SetShadowDistance)
        Core::FLength mShadowDistance{};

        /**
         * @brief 각 캐스케이드 구간에서 전환에 사용하는 비율입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Cascaded Shadow Maps", Getter = GetCascadeTransitionFraction, Setter = SetCascadeTransitionFraction)
        float mCascadeTransitionFraction{0.1f};

        UPROPERTY(Edit, Serialize, Category = "Cascaded Shadow Maps", Getter = GetCascadeDistributionExponent, Setter = SetCascadeDistributionExponent)
        float mCascadeDistributionExponent{3.0f};

        UPROPERTY(Edit, Serialize, Category = "Cascaded Shadow Maps", Getter = GetShadowDistanceFadeoutFraction, Setter = SetShadowDistanceFadeoutFraction)
        float mShadowDistanceFadeoutFraction{0.1f};

        UPROPERTY(Edit, Serialize, Category = "Cascaded Shadow Maps", Getter = GetShadowBias, Setter = SetShadowBias)
        float mShadowBias{0.5f};

        UPROPERTY(Edit, Serialize, Category = "Cascaded Shadow Maps", Getter = GetShadowSlopeBias, Setter = SetShadowSlopeBias)
        float mShadowSlopeBias{0.5f};

        UPROPERTY(Edit, Serialize, Category = "Cascaded Shadow Maps", Getter = GetShadowCascadeBiasDistribution, Setter = SetShadowCascadeBiasDistribution)
        float mShadowCascadeBiasDistribution{1.0f};

        UPROPERTY(Edit, Serialize, Category = "Cascaded Shadow Maps", Getter = GetFarShadowCascadeCount, Setter = SetFarShadowCascadeCount)
        Uint32 mFarShadowCascadeCount{};

        UPROPERTY(Edit, Serialize, Category = "Cascaded Shadow Maps", Getter = GetFarShadowDistance, Setter = SetFarShadowDistance)
        Core::FLength mFarShadowDistance{};

        /**
         * @brief 방향광 광원의 각지름(도)입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Light", Getter = GetSourceAngle, Setter = SetSourceAngle, Meta = (SerializeUnit = "deg"))
        Core::FAngle mSourceAngle{};

        UPROPERTY(Edit, Serialize, Category = "Atmosphere", Getter = IsAtmosphereSunLight, Setter = SetAtmosphereSunLight)
        bool mAtmosphereSunLight{};
    };

}
