/**
 * @file
 * @brief 월드 단위의 지형 프록시 등록과 타일 좌표 조회를 선언합니다.
 * @ingroup Engine
 */

#pragma once

#include "Engine/Landscape/FLandscapeInfo.h"
#include "Engine/Subsystem/UWorldSubsystem.h"
#include "ULandscapeSubsystem.generated.h"

namespace Engine {

    class ALandscape;
    class ALandscapeStreamingProxy;
    class ULandscapeComponent;

    /** @brief 월드에 등록된 프록시와 타일 정보를 루트 지형별로 관리합니다. */
    UCLASS()
    class ULandscapeSubsystem final : public Engine::UWorldSubsystem {
        GENERATED_BODY()

    public:
        /**
         * @brief 루트 지형에 연결된 프록시와 타일의 인덱스를 조회합니다.
         * @param[in] Landscape 조회 대상 루트 지형입니다.
         * @return 서브시스템이 보관하는 정보의 비소유 주소입니다. 등록 항목이 없으면 nullptr입니다.
         */
        const Engine::FLandscapeInfo* FindLandscapeInfo(const Engine::ALandscape& Landscape) const;

    private:
        friend class ALandscapeStreamingProxy; ///< 프록시가 월드 또는 루트 지형 변경 시 등록을 갱신할 수 있게 합니다.
        friend class ULandscapeComponent; ///< 컴포넌트가 등록 수명 주기에 맞춰 타일 인덱스를 갱신할 수 있게 합니다.

        /**
         * @brief 유효한 루트 지형의 인덱스를 찾거나 새로 추가합니다.
         * @param[in] Landscape 등록 정보를 보관할 루트 지형의 비소유 주소입니다.
         * @return 정보의 비소유 주소입니다. 입력이 없거나 삭제 대기 중이거나 다른 월드에 속하면 nullptr입니다.
         */
        Engine::FLandscapeInfo* FindOrAddLandscapeInfo(const Engine::ALandscape* Landscape);
        /**
         * @brief 프록시와 이미 등록된 소유 타일을 루트 지형의 인덱스에 추가합니다.
         * @param[in] Proxy 등록할 스트리밍 프록시입니다.
         */
        void RegisterLandscapeProxy(Engine::ALandscapeStreamingProxy& Proxy);
        /**
         * @brief 프록시와 이미 등록된 소유 타일을 제거하고 비어 있는 정보를 정리합니다.
         * @param[in] Proxy 등록을 해제할 스트리밍 프록시입니다.
         */
        void UnregisterLandscapeProxy(Engine::ALandscapeStreamingProxy& Proxy);
        /**
         * @brief 타일을 소유한 프록시나 루트 지형을 찾은 뒤 해당 좌표에 타일을 등록합니다.
         * @param[in] Component 등록할 지형 컴포넌트입니다.
         */
        void RegisterLandscapeComponent(Engine::ULandscapeComponent& Component);
        /**
         * @brief 루트 지형의 인덱스에서 타일을 제거하고 비어 있는 정보를 정리합니다.
         * @param[in] Component 등록을 해제할 지형 컴포넌트입니다.
         */
        void UnregisterLandscapeComponent(const Engine::ULandscapeComponent& Component);

    private:
        CoreUObject::ObjectHashMap<CoreUObject::FObjectHandle, Engine::FLandscapeInfo> mLandscapeInfos{}; ///< 루트 액터의 세대 핸들을 키로 하는 지형 등록 정보입니다.
    };

}
