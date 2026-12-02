#include "Editor/Landscape/FLandscapeWidget.h"
#include "Editor/FEditorContext.h"
#include "Asset/UTexture2D.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/FHitProxy.h"
#include "Engine/FPrimitiveDrawInterface.h"
#include "Engine/FViewportInput.h"
#include "Engine/Landscape/ALandscape.h"
#include "Engine/Landscape/FLandscapeInfo.h"
#include "Engine/Landscape/ULandscapeSubsystem.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <imgui.h>

namespace Editor {
    FLandscapeWidget::FLandscapeWidget(Editor::FEditorContext* Context)
		: Editor::FEditorContextWidget{Context, "Landscape"} {
    }

    FLandscapeWidget::~FLandscapeWidget() = default;

    void FLandscapeWidget::SetAssetServices(Editor::FEditorAssetCatalog& Catalog, Editor::FAssetThumbnailCache& Thumbnails) {
        mAssetCatalog = &Catalog;
        mThumbnails = &Thumbnails;
    }

    void FLandscapeWidget::SetModeActive(bool Active) {
        FinishStroke();
        ClearBrush();
        mModeActive = Active;

        if (!Active) {
            return;
        }

        auto* Context{GetEditorContext()};
        if (auto* Landscape{ResolveLandscape(Context->GetSelectedActor())}) {
            SetTarget(Landscape);
        } else if (GetTarget() == nullptr) {
            const auto* World{Context->GetWorld()};
            if (World == nullptr) {
                return;
            }

            for (const auto* Level : World->GetActiveLevels()) {
                if (Level == nullptr) {
                    continue;
                }

                for (const auto& Actor : Level->GetActors()) {
                    auto* Candidate{CoreUObject::Cast<Engine::ALandscape>(Actor.get())};
                    if (Candidate != nullptr && !Candidate->IsPendingDestroy()) {
                        SetTarget(Candidate);

                        return;
                    }
                }
            }
        }
    }

    bool FLandscapeWidget::IsSculptActive(const Editor::FEditorContext& Context) const {
        return mModeActive && mSculptMode && &Context == GetEditorContext() && Context.CanEditWorld();
    }

    void FLandscapeWidget::InputSculpt(const Engine::FSceneViewport& Viewport, const Engine::FViewportInput& Input, const Engine::FHitProxy& Hit, const FVector& HitPoint, float DeltaTime) {
        if (mStrokeViewport != nullptr && mStrokeViewport != &Viewport) {
            return;
        }

        if (Input.mAlt || Input.mControl || Input.mRightDown || Input.mMiddleDown) {
            ReleaseViewport(&Viewport);

            return;
        }

        if (mStrokeViewport == &Viewport && (Input.mLeftReleased || !Input.mLeftDown || !Input.mFocused)) {
            FinishStroke();
        }

        auto* Context{GetEditorContext()};
        auto* Target{GetTarget()};
        auto* Tile{Input.mHovered ? CoreUObject::Cast<Engine::ULandscapeComponent>(Context->ResolveObject(Hit.mObject)) : nullptr};
        FMatrix Inverse{};
        if (Target == nullptr || Tile == nullptr || ResolveLandscape(Tile->GetOwner()) != Target || !Tile->GetWorldMatrix().TryInverse(Inverse)) {
            if (mBrushViewport == &Viewport) {
                ClearBrush();
            }
            mHasLastGrid = false;

            return;
        }

        const Uint32 Samples{Tile->GetHeightmapRegion().mSamplesPerSide};
        if (Samples < 2) {
            return;
        }

        constexpr float QuadSize{Engine::LandscapeQuadSize.GetBase()};
        const float Quads{static_cast<float>(Samples - 1)};
        const FVector Local{Inverse.TransformPosition(HitPoint)};
        const FVector2 Grid{static_cast<float>(Tile->GetTileX()) * Quads + Local.x / QuadSize, static_cast<float>(Tile->GetTileY()) * Quads + Local.y / QuadSize};
        mBrushViewport = &Viewport;
        mBrushTile = CoreUObject::MakeObjectRef(Tile);
        mBrushGrid = Grid;
        mLower = Input.mFast;

        if (mStrokeViewport == nullptr && Input.mLeftPressed && Input.mFocused) {
            mSceneEditToken = Context->BeginSceneEdit();
            if (mSceneEditToken != 0) {
                mStrokeViewport = &Viewport;
                mStrokeTarget = CoreUObject::MakeObjectRef(Target);
            }
        }

        if (mStrokeTarget.Get() != Target) {
            return;
        }

        constexpr Index_t MaxDabs{128};
        const float Radius{mRadius / QuadSize};
        const FVector2 Travel{mHasLastGrid ? Grid - mLastGrid : FVector2{}};
        const float Spacing{std::max(0.5f, Radius * 0.25f)};
        const float Steps{std::ceil(Travel.Length() / Spacing)};
        const Index_t Dabs{Steps <= static_cast<float>(MaxDabs) ? static_cast<Index_t>(std::max(1.0f, Steps)) : 1u};
        Core::TStaticArray<FVector2, MaxDabs> Centers{};
        for (Index_t Index{}; Index < Dabs; ++Index) {
            Centers[Index] = Grid - Travel * (1.0f - static_cast<float>(Index + 1) / static_cast<float>(Dabs));
        }

        const float Seconds{std::clamp(DeltaTime, Input.mLeftPressed ? 1.0f / 120.0f : 0.0f, 0.1f)};
        const float Amount{(mLower ? -mStrength : mStrength) * Seconds / static_cast<float>(Dabs)};
        Context->SculptLandscape(*Target, *Tile, std::span{Centers.data(), Dabs}, Radius, mFalloff, Amount);
        mLastGrid = Grid;
        mHasLastGrid = true;
    }

