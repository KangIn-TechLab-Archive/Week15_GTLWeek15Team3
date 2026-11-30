/**
 * @file FParticleEventTypes.h
 * @brief 파티클 에미터가 내보내고 받는 이벤트의 종류와 내용입니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/Types.h"
#include "Core/FName.h"
#include "Core/Math/FVector.h"
#include "CoreUObject/TObjectRef.h"
#include "CoreUObject/Reflection/TNativeEnum.h"
#include "FParticleEventTypes.generated.h"

namespace Engine {

    class AActor;
    class UPrimitiveComponent;

    /**
     * @brief 파티클 이벤트 종류입니다.
     */
    UENUM()
    enum class EParticleEventType : Uint8 {
        /**
         * @brief Receiver가 종류를 가리지 않을 때 씁니다.
         */
        Any,
        Spawn, ///< 새 파티클이 생성되었습니다.
        /**
         * @brief 수명이 끝났습니다.
         */
        Death,
        Collision, ///< 파티클 이동 중 충돌이 발생했습니다.
        /**
         * @brief Burst가 터졌습니다(에미터 단위).
         */
        Burst
    };

    /**
     * @brief 모든 이벤트의 공통 부분입니다. 위치·속도·방향은 월드 공간입니다.
     * @details 파티클 칸은 지운 뒤 다른 파티클이 다시 쓰므로 값으로 복사해 둡니다.
     */
    struct FParticleEventData {
    public:
        Engine::EParticleEventType mType{Engine::EParticleEventType::Any}; ///< 수신기에서 필터링에 사용할 이벤트 종류입니다.

        /**
         * @brief Generator가 붙인 이름이며 Receiver가 이 이름으로 골라 받습니다.
         */
        Core::FName mEventName{};

        /**
         * @brief 이벤트를 낸 에미터 번호(컴포넌트의 인스턴스 순서)입니다.
         */
        Int32 mEmitterIndex{-1};

        float mEmitterTime{}; ///< 이벤트 시점의 에미터 재생 시간입니다.

        FVector mLocation{}; ///< 이벤트가 발생한 월드 위치입니다.

        FVector mVelocity{}; ///< 이벤트 시점의 월드 속도입니다.

        FVector mDirection{}; ///< 이벤트에 전달하는 월드 방향입니다.

        /**
         * @brief Generator 설정에서 그대로 실어 보내는 값입니다.
         */
        Int32 mCustomData{};
    };

    /** @brief 새 파티클이 생성된 시점의 공용 이벤트 데이터를 전달합니다. */
    struct FParticleEventSpawnData : Engine::FParticleEventData {
    };

    /** @brief 파티클 사망 시점의 이벤트 데이터와 파티클 나이를 전달합니다. */
    struct FParticleEventDeathData : Engine::FParticleEventData {
    public:
        /**
         * @brief 죽은 파티클의 나이(초)입니다.
         */
        float mParticleTime{};
    };

    /** @brief 파티클 충돌 시점의 데이터와 충돌 표면 및 상대 객체 정보를 전달합니다. */
    struct FParticleEventCollisionData : Engine::FParticleEventData {
    public:
        FVector mNormal{}; ///< 충돌 표면의 월드 법선입니다.

        /**
         * @brief 이번 프레임 이동 경로에서의 충돌 위치(0~1)입니다.
         */
        float mTime{};

        /**
         * @brief 충돌한 파티클의 나이(초)입니다.
         */
        float mParticleTime{};

        /**
         * @brief 닿은 컴포넌트이며 파괴되면 비게 됩니다.
         */
        CoreUObject::TObjectRef<Engine::UPrimitiveComponent> mHitComponent{};

        CoreUObject::TObjectRef<Engine::AActor> mHitActor{}; ///< 충돌 상대 액터의 비소유 참조입니다.
    };

    /** @brief 에미터의 버스트 이벤트와 그때 생성할 파티클 수를 전달합니다. */
    struct FParticleEventBurstData : Engine::FParticleEventData {
    public:
        Int32 mParticleCount{}; ///< 이 버스트로 생성하는 파티클 수입니다.
    };

}
