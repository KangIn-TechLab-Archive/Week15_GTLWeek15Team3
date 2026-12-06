#pragma once

#include "Engine/AActor.h"
#include "Core/Math/FBox.h"
#include "Engine/Navigation/NavigationPath.h"
#include "ANavigationData.generated.h"

namespace Engine {

    class FPrimitiveDrawInterface;

    UCLASS(Abstract)
    class ANavigationData : public Engine::AActor {
        GENERATED_BODY()

    public:
        virtual bool BuildNavigation(const Core::TArray<FBox>& Bounds, Core::FString& Error) = 0;
        virtual Engine::FNavigationPath FindPath(const FVector& Start, const FVector& Goal) const = 0;
        virtual void DrawNavigation(Engine::FPrimitiveDrawInterface& DrawInterface) const = 0;
        // 경로 생성 없이 지정한 수직 반폭 안에서 가장 가까운 보행면의 월드 좌표 조회
        virtual bool ProjectPointToNavigation(const FVector& Point, float VerticalHalfExtent, FVector& OutPoint) const = 0;

    private:
        void OnWorldChanged(Engine::UWorld* PreviousWorld) override;
    };

}
