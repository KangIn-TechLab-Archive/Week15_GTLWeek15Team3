// Headless import of the MedievalGameEnvironment chapel kit (glTF from Scripts/ExportMedievalChapel.py) into game Content.
// Built by Scripts/BuildMedievalImport.ps1; run from the repo root:
//   Binaries\Debug\GameRuntime\MedievalImport.exe Intermediate\MedievalExport Environment\MedievalChapel
// Results go to Intermediate/MedievalImport.log. Each <Mesh>/<Mesh>.gltf becomes Content/<Target>/<Mesh>/ with the static mesh, its materials and textures,
// through the same FAssetManager::ImportAsset path the editor's Import Folder uses.
#include "Asset/FAssetManager.h"
#include "Asset/Import/FAssetImportOption.h"
#include "Engine/Reflection/RegisterEngine.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <Windows.h>
#include <shellapi.h>
#include <objbase.h>

namespace {
    namespace fs = std::filesystem;

    int Run(const fs::path& Source, const fs::path& Target) {
        Engine::ReflectionModules::RegisterEngine();
        Asset::FAssetManager Assets{"GTLWeek15Team3Game/Content"};
        Asset::FAssetImportOption Option{};
        Option.mImportMesh = true;
        Option.mCombineMeshes = true;
        Option.mImportMaterials = true;
        Option.mImportTextures = true;
        Option.mImportSkeleton = false;
        Option.mImportAnimations = false;

        std::ofstream Out{"Intermediate/MedievalImport.log"};
        int Failed{};
        int Imported{};
        for (const auto& Entry : fs::directory_iterator(Source)) {
            if (!Entry.is_directory()) continue;
            const fs::path Gltf{Entry.path() / (Entry.path().filename().wstring() + L".gltf")};
            if (!fs::is_regular_file(Gltf)) continue;

            // ImportAsset creates the <Mesh>/ subfolder (mesh + Materials/ + Textures/) itself.
            const fs::path Directory{Target};
            fs::create_directories(Assets.GetContentRoot() / Directory);
            fs::path ImportedPath{};
            Core::FString Error{};
            if (Assets.ImportAsset(Gltf, Directory, Option, ImportedPath, Error)) {
                ++Imported;
                Out << "OK   " << Gltf.filename().string() << " -> " << ImportedPath.string() << std::endl;
            } else {
                ++Failed;
                Out << "FAIL " << Gltf.filename().string() << ": " << Error << std::endl;
            }
        }
        Out << "imported=" << Imported << " failed=" << Failed << '\n';
        return Failed == 0 && Imported > 0 ? 0 : 1;
    }
}

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    int Count{};
    auto Args = CommandLineToArgvW(GetCommandLineW(), &Count);
    int Result{2};
    if (Args && Count == 3) {
        try {
            Result = Run(Args[1], Args[2]);
        } catch (const std::exception& Exception) {
            std::ofstream{"Intermediate/MedievalImport.log", std::ios::app} << "EXCEPTION " << Exception.what() << std::endl;
            Result = 1;
        }
    }
    if (Args) LocalFree(Args);
    CoUninitialize();
    return Result;
}