    void FLandscapeWidget::DrawBrush(const Engine::FSceneViewport& Viewport, Engine::FPrimitiveDrawInterface& DrawInterface) const {
        const auto* Target{GetTarget()};
        const auto* Tile{mBrushTile.Get()};
        if (mBrushViewport != &Viewport || Target == nullptr || Tile == nullptr || ResolveLandscape(Tile->GetOwner()) != Target) {
            return;
        }

        const Uint32 Samples{Tile->GetHeightmapRegion().mSamplesPerSide};
        if (Samples < 2) {
            return;
        }

        constexpr Int32 Segments{64};
        constexpr float AngleStep{2.0f * std::numbers::pi_v<float> / Segments};
        constexpr float QuadSize{Engine::LandscapeQuadSize.GetBase()};
        const float Radius{mRadius / QuadSize};
        const FVector Color{mLower ? FVector{1.0f, 0.38f, 0.24f} : FVector{0.35f, 0.9f, 0.8f}};
        FVector Previous{};
        bool PreviousValid{};

        for (Int32 Segment{}; Segment <= Segments; ++Segment) {
            const float Angle{AngleStep * Segment};
            const FVector2 Grid{mBrushGrid.x + std::cos(Angle) * Radius, mBrushGrid.y + std::sin(Angle) * Radius};
            FVector Point{};
            const bool Valid{GetBrushPoint(*Target, Samples - 1, Grid, Point)};
            if (Valid && PreviousValid) {
                DrawInterface.DrawLine(Previous, Point, Color, true, 2.0f, 1.0f, false);
            }
            Previous = Point;
            PreviousValid = Valid;
        }
    }

    void FLandscapeWidget::ReleaseViewport(const Engine::FSceneViewport* Viewport) {
        if (mStrokeViewport == Viewport && mSceneEditToken != 0) {
            FinishStroke();
        }
        if (mBrushViewport == Viewport) {
            ClearBrush();
        }
    }

