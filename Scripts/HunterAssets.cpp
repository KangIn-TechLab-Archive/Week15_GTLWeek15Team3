#include "Asset/FAssetManager.h"
#include "Asset/Animation/UAnimSequence.h"
#include "Asset/Import/IMeshImporter.h"
#include "Asset/UMaterial.h"
#include "Asset/USkeletalMesh.h"
#include "Asset/USkeleton.h"
#include "Asset/UStaticMesh.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/Reflection/RegisterEngine.h"
#include "Engine/Particles/ParticleAssets.h"
#include "Engine/Particles/UParticleSystem.h"
#include "Engine/Particles/UParticleEmitter.h"
#include "Engine/Particles/UParticleLODLevel.h"
#include "Engine/Particles/Module/UParticleModuleRequired.h"
#include "Engine/Particles/Module/UParticleModuleSpawn.h"
#include "Engine/Particles/Module/UParticleModuleLifetime.h"
#include "Engine/Particles/Module/UParticleModuleSize.h"
#include "Engine/Particles/Module/UParticleModuleVelocity.h"
#include "Engine/Particles/Module/UParticleModuleColor.h"

#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <Windows.h>
#include <shellapi.h>
#include <objbase.h>
#include "HunterChecks.h"
#include "HunterFxReview.h"

namespace Game { int HunterAssets(int, wchar_t**); }

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    int Count{};
    auto Args = CommandLineToArgvW(GetCommandLineW(), &Count);
    int Result = !Args ? 1 : Count==5 && std::wstring_view(Args[1])==L"--review-fx"
        ? Game::ReviewFx(_wtoi(Args[2])==30?30:60,_wtoi(Args[3])!=0,_wtoi(Args[4])!=0)
        : Count==3 && std::wstring_view(Args[1])==L"--check-fx-targets" ? Game::CheckHunter(_wtoi(Args[2])==30?30:60)
        : Count==2 && std::wstring_view(Args[1])==L"--check-combat" ? Game::CheckHunter() : Game::HunterAssets(Count, Args);
    if (Args) LocalFree(Args);
    CoUninitialize();
    return Result;
}

namespace Game {
namespace {
    namespace fs = std::filesystem;
    using namespace Asset;
    using CoreUObject::NewObject;
    using Events = Core::TArray<FAnimNotifyEvent>;

    void Require(bool Ok, const std::string& Reason) {
        if (!Ok) throw std::runtime_error(Reason);
    }

    struct Tool {
        FAssetManager Assets{"GTLWeek15Team3Game/Content"};
        fs::path Cache, Source;
        std::map<std::string, std::string> Colors;
        std::map<std::string, Events> Notifies;
        Core::FString Error;

        fs::path Path(const std::string& Name) const {
            return Cache / (Name + ".masset");
        }

