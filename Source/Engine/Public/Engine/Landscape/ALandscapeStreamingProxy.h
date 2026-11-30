/**
 * @file
 * @brief 사각형 지형 타일 영역을 소유하는 스트리밍 프록시를 선언합니다.
 * @ingroup Engine
 */

#pragma once

#include "CoreUObject/TObjectRef.h"
#include "Engine/Landscape/ALandscapeProxy.h"
#include "ALandscapeStreamingProxy.generated.h"

namespace Engine {

    class ALandscape;

    /** @brief 루트 지형을 참조하며 전체 격자의 사각형 영역을 구성하는 액터입니다. */
    UCLASS()
    class ALandscapeStreamingProxy final : public Engine::ALandscapeProxy {
        GENERATED_BODY()

    public:
        /** @brief 에디터에서 변환이 잠긴 스트리밍 프록시를 생성합니다. */
        ALandscapeStreamingProxy();

    public:
        /**
         * @brief 이 영역을 구성한 루트 지형을 조회합니다.
         * @return 루트 지형의 비소유 객체 참조입니다.
         */
        CoreUObject::TObjectRef<Engine::ALandscape> GetLandscapeActor() const;
        /**
         * @brief 영역이 속한 루트 지형을 바꾸고 월드 지형 레지스트리의 등록을 갱신합니다.
         * @param[in] LandscapeActor 새 루트 지형의 비소유 객체 참조입니다.
         */
        void SetLandscapeActor(CoreUObject::TObjectRef<Engine::ALandscape> LandscapeActor);

        /**
         * @brief 씬 아웃라이너에서 이 영역의 표시상 부모를 조회합니다.
         * @return 같은 월드에 있는 유효한 루트 지형의 비소유 참조입니다. 없으면 부착 관계에서 부모를 조회합니다.
         */
        CoreUObject::TObjectRef<Engine::AActor> GetSceneOutlinerParent() const override;

        /**
         * @brief 전체 지형에서 영역의 X축 시작을 조회합니다.
         * @return 첫 X 타일 좌표입니다.
         */
        Int32 GetRegionStartX() const;
        /**
         * @brief 영역의 X 시작 좌표와 타일 배치를 갱신합니다.
         * @param[in] X 새 X 타일 좌표입니다.
         * @return 좌표를 수락하고 필요한 배치 변경을 적용했으면 true입니다.
         */
        bool SetRegionStartX(Int32 X);
        /**
         * @brief 전체 지형에서 영역의 Y축 시작을 조회합니다.
         * @return 첫 Y 타일 좌표입니다.
         */
        Int32 GetRegionStartY() const;
        /**
         * @brief 영역의 Y 시작 좌표와 타일 배치를 갱신합니다.
         * @param[in] Y 새 Y 타일 좌표입니다.
         * @return 좌표를 수락하고 필요한 배치 변경을 적용했으면 true입니다.
         */
        bool SetRegionStartY(Int32 Y);

        /**
         * @brief 저장된 영역의 X축 크기를 조회합니다.
         * @return X축 타일 수입니다.
         */
        Int32 GetRegionSizeX() const;
        /**
         * @brief 영역의 X축 크기를 저장합니다.
         * @param[in] X X축 타일 수입니다.
         * @return 양수여서 저장했으면 true입니다.
         */
        bool SetRegionSizeX(Int32 X);
        /**
         * @brief 저장된 영역의 Y축 크기를 조회합니다.
         * @return Y축 타일 수입니다.
         */
        Int32 GetRegionSizeY() const;
        /**
         * @brief 영역의 Y축 크기를 저장합니다.
         * @param[in] Y Y축 타일 수입니다.
         * @return 양수여서 저장했으면 true입니다.
         */
        bool SetRegionSizeY(Int32 Y);

    private:
        friend class ALandscape; ///< 루트 액터가 새 영역의 원점과 높이맵 범위를 초기화할 수 있게 합니다.
        friend class ALandscapeProxy; ///< 기반 액터가 페이지 샘플링에 필요한 전체 지형 해상도를 읽을 수 있게 합니다.

        /**
         * @brief 이전 월드에서 등록을 해제하고 현재 월드의 지형 서브시스템에 등록합니다.
         * @param[in] PreviousWorld 등록을 해제할 이전 월드입니다. 최초 연결이면 nullptr일 수 있습니다.
         */
        void OnWorldChanged(Engine::UWorld* PreviousWorld) override;

        /**
         * @brief 영역 시작을 갱신하고 기존 타일의 전체 지형상 배치를 다시 계산합니다.
         * @param[in] X 새 영역의 X 타일 좌표입니다.
         * @param[in] Y 새 영역의 Y 타일 좌표입니다.
         * @return 두 좌표가 음수가 아니고 필요한 원점 이동에 성공하면 true입니다.
         */
        bool SetRegionStart(Int32 X, Int32 Y);
        /**
         * @brief 로컬 타일 오프셋을 월드 변환에 적용해 프록시 원점을 이동합니다.
         * @param[in] X X축 타일 오프셋입니다.
         * @param[in] Y Y축 타일 오프셋입니다.
         * @param[in] QuadsPerSide 타일 한 변의 쿼드 수입니다.
         * @return 새 액터 변환을 적용했으면 true입니다.
         */
        bool OffsetOrigin(Int32 X, Int32 Y, Uint32 QuadsPerSide);

    private:
        UPROPERTY(Serialize)
        CoreUObject::TObjectRef<Engine::ALandscape> mLandscapeActorRef{}; ///< 영역을 생성한 루트 지형의 직렬화 가능한 비소유 참조입니다.

        UPROPERTY(Edit, Serialize, Category = "Landscape", Getter = GetRegionStartX, Setter = SetRegionStartX)
        Int32 mRegionStartX{}; ///< 전체 지형에서 이 영역의 첫 X 타일 좌표입니다.

        UPROPERTY(Edit, Serialize, Category = "Landscape", Getter = GetRegionStartY, Setter = SetRegionStartY)
        Int32 mRegionStartY{}; ///< 전체 지형에서 이 영역의 첫 Y 타일 좌표입니다.

        UPROPERTY(Edit, Serialize, Category = "Landscape", Getter = GetRegionSizeX, Setter = SetRegionSizeX)
        Int32 mRegionSizeX{ 1 }; ///< 영역의 X축 타일 수입니다.

        UPROPERTY(Edit, Serialize, Category = "Landscape", Getter = GetRegionSizeY, Setter = SetRegionSizeY)
        Int32 mRegionSizeY{ 1 }; ///< 영역의 Y축 타일 수입니다.

        UPROPERTY(Serialize)
        Uint64 mHeightmapQuadsX{}; ///< 이 영역을 빌드할 때 사용한 전체 지형의 X축 쿼드 수입니다.

        UPROPERTY(Serialize)
        Uint64 mHeightmapQuadsY{}; ///< 이 영역을 빌드할 때 사용한 전체 지형의 Y축 쿼드 수입니다.
    };

}
