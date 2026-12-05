#pragma once
#include "Renderer/Renderer.h"
#include "Engine/PrimitiveMesh.h"
#include "Engine/FSceneViewFamily.h"
#include "Engine/Component/UCameraComponent.h"
#include "Engine/Component/ULightComponentBase.h"
#include "Engine/HunterVfx.h"
#include "Engine/AbilitySystem/UGameplayCueManager.h"
#include "Asset/UTexture2D.h"
#include <fstream>
#include <chrono>
#include "Engine/Component/UParticleSystemComponent.h"

namespace Game {
inline int ReviewFx(int Hz,bool Dark,bool Old) {
    using namespace Engine;
    auto Require=[](bool Ok,const char* Message){ if(!Ok) throw std::runtime_error(Message); };
    try {
        _putenv_s("MACAW_HUNTER_FX",Old?"legacy":"new");
        Engine::ReflectionModules::RegisterEngine();
        PhysicsRuntime::ReflectionModules::RegisterPhysicsRuntimeTypes();
        static PhysicsRuntime::FPhysicsRuntime Physics;
        Require(Physics.Initialize(),"physics");
        Asset::FAssetManager Assets{"GTLWeek15Team3Game/Content"};
        Assets.SetPhysicsRuntime(&Physics);
        RegisterParticleAssetTypes(Assets);
        auto Root=std::filesystem::path("GTLWeek15Team3Game/Saved/HunterReview/Vfx");
        std::filesystem::create_directories(Root);
        auto Window=CreateWindowExW(0,L"STATIC",L"FX",WS_OVERLAPPEDWINDOW,0,0,800,450,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        Renderer::FRenderer R;
        R.SetProjectPaths(Assets,Root/"Cache");
        Require(R.Initialize(Window,800,450),"renderer");
        for(unsigned I=0;I<unsigned(EPrimitiveType::Count);++I) {
            auto Type=EPrimitiveType(I);
            R.UploadMesh(Type,GetPrimitiveMesh(Type));
        }
        auto RT=R.CreateRenderTarget(800,450);
        Core::FString Error;
        auto Ctx=FSceneSerializer::Load(Assets.GetContentRoot()/"Maps/DevLevel.masset",Error,&Assets,EWorldType::PIE);
        Require(bool(Ctx),Error.c_str());
        auto W=Ctx->GetWorld();
        W->SetPhysicsRuntime(&Physics);
        Require(W->AttachScene(R.AllocateScene()) && W->BeginPlay(),"scene");
        auto P=CoreUObject::Cast<ATestCharacter>(W->GetInputTarget());
        if (!P->Stance()) throw std::runtime_error("Hunter stance unavailable");
        auto& C=*P->Stance();
        auto Fx=C.Effects();
        Require(bool(Fx)!=Old,"mask selection");
        if(Dark) for(auto L:W->GetActiveLevels()) for(auto& Obj:L->GetActors())
            for(auto& Comp:Obj->GetComponents())
                if(auto Light=CoreUObject::Cast<ULightComponentBase>(Comp.get())) Light->SetIntensity(.03f);
        Core::FInput Input;
        Input.SetFocused(true); Input.SetGameInputEnabled(true);
        auto Step=[&](int N,Core::EKey Key=Core::EKey::None){
            for(int I=0;I<N;++I){
                Input.BeginFrame();
                if(!I && Key!=Core::EKey::None){Input.SetKey(Key,true);Input.SetKey(Key,false);}
                W->Input(Input,1.f/Hz); W->Tick(Core::FTime::FromBase(1.f/Hz));
            }
        };
        auto T=P->GetActorTransform();
        T.mLocation={-18,-14,1}; T.mRotation=FQuat{};
        P->SetActorTransform(T); Step(Hz/2);
        const auto Origin=P->GetActorLocation();
        auto Cam=W->GetActiveCamera();
        auto Camera=Cam->GetTransform();
        Camera.mLocation=Origin+FVector{1,-5.f,2.2f};
        Camera.mRotation=FQuat{FRotator{-19,90,0}};
        const std::string Prefix=std::string(Old?"old":"new")+(Dark?"Dark":"Bright")+std::to_string(Hz);
        auto Capture=[&](std::string Name){
            Cam->SetTransform(Camera);
            FSceneView V;
            Require(Cam->GetCameraView({800,450},V),"view");
            if(Fx) Fx->Publish();
            W->SendAllEndOfFrameUpdates();
            R.BeginFrame(800,450);
            FSceneViewFamily Family{W->GetScene(),RT.get(),V,nullptr};
            R.BeginRenderingViewFamily(Family);
            if(Name.empty()) return;
            auto Image=R.CaptureRenderTarget(*RT,Error);
            Require(bool(Image),Error.c_str());
            auto Src=Image->GetTexture();
            D3D11_TEXTURE2D_DESC Desc{}; Src->GetDesc(&Desc);
            Desc.BindFlags=Desc.MiscFlags=0;
            Desc.Usage=D3D11_USAGE_STAGING;
            Desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            ID3D11Texture2D* Stage{};
            auto Device=static_cast<ID3D11Device*>(R.GetNativeDevice());
            auto Context=static_cast<ID3D11DeviceContext*>(R.GetNativeContext());
            Require(SUCCEEDED(Device->CreateTexture2D(&Desc,nullptr,&Stage)),"staging");
            Context->CopyResource(Stage,Src);
            D3D11_MAPPED_SUBRESOURCE Map{};
            Require(SUCCEEDED(Context->Map(Stage,0,D3D11_MAP_READ,0,&Map)),"readback");
            std::ofstream File(Root/(Prefix+Name+".rgba"),std::ios::binary);
            for(int Y=0;Y<450;++Y) File.write(static_cast<char*>(Map.pData)+Y*Map.RowPitch,800*4);
            Context->Unmap(Stage,0); Stage->Release();
        };
        Step(Hz*52/60,Core::EKey::J);
        for(int I=0;I<3;++I){ Capture("Swing"+std::to_string(I)); Step(Hz/30); }
        Require(!Fx || (Fx->Impacts==0 && Fx->Count()>1),"miss trail");
        Capture("Trail");
        Step(Hz/30,Core::EKey::Space); Capture("Cancel");
        Step(Hz/5); Capture("Clear");
        Require(!Fx || Fx->Count()==0,"cancel decay");
        for(int Kind=0;Kind<2;++Kind){
            Step(Hz);
            if(Kind) Step(1,Core::EKey::B);
            T.mLocation=Origin; P->SetActorTransform(T); Step(1);
            auto Point=Origin+FVector{1.5f,0,.15f};
            C.Contact(Point,{0,-1,0},{1,0,.65f});
            for(int I=1;I<=10;++I) {
                Step(Hz/30);
                std::string Suffix=I==1?"":I==4?"Tail":std::to_string(I);
                Capture((Kind?"Strike":"Slash")+Suffix);
            }
        }
        Step(Hz);
        auto Manager=W->GetSubsystem<UGameplayCueManager>();
        auto Start=std::chrono::steady_clock::now();
        size_t Peak=0;
        for(int I=0;I<Hz;++I) {
            if(I%(Hz/10)==0)
                for(int J=0;J<2;++J) C.Contact(Origin+FVector{float(J),0,0},{0,-1,0},{1,0,0});
            Step(1);
            size_t Particles=Fx?Fx->Count():0;
            if(!Fx) for(auto L:W->GetActiveLevels()) for(auto& A:L->GetActors())
                for(auto& Comp:A->GetComponents())
                    if(auto PS=CoreUObject::Cast<UParticleSystemComponent>(Comp.get()))
                        Particles+=PS->GetActiveParticleCount();
            Peak=std::max(Peak,Particles);
            Capture("");
        }
        double Ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-Start).count()/Hz;
        Step(Hz*2);
        Require(!Fx || (Fx->Impacts==22 && !Fx->Count()),"impact count or cleanup");
        Require(!Manager->GetBurstParticleCount(),"legacy cleanup");
        std::cout<<Prefix<<" peak="<<Peak<<" cpu_frame_ms="<<Ms<<" released\n";
        if(Fx) {
            T.mLocation=Origin; P->SetActorTransform(T);
            C.Action(ECombatAction::Weapon,ECombatEdge::Press,{});
            for(int Stage=1;Stage<=3;++Stage) {
                Step(Stage==1?Hz/5:Hz*4/5);
                Require(C.View().ChargeStage==Stage && Fx->Count()>=2,"charge glow");
                Capture("Charge"+std::to_string(Stage));
            }
            Step(1,Core::EKey::B); Step(Hz/3);
            Require(Fx->Count()==0,"charge swap cleanup");
            for(int I=1;I<=3;++I) {
                C.Contact(Origin+FVector{1.5f,0,.15f},{0,-1,0},{1,0,0},I);
                Step(Hz/30); Capture("Echo"+std::to_string(I)); Step(Hz/10);
            }
            Step(Hz/2);
            Require(Fx->Impacts==25 && !Fx->Count(),"echo cleanup");
        }
        W->EndPlay();
        return 0;
    } catch(const std::exception& E){std::cerr<<E.what()<<'\n';return 1;}
}
}