    void FLandscapeWidget::DrawContent(float) {
        DrawTargetPicker();

        if (!ImGui::BeginTabBar("LandscapeTools")) {
            return;
        }

        if (ImGui::BeginTabItem("Manage")) {
            if (mSculptMode) {
                FinishStroke();
                ClearBrush();
                mSculptMode = false;
            }
            DrawManage();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Sculpt")) {
            mSculptMode = true;
            DrawSculpt();
            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }

    void FLandscapeWidget::DrawTargetPicker() {
        auto* Context{GetEditorContext()};
        const auto* World{Context->GetWorld()};
        const auto* Target{GetTarget()};

        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Landscape");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::BeginDisabled(!Context->CanEditWorld());
        if (ImGui::BeginCombo("##LandscapeTarget", Target != nullptr ? Target->GetName().c_str() : "None")) {
            if (World != nullptr) {
                for (const auto* Level : World->GetActiveLevels()) {
                    if (Level == nullptr) {
                        continue;
                    }

                    for (const auto& Actor : Level->GetActors()) {
                        auto* Landscape{CoreUObject::Cast<Engine::ALandscape>(Actor.get())};
                        if (Landscape == nullptr || Landscape->IsPendingDestroy()) {
                            continue;
                        }

                        ImGui::PushID(Landscape);
                        const bool Selected{Landscape == Target};
                        if (ImGui::Selectable(Landscape->GetName().c_str(), Selected)) {
                            SetTarget(Landscape);
                            Context->SelectActor(CoreUObject::MakeObjectRef<Engine::AActor>(Landscape));
                        }
                        if (Selected) {
                            ImGui::SetItemDefaultFocus();
                        }

                        ImGui::PopID();
                    }
                }
            }

            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
    }

    void FLandscapeWidget::DrawManage() {
        Editor::FEditorContext* Context{GetEditorContext()};

        ImGui::SeparatorText("New Landscape");
        ImGui::BeginDisabled(!Context->CanEditWorld());

        if (ImGui::BeginTable("LandscapeSettings", 2)) {
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch);

            const auto BeginSetting{[](const char* Name) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(Name);
                ImGui::TableSetColumnIndex(1);
                ImGui::SetNextItemWidth(-1.0f);
            }};

            float Location[]{mSettings.mLocation.x, mSettings.mLocation.y, mSettings.mLocation.z};
            BeginSetting("Location (m)");
            if (ImGui::InputFloat3("##Location", Location)) {
                mSettings.mLocation = {Location[0], Location[1], Location[2]};
            }

            BeginSetting("Component Count X");
            ImGui::InputInt("##ComponentCountX", &mSettings.mComponentCountX, 0);
            BeginSetting("Component Count Y");
            ImGui::InputInt("##ComponentCountY", &mSettings.mComponentCountY, 0);
            BeginSetting("Proxy Size In Components");
            ImGui::InputInt("##ProxySizeInComponents", &mSettings.mProxySizeInComponents, 0);

            Int32 SectionLayout{mSettings.mSectionsPerComponent == Engine::ELandscapeSectionsPerComponent::Four ? 1 : 0};
            BeginSetting("Sections Per Component");
            if (ImGui::Combo("##SectionsPerComponent", &SectionLayout, "1 x 1\0" "2 x 2\0")) {
                mSettings.mSectionsPerComponent = SectionLayout == 0 ? Engine::ELandscapeSectionsPerComponent::One : Engine::ELandscapeSectionsPerComponent::Four;
            }

            BeginSetting("Quads Per Section");
            ImGui::InputInt("##QuadsPerSection", &mSettings.mQuadsPerSection, 0);
            BeginSetting("Height Map");
            if (mAssetCatalog != nullptr && mThumbnails != nullptr && mAssetPicker.Draw(*mAssetCatalog, *mThumbnails, "Height Map", mSettings.mHeightmapPath, Asset::EAssetType::Texture, {}, "None", "", false)) {
                mError.clear();
            }

            BeginSetting("Flip Y Axis");
            ImGui::Checkbox("##FlipHeightmapY", &mSettings.mFlipHeightmapY);

            Int32 CollisionTessellation{mSettings.mSetCollisionTessFlag ? 0 : 1};
            BeginSetting("Collision Tessellation");
            if (ImGui::Combo("##CollisionTessellation", &CollisionTessellation, "setTessFlag()\0" "clearTessFlag()\0")) {
                mSettings.mSetCollisionTessFlag = CollisionTessellation == 0;
            }

            ImGui::EndTable();
        }

        if (ImGui::Button("Create") && Context->CreateLandscape(mSettings, mError)) {
            SetTarget(ResolveLandscape(Context->GetSelectedActor()));
        }

        ImGui::EndDisabled();

        if (!mError.empty()) {
            ImGui::TextWrapped("%s", mError.c_str());
        }
    }

    void FLandscapeWidget::DrawSculpt() {
        ImGui::BeginDisabled(!GetEditorContext()->CanEditWorld() || GetTarget() == nullptr || mSceneEditToken != 0);
        if (ImGui::BeginTable("SculptSettings", 2)) {
            ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed);
            ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch);