        // Local, finite Macaw bursts. No EFX files or guessed branch timers.
        void Burst(bool Create, const char* Name, int Count, float Size, float Speed, FVector Color) {
            using namespace Engine;
            if (!Create) {
                const auto* Particle = LoadParticleSystem(Assets, Path(Name), Error);
                Require(Particle && Particle->GetEmitters().size() == 1, std::string(Name) + " " + Error);
                const auto* Level = Particle->GetEmitter(0)->GetLODLevel(0);
                Require(Level && Level->GetRequiredModule()->GetEmitterLoops() == 1
                    && Level->GetSpawnModule()->GetBurstList().size() == 1, Name);
                std::cout << "Burst " << Name << '\n';
                return;
            }
            auto Particle = NewObject<UParticleSystem>();
            Particle->InitializeDefault();
            auto* Level = Particle->GetEmitter(0)->GetLODLevel(0);
            Level->GetRequiredModule()->SetEmitterLoops(1);
            Level->GetRequiredModule()->SetEmitterDuration(Core::FTime::FromBase(0.3f));
            Level->GetSpawnModule()->GetRate().mConstant = 0.f;
            FParticleBurst Spark;
            Spark.mCount = Count;
            Level->GetSpawnModule()->AddBurst(Spark);
            for (auto& Module : Level->GetModules()) {
                using CoreUObject::Cast;
                if (auto* Life = Cast<UParticleModuleLifetime>(Module.get())) {
                    Life->GetLifetime().mMode = EDistributionMode::Uniform;
                    Life->GetLifetime().mMinValue = 0.12f;
                    Life->GetLifetime().mMaxValue = 0.28f;
                }
                if (auto* Scale = Cast<UParticleModuleSize>(Module.get()))
                    Scale->GetStartSize().mConstant = {Size, Size, Size};
                if (auto* Tint = Cast<UParticleModuleColor>(Module.get()))
                    Tint->GetStartColor().mConstant = Color;
                if (auto* Motion = Cast<UParticleModuleVelocity>(Module.get())) {
                    Motion->GetStartVelocity().mMode = EDistributionMode::Uniform;
                    Motion->GetStartVelocity().mMinValue = {-Speed, -Speed, -Speed * 0.45f};
                    Motion->GetStartVelocity().mMaxValue = {Speed, Speed, Speed};
                }
            }
            Require(Assets.SaveRegisteredAsset(Path(Name), Asset::EAssetType::ParticleSystem, *Particle, Error), Error);
        }

        void Import(const std::string& Id, const std::string& File, bool Animation) {
            FAssetImportOption Options;
            Options.mImportMesh = !Animation;
            Options.mImportSkeleton = Id == "Hunter";
            Options.mImportAnimations = Animation;
            Options.mGenerateConvexCollision = false;
            Options.mImportMaterials = Options.mImportTextures = false;
            Options.mForceFrontXAxis = false;
            Options.mConvertSceneUnit = true;
            Options.mCustomSampleRate = 60;
            Options.mRemoveRedundantKeys = false;
            Options.mAnimationLength = EAnimationLengthImportType::ExportedTime;
            auto Importer = IMeshImporter::CreateForSource(Source / File, Options);
            FMeshImportResult Data;
            Require(Importer && Importer->Import(Data, Error), Error);
            if (Animation) {
                Require(Data.GetAnimations().size() == 1, "Expected one animation");
                auto Clip = NewObject<UAnimSequence>();
                Require(Clip->SetDataModel(std::move(Data.GetAnimations().front().GetDataModel()), Error), Error);
                Require(Clip->SetNotifies(Notifies[Id], Error), Error);
                Require(Assets.SaveAnimSequence(Path(Id), *Clip, Error), Error);
                return;
            }
            Require(Data.GetMeshes().size() == 1, "Expected a combined mesh");
            auto& Mesh = Data.GetMeshes().front();
            auto& Slots = Mesh.GetMeshData().GetMaterialSlots();
            for (size_t i = 0; i < Slots.size(); ++i) {
                auto Material = NewObject<UMaterial>();
                const auto& Name = Data.GetMaterials().at(Mesh.GetMaterialIndices().at(i)).GetName();
                Material->SetName(Name);
                Material->SetTwoSided(Name.ends_with("TWO") || Name.ends_with("_two"));
                if (Colors.contains(Name)) {
                    const fs::path Albedo = Source / Colors.at(Name);
                    const auto Texture = Path("T_" + Albedo.stem().string());
                    if (!fs::exists(Assets.GetContentRoot() / Texture))
                        Require(Assets.ImportTexture(Albedo, Texture, Error), Error);
                    Require(Material->SetBaseColorTexturePath(Texture.generic_string()), Name);
                } else if (Name.starts_with("Eye")) {
                    Material->SetBaseColor({0.06f, 0.03f, 0.02f, 1.f});
                } else if (Name.starts_with("hand")) {
                    Material->SetBaseColor({0.64f, 0.38f, 0.28f, 1.f});
                }
                const auto Target = Path("M_" + Id + "_" + std::to_string(i));
                Require(Assets.SaveMaterial(Target, *Material, Error), Error);
                Slots[i] = FMeshMaterialSlot{Name, Target.generic_string()};
            }
            if (Options.mImportSkeleton) {
                auto Bones = NewObject<USkeleton>();
                Require(Bones->SetBones(std::move(Data.GetBones())), "Invalid Hunter skeleton");
                Require(Assets.SaveSkeleton(Path("Hunter_Skeleton"), *Bones, Error), Error);
                auto Hunter = NewObject<USkeletalMesh>();
                Require(Hunter->SetMeshData(std::move(Mesh.GetMeshData()), Mesh.GetSkinWeights()), "Invalid skin");
                Require(Assets.SaveSkeletalMesh(Path(Id), *Hunter, Error), Error);
            } else {
                auto Prop = NewObject<UStaticMesh>();
                Require(Prop->SetMeshData(std::move(Mesh.GetMeshData())), "Invalid prop");
                Require(Assets.SaveMesh(Path(Id), *Prop, Error), Error);
            }
        }

