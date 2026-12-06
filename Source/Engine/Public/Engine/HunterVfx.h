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
        void Style(int Motion,int Spirit,bool Empowered,int Echo=0);
        void ChargeGlow(FVector Head,int Stage);
        void Sample(FVector Base,FVector Tip,float Alpha,float Age);
        void Break(bool Clear=false);
        void Burst(int Kind,FVector Position,FVector Normal,FVector Tangent);
        void Publish();
        FBox GetWorldBounds() const override;
        std::unique_ptr<FPrimitiveSceneProxy> CreateSceneProxy() const override;
        size_t Count() const { return Bits.size()+Trail.size()+Arcs.size()+(GlowStage?2:0); }
        unsigned Impacts{};
    private:
        struct Bit {
            FVector P,V,Axis,Color;
            float Length,Width,Life,Alpha,Age{};
            int Mask{};
            bool Spark{};
            int Echo{};
        };
        struct Knot { FVector Outer,Inner; float Alpha,Age,U; unsigned Strip; FVector Tint; };
        // 155 X-slash: a curved blade ribbon that sweeps across the target in screen space.
        struct Arc { FVector P,Right,Up; float Age{}; int Kind{}; };
        Core::TArray<Arc> Arcs;
        Core::TArray<Bit> Bits;
        Core::TArray<Knot> Trail;
        unsigned Strip{};
        FVector Tint{.694f,.847f,1.f}, Head{};
        float Scale{1}, Width{.22f}, Strength{.58f};
        int EchoIndex{}, GlowStage{};
        bool Heavy{};
        CoreUObject::TObjectRef<Asset::UMaterial> Masks[5];
        std::shared_ptr<FParticleRenderData> Data;
    };
}