            const auto DrawSetting{[](const char* Name, const char* Id, float& Value, float Minimum, float Maximum, const char* Format) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(Name);
                ImGui::TableSetColumnIndex(1);
                ImGui::SetNextItemWidth(-1.0f);
                ImGui::SliderFloat(Id, &Value, Minimum, Maximum, Format, ImGuiSliderFlags_AlwaysClamp);
            }};

            DrawSetting("Radius", "##Radius", mRadius, 1.0f, 128.0f, "%.1f m");
            DrawSetting("Strength", "##Strength", mStrength, 0.1f, 64.0f, "%.1f m/s");
            DrawSetting("Falloff", "##Falloff", mFalloff, 0.0f, 1.0f, "%.2f");
            ImGui::EndTable();
        }
        ImGui::EndDisabled();

        ImGui::TextWrapped("%s", GetTarget() != nullptr ? "LMB raises the terrain. Shift + LMB lowers it." : "Choose a Landscape to sculpt.");
    }

    Engine::ALandscape* FLandscapeWidget::GetTarget() const {
        auto* World{GetEditorContext()->GetWorld()};
        if (auto* Target{mTarget.Get()}; Target != nullptr && Target->GetWorld() == World && !Target->IsPendingDestroy()) {
            return Target;
        }

        auto* Target{World != nullptr && mTargetGuid.IsValid() ? CoreUObject::Cast<Engine::ALandscape>(World->FindObjectByGuid(mTargetGuid)) : nullptr};
        mTarget = CoreUObject::MakeObjectRef(Target);

        return Target;
    }

    void FLandscapeWidget::SetTarget(Engine::ALandscape* Target) {
        FinishStroke();
        ClearBrush();
        mTargetGuid = Target != nullptr ? Target->GetGuid() : Core::FGuid::Null();
        mTarget = CoreUObject::MakeObjectRef(Target);
    }

    void FLandscapeWidget::FinishStroke() {
        if (mSceneEditToken != 0) {
            if (auto* Landscape{mStrokeTarget.Get()}; Landscape != nullptr && Landscape->GetWorld() == GetEditorContext()->GetWorld() && !Landscape->IsPendingDestroy()) {
                Landscape->FinishSculptHeight();
            }
            GetEditorContext()->EndSceneEdit(mSceneEditToken);
        }

        mSceneEditToken = 0;
        mStrokeTarget = {};
        mStrokeViewport = nullptr;
        mHasLastGrid = false;
    }

    void FLandscapeWidget::ClearBrush() {
        mBrushTile = {};
        mBrushViewport = nullptr;
    }

    bool FLandscapeWidget::GetBrushPoint(const Engine::ALandscape& Landscape, Uint32 Quads, const FVector2& Grid, FVector& Point) const {
        if (Grid.x < 0.0f || Grid.y < 0.0f) {
            return false;
        }

        const auto* World{Landscape.GetWorld()};
        const auto* Subsystem{World != nullptr ? World->GetSubsystem<Engine::ULandscapeSubsystem>() : nullptr};
        const auto* Info{Subsystem != nullptr ? Subsystem->FindLandscapeInfo(Landscape) : nullptr};
        const float TileSize{static_cast<float>(Quads)};
        const Int32 TileX{static_cast<Int32>(Grid.x / TileSize)};
        const Int32 TileY{static_cast<Int32>(Grid.y / TileSize)};
        const auto* Tile{Info != nullptr ? Info->FindLandscapeComponent(TileX, TileY).Get() : nullptr};
        if (Tile == nullptr || Tile->GetHeightmapRegion().mSamplesPerSide != Quads + 1) {
            return false;
        }

        const auto& Region{Tile->GetHeightmapRegion()};
        const auto* Texture{Region.mTexture.Get()};
        if (Texture == nullptr) {
            return false;
        }

        const float X{std::clamp(Grid.x - TileX * TileSize, 0.0f, TileSize)};
        const float Y{std::clamp(Grid.y - TileY * TileSize, 0.0f, TileSize)};
        const Uint32 Left{static_cast<Uint32>(X)};
        const Uint32 Top{static_cast<Uint32>(Y)};
        const Uint32 Right{std::min(Quads, Left + 1)};
        const Uint32 Bottom{std::min(Quads, Top + 1)};
        const float UpperHeight{std::lerp(Region.ReadHeight(*Texture, Left, Top), Region.ReadHeight(*Texture, Right, Top), X - Left)};
        const float LowerHeight{std::lerp(Region.ReadHeight(*Texture, Left, Bottom), Region.ReadHeight(*Texture, Right, Bottom), X - Left)};
        const float Height{std::lerp(UpperHeight, LowerHeight, Y - Top)};
        constexpr float QuadSize{Engine::LandscapeQuadSize.GetBase()};
        Point = Tile->GetWorldMatrix().TransformPosition({X * QuadSize, Y * QuadSize, Height + 0.06f});

        return true;
    }

    Engine::ALandscape* FLandscapeWidget::ResolveLandscape(Engine::AActor* Actor) {
        const auto* Proxy{CoreUObject::Cast<Engine::ALandscapeStreamingProxy>(Actor)};

        return Proxy != nullptr ? Proxy->GetLandscapeActor().Get() : CoreUObject::Cast<Engine::ALandscape>(Actor);
    }
}
