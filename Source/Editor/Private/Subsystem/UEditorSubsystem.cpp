#include "Editor/Subsystem/UEditorSubsystem.h"
#include "Editor/EditorEngine.h"
#include "CoreUObject/Reflection/Cast.h"

namespace Editor {

    Editor::UEditorEngine* UEditorSubsystem::GetEditorEngine() const {
        return CoreUObject::Cast<Editor::UEditorEngine>(GetOuter());
    }

}