        void ValidateMaterials(const FMeshData& Mesh) {
            for (const auto& Slot : Mesh.GetMaterialSlots()) {
                auto* Material = Assets.LoadMaterial(Slot.GetMaterialPath(), Error);
                Require(Material != nullptr, Error);
                const auto& Texture = Material->GetBaseColorTexturePath();
                if (!Texture.empty()) Require(Assets.LoadTexture(Texture, Error) != nullptr, Error);
            }
        }

        void Verify(const std::string& Id, bool Animation) {
            auto* Bones = Assets.LoadSkeleton(Path("Hunter_Skeleton"), Error);
            Require(Bones != nullptr, Error);
            const auto& Hierarchy = Bones->GetBones();
            Require(Hierarchy.size() == 135 && Hierarchy[0].GetName() == "RiseRoot"
                && Hierarchy[1].GetName() == "Cog" && Hierarchy[1].GetParentIndex() == 0, "Unexpected Hunter hierarchy");
            if (Id == "Hunter") {
                auto* Mesh = Assets.LoadSkeletalMesh(Path(Id), Error);
                Require(Mesh && Mesh->IsValid(), Error);
                Require(Mesh->GetSkinMatrixCount() > 0 && Mesh->GetSkinMatrixCount() <= Hierarchy.size(), "Invalid skin palette");
                ValidateMaterials(Mesh->GetMeshData());
                std::cout << "Hunter " << Hierarchy.size() << " bones " << Mesh->GetVertexCount() << " vertices\n";
                return;
            }
            if (!Animation) {
                auto* Prop = Assets.LoadMesh(Path(Id), Error);
                Require(Prop && Prop->IsValid(), Error);
                ValidateMaterials(Prop->GetMeshData());
                std::cout << "Prop " << Id << '\n';
                return;
            }
            const auto* Clip = Assets.LoadAnimSequence(Path(Id), Error);
            Require(Clip && Clip->IsValid() && !Clip->IsRootLockForced(), Error);
            const auto& Model = Clip->GetDataModel();
            const auto& Tracks = Model.GetBoneAnimationTracks();
            Require(Model.GetFrameRate().AsDecimal() == 60 && Tracks.size() == Hierarchy.size(), "Rate or track count mismatch");
            std::map<std::string, size_t> Names;
            for (size_t i = 0; i < Tracks.size(); ++i) Names.emplace(Tracks[i].mName, i);
            for (const auto& Bone : Hierarchy) Require(Names.contains(Bone.GetName()), Bone.GetName());
            for (auto* Name : {"L_Weapon_00", "R_Weapon_00", "Spine_01"}) Require(Names.contains(Name), Name);
            std::cout << "Clip " << Id << ' ' << Clip->GetPlayLength() << '\n';
            for (const auto& Notify : Clip->GetNotifies())
                std::cout << "Notify " << Id << ' ' << Notify.mName << ' ' << Notify.mTime << '\n';
            Core::TArray<FTransform> Pose;
            FVector Start;
            for (Uint32 i = 0; i < Model.GetNumberOfKeys(); ++i) {
                Clip->GetTrackPose(i / 60.0, false, Pose);
                const FVector Global = (Pose[Names.at("Cog")] * Pose[Names.at("RiseRoot")]).mLocation;
                if (!i) Start = Global;
                const FVector Delta = Global - Start;
                std::cout << "Sample " << Id << ' ' << i << ' ' << Delta.x << ' ' << Delta.y << ' ' << Delta.z << '\n';
            }
        }
    };
}

int HunterAssets(int Count, wchar_t** Args) {
    // Scripts/HunterAssets.py supplies the selected motion_setup rows over stdin.
    if (Count != 5) return 2;
    const bool Import = std::wstring_view(Args[2]) == L"import";
    const bool Extend = std::wstring_view(Args[2]) == L"extend";
    const bool Masks=std::wstring_view(Args[2])==L"masks";
    if (!Import && !Extend && !Masks && std::wstring_view(Args[2]) != L"verify") return 2;
    std::string Line;
    try {
        Engine::ReflectionModules::RegisterEngine();
        Tool Run;
        Require(Engine::RegisterParticleAssetTypes(Run.Assets), "Particle type");
        Run.Cache = Args[3];
        Run.Source = Args[4];
        if (Masks) {
            Require(Run.Cache=="LocalHunter" || Run.Cache=="LocalHunterV2","cache");
            for (std::string Name: {"blade","needle","core","star","glowSoft"}) {
                Name+="Ink";
                const auto T=Run.Path("T_FX_"+Name), M=Run.Path("M_FX_"+Name);
                if (!fs::exists(Run.Assets.GetContentRoot()/T))
                    Require(Run.Assets.ImportTexture(Run.Source/(Name+".png"),T,Run.Error),Run.Error);
                if (!fs::exists(Run.Assets.GetContentRoot()/M)) {
                    auto Mat=NewObject<UMaterial>();
                    Mat->SetName("M_FX_"+Name);
                    Mat->SetBaseColor({1,1,1,1});
                    Mat->SetBlendMode(Asset::EBlendMode::Translucent);
                    Require(Mat->SetBaseColorTexturePath(T.generic_string()),Name);
                    Require(Run.Assets.SaveMaterial(M,*Mat,Run.Error),Run.Error);
                }
            }
            return 0;
        }
        Require(Run.Cache == "LocalHunter" || Run.Cache == "LocalHunterV2", "Unknown cache");
        const auto Root = Run.Assets.GetContentRoot() / Run.Cache;
        if (Import) Require(fs::create_directory(Root), "Cache already exists");
        std::cout << std::setprecision(12);
        while (std::getline(std::cin, Line)) {
            std::istringstream Row(Line);
            std::string Type, Id, Value;
            Require(bool(Row >> Type >> Id >> Value), "Invalid row");
            if (Type == "color") Run.Colors[Id] = Value;
            else if (Type == "notify") {
                int Frame;
                Require(bool(Row >> Frame), "Missing frame");
                Run.Notifies[Id].push_back({Value, Frame / 60.0});
            } else {
                Require((Type == "model" || Type == "clip") &&
                    Id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos, "Invalid ID");
                if (Extend && (Type != "clip" || fs::exists(Run.Assets.GetContentRoot() / Run.Path(Id)))) continue;
                if (Import || Extend) {
                    Require(!fs::exists(Run.Assets.GetContentRoot() / Run.Path(Id)), "Duplicate entry");
                    Run.Import(Id, Value, Type == "clip");
                } else Run.Verify(Id, Type == "clip");
            }
        }
        Run.Burst(Import, "P_Contact", 30, 0.045f, 3.8f, {1.f, 0.28f, 0.08f});
        Run.Burst(Import, "P_Counter", 60, 0.08f, 5.f, {1.f, 0.82f, 0.15f});
        Run.Burst(Import, "P_Glint", 16, 0.05f, 1.8f, {0.15f, 0.85f, 1.f});
        return 0;
    } catch (const std::exception& Error) {
        std::cerr << Line << ": " << Error.what() << '\n';
        return 1;
    }
}
}
