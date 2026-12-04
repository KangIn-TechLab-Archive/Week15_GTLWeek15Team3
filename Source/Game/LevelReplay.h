#pragma once

#include "Core/Input.h"
#include "Engine/FRenderTarget.h"
#include "Engine/UWorld.h"
#include "Renderer/Renderer.h"
#include <d3d11.h>
#ifndef DIRECTX_TEX_IMPORT
#define DIRECTX_TEX_IMPORT
#endif
#include <DirectXTex.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <fstream>
#include <map>

namespace Game {
    // Opt-in fixed-step test. Never shares held keys with the live window.
    class FLevelReplay {
    public:
        bool Open(const std::filesystem::path& ProjectRoot) {
            wchar_t Path[4096]{};
            size_t Size{};
            if (_wgetenv_s(&Size, Path, std::size(Path), L"MACAW_REPLAY")) return false;
            if (!*Path) return true;
            std::ifstream File{std::filesystem::path(Path)};
            if (!(File >> Total) || Total < 1 || Total > 36000) return false;
            Directory = ProjectRoot / "Saved/HunterReview" / std::filesystem::path(Path).stem();
            Input.SetFocused(true);
            Input.SetGameInputEnabled(true);
            int At;
            std::string Command;
            while (File >> std::ws && !File.eof()) {
                if (!(File >> At >> Command) || At < 1 || At > Total) return false;
                Events.emplace(At, Command);
            }
            return true;
        }
        bool Step(Engine::UWorld& World) {
            Input.BeginFrame();
            Capture = false;
            auto [It, End] = Events.equal_range(++Frame);
            for (; It != End; ++It) {
                const auto& Cmd = It->second;
                if (Cmd == "snap") Capture = true;
                else if (Cmd == "blur" || Cmd == "focus") Input.SetFocused(Cmd == "focus");
                else if (Cmd.starts_with("Maps/")) {
                    if (!World.OpenScene(Cmd)) return false;
                } else {
                    const bool Tap = Cmd.front() != '+' && Cmd.front() != '-';
                    const auto Name = Cmd.substr(Tap ? 0 : 1);
                    Core::EKey Key;
                    if (Name == "LMB") Key = Core::EKey::MouseLeft;
                    else if (Name == "RMB") Key = Core::EKey::MouseRight;
                    else if (Name == "MB4") Key = Core::EKey::MouseX1;
                    else if (Name == "Space") Key = Core::EKey::Space;
                    else if (Name.size() == 1 && Name[0] >= 'A' && Name[0] <= 'Z')
                        Key = static_cast<Core::EKey>(Name[0]);
                    else return false;
                    Input.SetKey(Key, Cmd[0] != '-');
                    if (Tap) Input.SetKey(Key, false);
                }
            }
            return true;
        }
        bool Save(Engine::FRenderTarget& Target, Renderer::FRenderer& Renderer) {
            if (!Capture) return true;
            Capture = false;
            std::error_code Error;
            std::filesystem::create_directories(Directory, Error);
            const auto Path = Directory / (std::to_string(Frame) + ".png");
            auto* View = static_cast<ID3D11ShaderResourceView*>(Target.GetNativeTexture());
            if (!View || Error || std::filesystem::exists(Path)) return false;
            Microsoft::WRL::ComPtr<ID3D11Resource> Resource;
            View->GetResource(Resource.GetAddressOf());
            DirectX::ScratchImage Image;
            return SUCCEEDED(DirectX::CaptureTexture(static_cast<ID3D11Device*>(Renderer.GetNativeDevice()),
                static_cast<ID3D11DeviceContext*>(Renderer.GetNativeContext()), Resource.Get(), Image))
                && SUCCEEDED(DirectX::SaveToWICFile(*Image.GetImage(0, 0, 0), DirectX::WIC_FLAGS_FORCE_SRGB,
                    GUID_ContainerFormatPng, Path.c_str(), &GUID_WICPixelFormat24bppBGR));
        }
        Core::FInput Input;
        int Frame{}, Total{};
        bool Capture{};
    private:
        std::multimap<int, std::string> Events;
        std::filesystem::path Directory;
    };
}
