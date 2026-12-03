#include "Engine/Audio/UAudioSubsystem.h"
#include "Asset/FAssetManager.h"
#include "Core/FilePath.h"
#include "Core/Log/Log.h"
#include "Engine/UWorld.h"
#include <algorithm>
#include <cmath>
#include <string_view>

// Match FLuaBindings.cpp without importing Windows macros into Engine headers.
struct HWND__;
extern "C" __declspec(dllimport) unsigned long __stdcall mciSendStringW(const wchar_t*, wchar_t*, unsigned int, HWND__*);
#pragma comment(lib, "winmm.lib")

namespace Engine {
    namespace {
        DEFINE_LOG_CATEGORY_STATIC(LogAudio, Log, All);
        constexpr Int32 MaxSounds = 16;

        std::wstring Alias(FSoundHandle Handle) {
            return L"macaw_sfx_" + std::to_wstring(Handle.mId);
        }

        unsigned long Send(const std::wstring& Command) {
            return mciSendStringW(Command.c_str(), nullptr, 0, nullptr);
        }

        bool Playing(FSoundHandle Handle) {
            wchar_t Mode[32]{};
            return mciSendStringW((L"status " + Alias(Handle) + L" mode").c_str(), Mode, 32, nullptr) == 0 &&
                std::wstring_view(Mode) == L"playing";
        }

        void Close(FSoundHandle Handle) {
            const auto Name = Alias(Handle);
            Send(L"stop " + Name);
            Send(L"close " + Name);
        }
    }

    FSoundHandle UAudioSubsystem::PlaySound(const Core::FString& ContentPath, float Volume, bool bLoop) {
        const auto* World = GetWorld();
        const auto* Assets = World ? World->GetAssets() : nullptr;
        if (!Assets || !std::isfinite(Volume) || ContentPath.empty() ||
            ContentPath.find_first_of("\"\n\r") != Core::FString::npos || ContentPath.find('\0') != Core::FString::npos) {
            MACAW_LOG(LogAudio, Warning, "Invalid sound request: {}", ContentPath);
            return {};
        }
        Core::FString Error;
        std::filesystem::path Path;
        try {
            Path = Assets->ResolvePath(Core::FilePath::FromUtf8(ContentPath), Error);
        } catch (const std::system_error& Exception) {
            Error = Exception.what();
        }
        std::error_code Code;
        if (Path.empty() || !std::filesystem::is_regular_file(Path, Code)) {
            MACAW_LOG(LogAudio, Warning, "Cannot find sound '{}'. {}", ContentPath, Error);
            return {};
        }

        FSoundHandle Evict;
        if (GetActiveSoundCount() >= MaxSounds) {
            const auto Oldest = std::ranges::find(mSounds, false, &FSound::bLoop);
            if (Oldest == mSounds.end()) {
                MACAW_LOG(LogAudio, Warning, "All {} sound slots are occupied by loops.", MaxSounds);
                return {};
            }
            Evict = Oldest->Handle;
        }
        // Game thread only. MCI aliases share one process-wide namespace across PIE worlds.
        static Uint64 LastId{};
        const FSoundHandle Handle{++LastId};
        const auto Name = Alias(Handle);
        const auto Level = static_cast<int>(std::clamp(Volume, 0.f, 1.f) * 1000.f);
        auto Result = Send(L"open \"" + Path.wstring() + L"\" type mpegvideo alias " + Name);
        if (!Result) Result = Send(L"setaudio " + Name + L" volume to " + std::to_wstring(Level));
        if (!Result) {
            if (Evict.IsValid()) StopSound(Evict);
            Result = Send(L"play " + Name + (bLoop ? L" repeat" : L""));
        }
        if (Result) {
            Send(L"close " + Name);
            MACAW_LOG(LogAudio, Warning, "Could not play sound '{}' (MCI error {}).", ContentPath, Result);
            return {};
        }
        mSounds.push_back({Handle, bLoop});
        return Handle;
    }

    bool UAudioSubsystem::StopSound(FSoundHandle Handle) {
        const auto Found = std::ranges::find(mSounds, Handle, &FSound::Handle);
        if (Found == mSounds.end()) return false;
        Close(Handle);
        mSounds.erase(Found);
        return true;
    }

    bool UAudioSubsystem::IsPlaying(FSoundHandle Handle) const {
        return std::ranges::find(mSounds, Handle, &FSound::Handle) != mSounds.end() && Playing(Handle);
    }

    void UAudioSubsystem::Tick(float) {
        std::erase_if(mSounds, [](const FSound& Sound) {
            if (Sound.bLoop || Playing(Sound.Handle)) return false;
            Close(Sound.Handle);
            return true;
        });
    }

    void UAudioSubsystem::Deinitialize() {
        StopAllSounds();
    }

    void UAudioSubsystem::StopAllSounds() {
        for (const auto& Sound : mSounds) Close(Sound.Handle);
        mSounds.clear();
    }
}
