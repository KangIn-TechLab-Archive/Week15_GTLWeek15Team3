#pragma once

#include "Editor/Subsystem/UEditorSubsystem.h"
#include <filesystem>
#include "ULevelEditorSubsystem.generated.h"

namespace Core {
    class FInput;
}

namespace Editor {

    UCLASS()
    class ULevelEditorSubsystem final : public Editor::UEditorSubsystem {
        GENERATED_BODY()

    public:
        bool NewLevel();
        bool LoadLevel(const std::filesystem::path& Path);
        bool SaveLevel(const std::filesystem::path& Path);

        bool RequestPlay(Core::FInput* Input);
        bool RequestSimulate();
        bool RequestStop();
    };

}
