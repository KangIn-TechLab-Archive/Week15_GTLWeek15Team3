#pragma once
#include "Engine/EPrimitiveType.h"
#include "Engine/Component/UPrimitiveComponent.h"
#include "Engine/Particles/FParticleRenderData.h"
#include "HunterVfx.generated.h"

namespace Engine {
    // Player-only renderer. No collision, damage or sound ownership.
    UCLASS()
    class UHunterVfx : public UPrimitiveComponent {
        GENERATED_BODY()
    public:
        EPrimitiveType GetPrimitiveType() const override { return EPrimitiveType::Plane; }
        bool Load();
        void AgeBy(float Dt);
        void Sample(FVector Base,FVector Tip,float Alpha,float Age);
        void Break(bool Clear=false);
        void Burst(int Kind,FVector Position,FVector Normal,FVector Tangent);
        void Publish();
        FBox GetWorldBounds() const override;
        std::unique_ptr<FPrimitiveSceneProxy> CreateSceneProxy() const override;
        size_t Count() const { return Bits.size()+Trail.size(); }
        unsigned Impacts{};
    private:
        struct Bit {
            FVector P,V,Axis,Color;
            float Length,Width,Life,Alpha,Age{};
            int Mask{};
            bool Spark{};
        };
        struct Knot { FVector Outer,Inner; float Alpha,Age,U; unsigned Strip; };
        Core::TArray<Bit> Bits;
        Core::TArray<Knot> Trail;
        unsigned Strip{};
        CoreUObject::TObjectRef<Asset::UMaterial> Masks[5];
        std::shared_ptr<FParticleRenderData> Data;
    };
}
