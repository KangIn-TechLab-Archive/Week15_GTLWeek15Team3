#include "Widget/ActorTransformMenu.h"
#include "Editor/FEditorContext.h"

#include <imgui.h>

namespace Editor::ActorTransformMenu {

    void Draw(Editor::FEditorContext& Context) {
        if (ImGui::BeginMenu("Transform", !Context.GetSelectedActors().empty())) {
            if (ImGui::MenuItem("Lock Item Movement", nullptr, Context.HasSelectedTransformLockedActors(), Context.CanEditWorld() && !Context.IsSceneEditActive())) {
                Context.ToggleSelectedActorsTransformLock();
            }

            ImGui::EndMenu();
        }
    }

}
