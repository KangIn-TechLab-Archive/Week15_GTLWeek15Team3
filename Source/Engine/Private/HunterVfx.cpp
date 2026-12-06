#include "Engine/ATestCharacter.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/HunterVfx.h"
#include "Engine/HunterPose.h"
#include "Engine/UWorld.h"
#include "Engine/FPrimitiveSceneProxy.h"
#include "Engine/FSceneView.h"
#include "Engine/Component/UCameraComponent.h"
#include "Asset/FAssetManager.h"
#include "Asset/UMaterial.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace Engine {
namespace {
    FVector Unit(FVector V, FVector Fallback={0,0,1}) {
        return V.LengthSquared()>1.e-8f ? V.Normalized() : Fallback;
    }
    float Fade(float T) {
        if (T<.13f) return .9f+.1f*T/.13f;
        if (T<.48f) return 1.f-.52f*(T-.13f)/.35f;
        return .48f*(1.f-T)/.52f;
    }
    // 155 X-slash timing: the head sweeps across in ArcSweep, the tail chases it, all gone by ArcLife.
    constexpr float ArcSweep=.10f, ArcLife=.30f;
}
bool UHunterVfx::Load() {
    char Mode[16]{}; size_t Size{};
    if (getenv_s(&Size,Mode,sizeof(Mode),"MACAW_HUNTER_FX")==0 && std::string_view(Mode)=="legacy") return false;
    auto* Assets=GetWorld()->GetAssets();
    if (!Assets) return false;
    int Index=0;
    for (auto Name:{"blade","needle","core","star","glowSoft"}) {
        Core::FString Error;
        auto* M=Assets->LoadMaterial(FHunterPose::AssetFolder()+"M_FX_"+Name+"Ink.masset",Error);
        if (!M || !M->ResolveTexture(*Assets,Error) || !M->GetBaseColorTexture()) return false;
        Masks[Index++]=CoreUObject::MakeObjectRef(M);
    }
    return true;
}
void UHunterVfx::Style(int M,int Spirit,bool Empowered,int Echo) {
    // Presentation presets only. No extra contact events or damage windows.
    EchoIndex=Echo;
    Heavy=M==109 || M==1103 || M==1109 || M==1115 || M==1140;
    const bool Spin=M>=1110 && M<=1111;
    const bool SpiritBlade=M>=106 && M<=109;
    const FVector Levels[]={{.53f,.75f,1},{.95f,.98f,1},{1,.65f,.13f},{1,.14f,.09f}};
    Tint=SpiritBlade?Levels[std::clamp(Spirit,0,3)]:FVector{.694f,.847f,1};
    if (M==147 || M==154 || M==155) Tint=Empowered?FVector{.33f,1,1}:FVector{.43f,.69f,1};
    if (M==138) Tint={1,.24f,.13f};
    if (M>=1000) Tint=Spin?FVector{1,.63f,.23f}:FVector{1,.83f,.50f};
    Width=Spin?.30f:Heavy || Empowered?.28f:.22f;
    Strength=Spin?.54f:M>=1000?.36f:Empowered || SpiritBlade || M==138?.85f:.58f;
    Scale=Echo? (Echo==3?1.12f:.82f) : Heavy || Empowered?1.2f :
          Spin || M==138 || M==104 || M==128?.78f:1.f;
    if (M>=1000) if (auto* Pawn=CoreUObject::Cast<ATestCharacter>(GetOwner())) {
        Tint=Spin?Pawn->HammerSpinTint:Pawn->HammerTint;
        Width*=std::clamp(Pawn->HammerTrailWidthScale,0.f,5.f);
        Scale*=std::clamp(Pawn->HammerImpactScale,0.f,5.f);
    }
}
void UHunterVfx::ChargeGlow(FVector P,int Stage) {
    Head=P;
    GlowStage=std::clamp(Stage,0,3);
}
void UHunterVfx::AgeBy(float Dt) {
    GlowStage=0;
    for (auto& B:Bits) B.Age+=Dt;
    for (auto& K:Trail) K.Age+=Dt;
    for (auto& A:Arcs) A.Age+=Dt;
    std::erase_if(Arcs,[](auto& A){ return A.Age>=ArcLife; });
    std::erase_if(Bits,[](auto& B){ return B.Age>=B.Life; });
    std::erase_if(Trail,[](auto& K){ return K.Age>=.105f; });
}
void UHunterVfx::Break(bool Clear) {
    ++Strip;
    GlowStage=0;
    if (Clear) { Trail.clear(); Publish(); }
}
void UHunterVfx::Sample(FVector Base,FVector Tip,float Alpha,float Age) {
    if (Age>=.105f || (Tip-Base).Length()<.24f) return;
    const auto Axis=Unit(Tip-Base);
    const auto Outer=Tip-Axis*.02f;
    float U=0;
    if (!Trail.empty()) {
        const auto& Last=Trail.back();
        float D=(Outer-Last.Outer).Length();
        if (D>2.f) Trail.clear();
        else if (Last.Strip==Strip) {
            if (D<.008f) return;
            U=Last.U+D;
        }
    }
    if (Trail.size()>=64) Trail.erase(Trail.begin());
    Trail.push_back({Outer,Outer-Axis*Width,Alpha*Strength,Age,U,Strip,Tint});
}
void UHunterVfx::Burst(int Kind,FVector P,FVector N,FVector T) {
    // 0 slash, 1 strike, 2 parry, 3 charge/glint. Linear tints.
    N=Unit(N); T=Unit(T,{1,0,0});
    FSceneView View;
    if (auto Cam=GetWorld()->GetActiveCamera()) Cam->GetCameraView({1280,720},View);
    const FVector Right{View.mView(0,0),View.mView(1,0),View.mView(2,0)};
    const FVector Up{View.mView(0,1),View.mView(1,1),View.mView(2,1)};
    if (Kind>=4) {
        // 4 and 5: the two strokes of the 155 X-slash. Publish draws each as a curved white
        // blade ribbon sweeping across the target; the camera axes are fixed at the cut.
        Arcs.push_back({P,Right,Up,0,Kind});
        Bits.push_back({P,{},Unit(Right),{1,1,1},.9f,.9f,.16f,.45f,0,4,false,0});
        return;
    }
    if (EchoIndex) T=Unit(Right+Up*(EchoIndex==1?.65f:EchoIndex==2?-.85f:.12f));
    const float Size=Kind>=2?1.f:Scale;
    auto Center=[&](int Mask,float W,float H,float Life,float A,FVector Color) {
        Bits.push_back({P,{},T,Color,W*Size,H*Size,Life,A,0,Mask,false,EchoIndex});
    };
    if (Kind>=2) {
        const float W=Kind==2?.70f:GlowStage?.42f+.09f*GlowStage:.39f;
        const FVector C=GlowStage?FVector{1,.60f,.12f}:FVector{.40f,.86f,1};
        T=Unit(Right+Up*.42f);
        Center(3,W,W,.14f,.93f,C);
        Center(4,W,W,.18f,.55f,C);
        Center(1,W*1.65f,.085f,.135f,.95f,{1,1,1});
        if (Kind==2) {
            T=Unit(Up-Right*.42f);
            Center(1,W,.09f,.115f,.88f,C);
        }
        return;
    }
    ++Impacts;
    P+=N*.01f;
    if (Kind==0) {
        Center(1,EchoIndex?1.20f:.80f,EchoIndex?.15f:.24f,.09f,.90f,
               EchoIndex?FVector{.45f,.86f,1}:FVector{1,.905f,.74f});
        Center(2,.32f,.32f,.075f,.72f,{1,.65f,.31f});
    } else {
        Center(3,.64f,.64f,.10f,.88f,{1,.896f,.66f});
        Center(4,.85f,.85f,.13f,.43f,{1,.423f,.095f});
    }
    auto X=Unit(N.Cross(std::abs(N.z)<.9f?FVector{0,0,1}:FVector{1,0,0}));
    auto Y=N.Cross(X);
    auto Bias=T-N*T.Dot(N);
    int Count=Kind?15:9;
    if (Scale<.9f) Count=int(Count*.6f+.5f);
    for (int I=0;I<Count;++I) {
        float A=I*2.399963f+(Impacts%17)*.83f;
        float Z=(I+.5f)/Count, R=std::sqrt(1-Z*Z);
        FVector D=Unit((X*std::cos(A)+Y*std::sin(A))*R+N*(Z+(Kind?.23f:0.f))+Bias*(Kind?0.f:.32f));
        float F=std::fmod(I*.618f+.17f,1.f);
        Bits.push_back({P,D*(2.2f+3.2f*F),D,{1,.768f,.356f},.18f,.036f,.16f+.16f*F,.94f,0,1,true});
    }
}
void UHunterVfx::Publish() {
    if (!Count()) {
        if (Data) { Data.reset(); MarkRenderStateDirty(); }
        return;
    }
    FSceneView View;
    if (auto* Cam=GetWorld()->GetActiveCamera()) Cam->GetCameraView({1280,720},View);
    FVector Right{View.mView(0,0),View.mView(1,0),View.mView(2,0)};
    FVector Up{View.mView(0,1),View.mView(1,1),View.mView(2,1)};
    auto Frame=std::make_shared<FParticleRenderData>();
    for (int Mask=1;Mask<5;++Mask) {
        FParticleSpriteBatch Batch;
        Batch.mMaterial=Masks[Mask];
        if (GlowStage && (Mask==3 || Mask==4)) {
            const FVector Colors[]={{},{.59f,.82f,1},{1,.65f,.16f},{1,.24f,.045f}};
            const auto Color=Colors[GlowStage];
            const float W=(Mask==3?.36f:.62f)+.115f*GlowStage;
            // Offset toward the camera to stay visible on the solid hammer head.
            auto P=Head+Unit(View.mLocation-Head)*.55f;
            Batch.mInstances.push_back({{P.x,P.y,P.z},0,{W,W},0,0,
                {Color.x,Color.y,Color.z,Mask==3?.82f:.42f}});
        }
        for (auto& B:Bits) {
            if (B.Mask!=Mask) continue;
            float Age=B.Age,T=Age/B.Life;
            FVector G{0,0,B.Spark?-8.5f:0.f};
            auto P=B.P+B.V*Age+G*(.5f*Age*Age);
            auto D=B.Spark?B.V+G*Age:B.Axis;
            auto C=B.Spark?B.Color*(1-T)+FVector{.76f,.102f,.015f}*T:B.Color;
            float S=B.Spark?1-.45f*T:.82f+.38f*T;
            FParticleSpriteInstance I{{P.x,P.y,P.z},std::atan2(D.Dot(Up),D.Dot(Right)),
                {B.Length*S,B.Width*S},0,0,{C.x,C.y,C.z,std::min(1.f,1.35f*B.Alpha*Fade(T))}};
            if (B.Echo)
                I.mRotation=B.Echo==1?.58f:B.Echo==2?-.70f:.12f;
            Batch.mInstances.push_back(I);
        }
        if (!Batch.mInstances.empty()) Frame->mSprites.push_back(std::move(Batch));
    }
    // Project the sampled blade width onto the renderer's camera-facing ribbon.
    // Reverse winding so the bright V edge faces the sword tip.
    FParticleTrailBatch Band;
    Band.mMaterial=Masks[0];
    for (size_t I=0;I<Trail.size();) {
        size_t J=I+1;
        while (J<Trail.size() && Trail[J].Strip==Trail[I].Strip) ++J;
        if (J-I>=2) {
            auto Begin=Band.mPoints.size();
            float Sign=0;
            for (size_t K=I;K<J;++K) {
                auto& Q=Trail[K];
                auto D=Trail[std::min(K+1,J-1)].Outer-Trail[K>I?K-1:K].Outer;
                auto Side=Unit(D.Cross(Q.Outer-View.mLocation));
                float Width=Side.Dot(Q.Outer-Q.Inner);
                Sign+=Width;
                float F=1-Q.Age/.105f;
                Band.mPoints.push_back({(Q.Outer+Q.Inner)*.5f,{Q.Tint.x,Q.Tint.y,Q.Tint.z,Q.Alpha*F*F},
                    std::abs(Width)*.5f,Q.U});
            }
            if (Sign>0) std::reverse(Band.mPoints.begin()+Begin,Band.mPoints.end());
            Band.mStripEnds.push_back(static_cast<Uint32>(Band.mPoints.size()));
        }
        I=J;
    }
    for (auto& A:Arcs) {
        // Screen-space chord: twice as wide as tall, bowed upward, centered on the target.
        // Kind 4 cuts left-high to right-low, kind 5 back from right-high to left-low.
        constexpr float HalfX=1.85f, HalfY=.92f, Bulge=.55f;
        const float Ax=A.Kind==4?-HalfX:HalfX, Bx=-Ax, Ay=HalfY, By=-HalfY;
        const float Cx=Bx-Ax, Cy=By-Ay;
        float Nx=-Cy, Ny=Cx;
        const float NL=std::sqrt(Nx*Nx+Ny*Ny);
        Nx/=NL; Ny/=NL;
        if (Ny<0) { Nx=-Nx; Ny=-Ny; }
        // Ease the head out and let the tail catch up, so the stroke reads as one swing.
        const float H=1-(1-std::min(1.f,A.Age/ArcSweep))*(1-std::min(1.f,A.Age/ArcSweep));
        float Tail=std::clamp((A.Age-.03f)/.20f,0.f,1.f);
        Tail=std::min(H,Tail*Tail*(3-2*Tail));
        if (H-Tail<.02f) continue;
        const float Out=A.Age<ArcSweep?1.f:1-(A.Age-ArcSweep)/(ArcLife-ArcSweep);
        const auto Origin=A.P+Unit(View.mLocation-A.P)*.6f;
        for (float Thick:{.20f,.07f}) {
            constexpr int Steps=24;
            for (int K=0;K<=Steps;++K) {
                const float R=float(K)/Steps, S=Tail+(H-Tail)*R;
                const float Bow=Bulge*(4*S*(1-S)-.5f);
                const float X=Ax+Cx*S+Nx*Bow, Y=Ay+Cy*S+Ny*Bow;
                // Bright blade edge (V=1, -Side) goes on the convex side of the curve.
                const float Slope=Bulge*4*(1-2*S);
                float Tx=Cx+Nx*Slope, Ty=Cy+Ny*Slope;
                float Px=-Ty, Py=Tx;
                if (Px*Nx+Py*Ny<0) { Px=-Px; Py=-Py; }
                const float Taper=std::pow(std::max(0.f,std::sin(3.14159265f*S)),.5f);
                const float Alpha=Out*Out*(.25f+.75f*R)*(Thick<.1f?1.f:.9f);
                FParticleTrailPoint Point{Origin+A.Right*X+A.Up*Y,{1,1,1,Alpha},
                    Thick*Taper*(.35f+.65f*R)+.005f,S*4.3f};
                Point.mSideVector=(A.Right*Px+A.Up*Py)*-1.f;
                Band.mPoints.push_back(Point);
            }
            Band.mStripEnds.push_back(static_cast<Uint32>(Band.mPoints.size()));
        }
    }
    if (!Band.mPoints.empty()) Frame->mTrails.push_back(std::move(Band));
    Data=std::move(Frame);
    MarkRenderStateDirty();
}
FBox UHunterVfx::GetWorldBounds() const {
    FVector Lo=GetTransform().mLocation, Hi=Lo;
    auto Include=[&](FVector P) {
        Lo={std::min(Lo.x,P.x),std::min(Lo.y,P.y),std::min(Lo.z,P.z)};
        Hi={std::max(Hi.x,P.x),std::max(Hi.y,P.y),std::max(Hi.z,P.z)};
    };
    if (GlowStage) Include(Head);
    for (auto& B:Bits) Include(B.P);
    for (auto& K:Trail) Include(K.Outer);
    for (auto& A:Arcs) Include(A.P);
    return {Lo-FVector{3,3,3},Hi+FVector{3,3,3}};
}
std::unique_ptr<FPrimitiveSceneProxy> UHunterVfx::CreateSceneProxy() const {
    auto Proxy=UPrimitiveComponent::CreateSceneProxy();
    Proxy->mCastShadow=Proxy->mReceiveShadow=Proxy->mReceivesDecals=false;
    static const auto Empty=std::make_shared<FParticleRenderData>();
    Proxy->mParticles=Data?Data:Empty;
    return Proxy;
}
}
