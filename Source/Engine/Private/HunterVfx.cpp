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
void UHunterVfx::AgeBy(float Dt) {
    for (auto& B:Bits) B.Age+=Dt;
    for (auto& K:Trail) K.Age+=Dt;
    std::erase_if(Bits,[](auto& B){ return B.Age>=B.Life; });
    std::erase_if(Trail,[](auto& K){ return K.Age>=.105f; });
}
void UHunterVfx::Break(bool Clear) {
    ++Strip;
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
    Trail.push_back({Outer,Outer-Axis*.22f,Alpha,Age,U,Strip});
}
void UHunterVfx::Burst(int Kind,FVector P,FVector N,FVector T) {
    // 0 slash, 1 strike, 2 parry, 3 charge/glint. Linear tints.
    N=Unit(N); T=Unit(T,{1,0,0});
    auto Center=[&](int Mask,float W,float H,float Life,float A,FVector Color) {
        Bits.push_back({P,{},T,Color,W,H,Life,A,0,Mask,false});
    };
    if (Kind>=2) {
        float W=Kind==2?.72f:.39f;
        Center(3,W,W,.16f,.95f,{.55f,.86f,1});
        Center(4,W,W,.19f,.58f,{.12f,.52f,1});
        return;
    }
    ++Impacts;
    P+=N*.01f;
    if (Kind==0) {
        Center(1,.80f,.24f,.09f,.86f,{1,.905f,.74f});
        Center(2,.32f,.32f,.075f,.72f,{1,.65f,.31f});
    } else {
        Center(3,.64f,.64f,.10f,.88f,{1,.896f,.66f});
        Center(4,.85f,.85f,.13f,.43f,{1,.423f,.095f});
    }
    auto X=Unit(N.Cross(std::abs(N.z)<.9f?FVector{0,0,1}:FVector{1,0,0}));
    auto Y=N.Cross(X);
    auto Bias=T-N*T.Dot(N);
    int Count=Kind?15:9;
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
                Band.mPoints.push_back({(Q.Outer+Q.Inner)*.5f,{.694f,.847f,1,.58f*Q.Alpha*F*F},
                    std::abs(Width)*.5f,Q.U});
            }
            if (Sign>0) std::reverse(Band.mPoints.begin()+Begin,Band.mPoints.end());
            Band.mStripEnds.push_back(static_cast<Uint32>(Band.mPoints.size()));
        }
        I=J;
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
    for (auto& B:Bits) Include(B.P);
    for (auto& K:Trail) Include(K.Outer);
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
