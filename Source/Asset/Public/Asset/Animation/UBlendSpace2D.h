#pragma once

#include "Asset/Animation/UBlendSpace.h"
#include "UBlendSpace2D.generated.h"

namespace Asset {

    UCLASS()
    class UBlendSpace2D final : public Asset::UBlendSpace {
        GENERATED_BODY()

    public:
        Uint32 GetNumAxes() const override { return 2; }
        void GetSamplesToBlend(const FVector& Input, Core::TArray<Asset::FBlendSampleWeight>& OutWeights) const override;

    private:
        void RebuildSampleOrder() override {}
    };

}
