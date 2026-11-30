/**
 * @file
 * @brief 루트 지형별 스트리밍 프록시 목록과 타일 좌표 인덱스를 선언합니다.
 * @ingroup Engine
 */

#pragma once

#include "CoreUObject/TObjectRef.h"

namespace Engine {

    class ALandscapeStreamingProxy;
    class ULandscapeComponent;
    class ULandscapeSubsystem;

    /** @brief 루트 지형 하나에 연결된 프록시와 컴포넌트의 비소유 인덱스입니다. */
    class FLandscapeInfo {
    public:
        /**
         * @brief 이 지형에 등록된 스트리밍 프록시 목록을 조회합니다.
         * @return 내부 비소유 참조 목록입니다. 등록 상태가 바뀌면 목록도 갱신됩니다.
         */
        const Core::TArray<CoreUObject::TObjectRef<Engine::ALandscapeStreamingProxy>>& GetStreamingProxies() const;
        /**
         * @brief 전체 타일 좌표에서 유효한 지형 컴포넌트를 찾습니다.
         * @param[in] X 전체 지형의 X 타일 좌표입니다.
         * @param[in] Y 전체 지형의 Y 타일 좌표입니다.
         * @return 해당 좌표에서 첫 번째로 찾은 유효한 타일 참조입니다. 없으면 빈 참조입니다.
         */
        CoreUObject::TObjectRef<Engine::ULandscapeComponent> FindLandscapeComponent(Int32 X, Int32 Y) const;

    private:
        friend class ULandscapeSubsystem; ///< 월드 서브시스템이 등록 정보를 관리할 수 있게 합니다.

        /**
         * @brief 프록시 참조가 목록에 없으면 추가합니다.
         * @param[in] Proxy 등록할 프록시의 비소유 참조입니다.
         */
        void RegisterProxy(CoreUObject::TObjectRef<Engine::ALandscapeStreamingProxy> Proxy);
        /**
         * @brief 프록시 참조를 목록에서 제거합니다.
         * @param[in] Proxy 제거할 프록시의 비소유 참조입니다.
         */
        void UnregisterProxy(CoreUObject::TObjectRef<Engine::ALandscapeStreamingProxy> Proxy);
        /**
         * @brief 타일 좌표의 항목에 컴포넌트 참조를 중복 없이 추가합니다.
         * @param[in] Component 등록할 지형 타일입니다.
         */
        void RegisterComponent(Engine::ULandscapeComponent& Component);
        /**
         * @brief 현재 타일 좌표의 항목에서 컴포넌트 참조를 제거합니다.
         * @param[in] Component 제거할 지형 타일입니다.
         */
        void UnregisterComponent(const Engine::ULandscapeComponent& Component);
        /**
         * @brief 유지할 프록시 또는 타일 등록이 남아 있는지 검사합니다.
         * @return 프록시 목록과 좌표 인덱스가 모두 비어 있으면 true입니다.
         */
        bool IsEmpty() const;

    private:
        Core::TArray<CoreUObject::TObjectRef<Engine::ALandscapeStreamingProxy>> mStreamingProxies{}; ///< 이 지형에 등록된 스트리밍 프록시 참조입니다.
        Core::TMap<Uint64, Core::TArray<CoreUObject::TObjectRef<Engine::ULandscapeComponent>>> mComponentsByTile{}; ///< 전체 타일 좌표 키별로 등록한 지형 컴포넌트 참조입니다.
    };

}
