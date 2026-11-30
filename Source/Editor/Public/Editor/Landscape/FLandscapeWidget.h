#pragma once

#include "Editor/FAssetPicker.h"
#include "Editor/Landscape/FLandscapeCreateSettings.h"
#include "Editor/Widget/FEditorContextWidget.h"

namespace Editor {
    class FLandscapeWidget final : public Editor::FEditorContextWidget {
    public:
        explicit FLandscapeWidget(Editor::FEditorContext* Context);
        ~FLandscapeWidget() override;

    public:
        void SetAssetServices(Editor::FEditorAssetCatalog& Catalog, Editor::FAssetThumbnailCache& Thumbnails);

    private:
        void DrawContent(float DeltaTime) override;

    private:
        Editor::FEditorAssetCatalog* mAssetCatalog{};
        Editor::FAssetThumbnailCache* mThumbnails{};
        Editor::FAssetPicker mAssetPicker{};
        Editor::FLandscapeCreateSettings mSettings{};
        Core::FString mError{};
    };
}
