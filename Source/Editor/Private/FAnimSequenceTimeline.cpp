/**
 * @file FAnimSequenceTimeline.cpp
 * @brief 시퀀스의 프레임 눈금, 탐색 구간과 재생 조작 UI를 관리합니다.
 * @ingroup Editor
 */

#include "FAnimSequenceTimeline.h"
#include "Core/Literals/UnitLiterals.h"
#include "Core/Types.h"

#include "Viewer/FAnimationViewerContent.h"
#include "Asset/Animation/UAnimSequence.h"
#include "Editor/FEditorAssetCatalog.h"
#include "Core/FilePath.h"
#include "Engine/Animation/UAnimInstance.h"
#include "Engine/AbilitySystem/GA_MeleeAttack.h"
#include "CoreUObject/Reflection/FReflectionRegistry.h"
#include "CoreUObject/Reflection/UClass.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>
#include <imgui.h>
#include <imgui_stdlib.h>
#pragma warning(push, 0)
#include <imgui_neo_sequencer.h>
#pragma warning(pop)

using namespace Core::Literals;

using namespace Editor;

/**
 * @brief 시퀀스의 프레임 눈금, 탐색 구간과 재생 조작 UI를 관리하는 파일 내부 보조 구현입니다.
 */
namespace {

    /**
     * @brief 애니메이션 재생 조작 버튼에 그릴 아이콘 종류입니다.
     * @ingroup Editor
     */
    enum class ETransportIcon {

        /**
         * @brief 시퀀스 시작으로 이동합니다.
         */
        ToStart,

        /**
         * @brief 이전 프레임으로 이동합니다.
         */
        PreviousFrame,

        /**
         * @brief 역방향 재생을 시작합니다.
         */
        PlayReverse,

        /**
         * @brief 현재 시각에서 일시 정지합니다.
         */
        Pause,

        /**
         * @brief 정방향 재생을 시작합니다.
         */
        Play,

        /**
         * @brief 다음 프레임으로 이동합니다.
         */
        NextFrame,

        /**
         * @brief 시퀀스 끝으로 이동합니다.
         */
        ToEnd,

        /**
         * @brief 반복 재생을 전환합니다.
         */
        Loop
    };

    /**
     * @brief 방향과 채움 방식에 맞는 재생 아이콘 삼각형을 그립니다.
     * @param DrawList 도형을 기록할 ImGui 그리기 목록입니다.
     * @param Center 아이콘 또는 카메라 중심 좌표입니다.
     * @param Width 출력 또는 UI 영역의 너비(픽셀)입니다.
     * @param Height 출력 또는 UI 영역의 높이(픽셀)입니다.
     * @param Right 삼각형이 오른쪽을 향하면 true입니다.
     * @param Filled 삼각형 내부를 채울지 여부입니다.
     * @param Color 도형 또는 텍스트의 표시 색상입니다.
     */
    void DrawTriangle(ImDrawList* DrawList, const ImVec2& Center, float Width, float Height, bool Right, bool Filled, ImU32 Color) {
        const float Direction{Right ? 1.0f : -1.0f};
        const ImVec2 A{Center.x + Direction * Width * 0.5f, Center.y};
        const ImVec2 B{Center.x - Direction * Width * 0.5f, Center.y - Height * 0.5f};
        const ImVec2 C{Center.x - Direction * Width * 0.5f, Center.y + Height * 0.5f};

        if (Filled) {
            DrawList->AddTriangleFilled(A, B, C, Color);
        } else {
            DrawList->AddTriangle(A, B, C, Color, 1.5f);
        }
    }

    /**
     * @brief 재생 아이콘의 수직 막대를 그립니다.
     * @param DrawList 도형을 기록할 ImGui 그리기 목록입니다.
     * @param X 에디터 배치의 X 좌표입니다.
     * @param Y 에디터 배치의 Y 좌표입니다.
     * @param Width 출력 또는 UI 영역의 너비(픽셀)입니다.
     * @param Height 출력 또는 UI 영역의 높이(픽셀)입니다.
     * @param Color 도형 또는 텍스트의 표시 색상입니다.
     */
    void DrawBar(ImDrawList* DrawList, float X, float Y, float Width, float Height, ImU32 Color) {
        DrawList->AddRectFilled({X - Width * 0.5f, Y - Height * 0.5f}, {X + Width * 0.5f, Y + Height * 0.5f}, Color);
    }

    /**
     * @brief 재생 조작 종류에 대응하는 벡터 도형 아이콘을 그립니다.
     * @param DrawList 도형을 기록할 ImGui 그리기 목록입니다.
     * @param Icon 리소스가 없을 때 사용할 대체 아이콘 정보입니다.
     * @param Center 아이콘 또는 카메라 중심 좌표입니다.
     * @param Size 출력 또는 표시 영역 크기(픽셀)입니다.
     * @param Color 도형 또는 텍스트의 표시 색상입니다.
     */
    void DrawTransportIcon(ImDrawList* DrawList, ETransportIcon Icon, const ImVec2& Center, float Size, ImU32 Color) {
        const float BarWidth{std::max(1.5f, std::round(Size * 0.14f))};

        switch (Icon) {
        case ETransportIcon::ToStart:
            DrawBar(DrawList, Center.x - Size * 0.38f, Center.y, BarWidth, Size * 0.8f, Color);
            DrawTriangle(DrawList, {Center.x + Size * 0.08f, Center.y}, Size * 0.62f, Size * 0.8f, false, true, Color);
            break;
        case ETransportIcon::PreviousFrame:
            DrawTriangle(DrawList, {Center.x - Size * 0.1f, Center.y}, Size * 0.55f, Size * 0.75f, false, false, Color);
            DrawBar(DrawList, Center.x + Size * 0.32f, Center.y, BarWidth, Size * 0.8f, Color);
            break;
        case ETransportIcon::PlayReverse:
            DrawTriangle(DrawList, Center, Size * 0.7f, Size * 0.85f, false, true, Color);
            break;
        case ETransportIcon::Pause:
            DrawBar(DrawList, Center.x - Size * 0.17f, Center.y, BarWidth * 1.4f, Size * 0.8f, Color);
            DrawBar(DrawList, Center.x + Size * 0.17f, Center.y, BarWidth * 1.4f, Size * 0.8f, Color);
            break;
        case ETransportIcon::Play:
            DrawTriangle(DrawList, Center, Size * 0.7f, Size * 0.85f, true, true, Color);
            break;
        case ETransportIcon::NextFrame:
            DrawBar(DrawList, Center.x - Size * 0.32f, Center.y, BarWidth, Size * 0.8f, Color);
            DrawTriangle(DrawList, {Center.x + Size * 0.1f, Center.y}, Size * 0.55f, Size * 0.75f, true, false, Color);
            break;
        case ETransportIcon::ToEnd:
            DrawTriangle(DrawList, {Center.x - Size * 0.08f, Center.y}, Size * 0.62f, Size * 0.8f, true, true, Color);
            DrawBar(DrawList, Center.x + Size * 0.38f, Center.y, BarWidth, Size * 0.8f, Color);
            break;
        case ETransportIcon::Loop: {
            const float Radius{Size * 0.14f};
            const ImVec2 Minimum{Center.x - Size * 0.42f, Center.y - Size * 0.3f};
            const ImVec2 Maximum{Center.x + Size * 0.42f, Center.y + Size * 0.3f};
            DrawList->PathLineTo({Center.x - Size * 0.05f, Maximum.y});
            DrawList->PathArcTo({Minimum.x + Radius, Maximum.y - Radius}, Radius, (90_deg).GetBase(), (180_deg).GetBase(), 4);
            DrawList->PathArcTo({Minimum.x + Radius, Minimum.y + Radius}, Radius, (180_deg).GetBase(), (270_deg).GetBase(), 4);
            DrawList->PathArcTo({Maximum.x - Radius, Minimum.y + Radius}, Radius, (270_deg).GetBase(), (1_turn).GetBase(), 4);
            DrawList->PathArcTo({Maximum.x - Radius, Maximum.y - Radius}, Radius, (0_rad).GetBase(), (90_deg).GetBase(), 4);
            DrawList->PathLineTo({Center.x + Size * 0.12f, Maximum.y});
            DrawList->PathStroke(Color, 0, std::max(1.5f, Size * 0.11f));
            DrawTriangle(DrawList, {Center.x + Size * 0.02f, Maximum.y}, Size * 0.26f, Size * 0.3f, false, true, Color);
            break;
        }
        }
    }

    /**
     * @brief 재생 조작 아이콘 버튼과 툴팁을 표시합니다.
     * @param Id 조회 또는 변경할 항목 ID입니다.
     * @param Icon 리소스가 없을 때 사용할 대체 아이콘 정보입니다.
     * @param Active 현재 조작 상태를 강조 표시할지 여부입니다.
     * @param Tooltip 버튼에 표시할 마우스 오버 설명입니다.
     * @return 버튼을 눌렀으면 true입니다.
     */
    bool TransportButton(const char* Id, ETransportIcon Icon, bool Active, const char* Tooltip) {
        const float Size{ImGui::GetFrameHeight()};
        const bool Pressed{ImGui::InvisibleButton(Id, {Size, Size})};
        const bool Hovered{ImGui::IsItemHovered()};
        const ImVec2 Minimum{ImGui::GetItemRectMin()};
        const ImVec2 Maximum{ImGui::GetItemRectMax()};
        ImDrawList* DrawList{ImGui::GetWindowDrawList()};

        if (Hovered) {
            DrawList->AddRectFilled(Minimum, Maximum, ImGui::GetColorU32(ImVec4{1.0f, 1.0f, 1.0f, ImGui::IsItemActive() ? 0.16f : 0.08f}), 3.0f);
            ImGui::SetTooltip("%s", Tooltip);
        }

        const ImU32 Color{ImGui::GetColorU32(Active ? ImVec4{0.22f, 0.63f, 1.0f, 1.0f} : Hovered ? ImVec4{1.0f, 1.0f, 1.0f, 1.0f} : ImVec4{0.78f, 0.78f, 0.78f, 1.0f})};
        DrawTransportIcon(DrawList, Icon, {(Minimum.x + Maximum.x) * 0.5f, (Minimum.y + Maximum.y) * 0.5f}, Size * 0.6f, Color);

        return Pressed;
    }

}

FAnimSequenceTimeline::FAnimSequenceTimeline() = default;

FAnimSequenceTimeline::~FAnimSequenceTimeline() = default;

void FAnimSequenceTimeline::Reset(const Asset::UAnimSequence& Sequence) {
    mEndFrame = std::max(static_cast<Int32>(Sequence.GetDataModel().GetNumberOfFrames()), 1);
    ++mSequenceRevision;
    SelectNotify(Sequence, -1);
}

bool FAnimSequenceTimeline::Draw(Viewer::FAnimationViewerContent& Preview, Asset::UAnimSequence& Sequence, const FEditorAssetCatalog* Catalog, const std::function<void(const Core::FString&)>& OpenSound, float Height, bool CanEdit, Core::FString& Error) {
    bool Changed{};
    ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(24, 24, 24, 255));

    if (ImGui::BeginChild("##AnimationTimeline", {0.0f, Height}, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        const float BarHeight{ImGui::GetFrameHeight() + ImGui::GetStyle().WindowPadding.y + ImGui::GetStyle().ItemSpacing.y};
        Changed = DrawNotifyControls(Catalog, OpenSound, Sequence, Preview.GetPosition(), CanEdit, Error);
        const float TimeAreaHeight{std::max(ImGui::GetContentRegionAvail().y - BarHeight - ImGui::GetStyle().ItemSpacing.y, 1.0f)};
        Changed |= DrawTimeArea(Preview, Sequence, TimeAreaHeight, CanEdit, Error);
        DrawTransportBar(Preview, Sequence);
    }

    ImGui::EndChild();
    ImGui::PopStyleColor();

    return Changed;
}

bool FAnimSequenceTimeline::DrawTimeArea(Viewer::FAnimationViewerContent& Preview, Asset::UAnimSequence& Sequence, float Height, bool CanEdit, Core::FString& Error) {
    if (!ImGui::BeginChild("##AnimationTimeArea", {0.0f, Height}, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollWithMouse)) {
        ImGui::EndChild();

        return false;
    }

    bool Changed{};
    const double Rate{Sequence.GetDataModel().GetFrameRate().AsDecimal()};
    const Int32 CurrentFrame{static_cast<Int32>(std::clamp(std::floor(Preview.GetPosition() * Rate + 0.0001), 0.0, static_cast<double>(mEndFrame)))};
    Int32 Frame{CurrentFrame};
    Int32 StartFrame{};
    Int32 EndFrame{mEndFrame};
    const Core::FString Id{std::format("##AnimationSequence{}", mSequenceRevision)};

    ImGui::PushID(this);

    if (ImGui::BeginNeoSequencer(Id.c_str(), &Frame, &StartFrame, &EndFrame, ImVec2{}, ImGuiNeoSequencerFlags_AlwaysShowHeader)) {
        if (ImGui::BeginNeoTimelineEx("Animation")) {
            ImGui::NeoDrawTimelineRect(0, mEndFrame, ImVec4{0.25f, 0.33f, 0.41f, 0.7f});
            ImGui::EndNeoTimeLine();
        }

        Changed = DrawNotifyTrack(Sequence, CanEdit, Error);
        ImGui::EndNeoSequencer();
    }

    ImGui::PopID();

    if (Frame != CurrentFrame && Preview.IsReady()) {
        Preview.Seek(static_cast<double>(std::clamp(Frame, 0, mEndFrame)) / Rate);
    }

    ImGui::EndChild();

    return Changed;
}

bool FAnimSequenceTimeline::DrawNotifyTrack(Asset::UAnimSequence& Sequence, bool CanEdit, Core::FString& Error) {
    if (!CanEdit) {
        mDraggingNotify = false;
    }

    struct FNotifyLane {
        Core::TArray<Int32> Indices;
        float EndX = 0.0f;
    };

    const Asset::FFrameRate& Rate = Sequence.GetDataModel().GetFrameRate();
    const auto& Notifies = Sequence.GetNotifies();
    const double FramesPerSecond = Rate.AsDecimal();
    const float FrameWidth = std::max(ImGui::NeoGetFrameWidth(), 0.001f);
    const float MarkerSpacing = ImGui::GetFrameHeight() + 2.0f * ImGui::GetNeoSequencerStyle().ItemSpacing.y;
    Core::TArray<FNotifyLane> Lanes;
    for (Int32 Index = 0; Index < static_cast<Int32>(Notifies.size()); ++Index) {
        const Asset::FAnimNotifyEvent& Notify = Notifies[Index];
        const float StartX = static_cast<float>(std::round(Notify.mTime * FramesPerSecond)) * FrameWidth;
        const float Duration = static_cast<float>(std::ceil(Notify.mDuration * FramesPerSecond));
        const float EndX = StartX + Duration * FrameWidth + MarkerSpacing;
        Core::TArray<FNotifyLane>::iterator Lane = std::ranges::find_if(Lanes, [StartX](const FNotifyLane& Item) { return Item.EndX <= StartX; });
        if (Lane == Lanes.end()) Lane = Lanes.insert(Lanes.end(), FNotifyLane{});
        Lane->Indices.push_back(Index);
        Lane->EndX = EndX;
    }
    if (Lanes.empty()) Lanes.emplace_back();

    Int32 DragFrame = mNotifyDragStartFrame;
    if (mDraggingNotify) {
        const float Offset = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left).x / mNotifyDragFrameWidth;
        DragFrame = static_cast<Int32>(std::clamp(mNotifyDragStartFrame + std::round(static_cast<double>(Offset)), 0.0, static_cast<double>(mEndFrame)));
    }

    Int32 HoveredNotify = -1;
    Int32 HoveredFrame = 0;
    for (std::size_t LaneIndex = 0; LaneIndex < Lanes.size(); ++LaneIndex) {
        const Core::FString Label = LaneIndex == 0 ? "Notifies" : std::format("Notifies {}", LaneIndex + 1);
        if (!ImGui::BeginNeoTimelineEx(Label.c_str())) continue;

        for (Int32 Index : Lanes[LaneIndex].Indices) {
            const Asset::FAnimNotifyEvent& Notify = Notifies[Index];
            const bool Selected = Index == mSelectedNotify;
            Int32 Frame = Selected && mDraggingNotify ? DragFrame : static_cast<Int32>(std::round(Notify.mTime * FramesPerSecond));
            ImGui::PushID(Index);

            if (Notify.mDuration > 0.0) {
                const Int32 EndFrame = std::min(mEndFrame, Frame + static_cast<Int32>(std::ceil(Notify.mDuration * FramesPerSecond)));
                if (EndFrame > Frame) {
                    ImGui::NeoDrawTimelineRect(Frame, EndFrame, Selected ? ImVec4{1.0f, 0.63f, 0.18f, 0.5f} : ImVec4{0.22f, 0.55f, 1.0f, 0.4f});
                }
            }

            if (Selected) {
                ImGui::PushNeoSequencerStyleColor(ImGuiNeoSequencerCol_Keyframe, IM_COL32(255, 190, 60, 255));
            }

            ImGui::NeoKeyframe(&Frame);
            if (ImGui::IsNeoKeyframeHovered()) {
                HoveredNotify = Index;
                HoveredFrame = Frame;
            }

            if (Selected) {
                ImGui::PopNeoSequencerStyleColor();
            }

            ImGui::PopID();
        }

        ImGui::EndNeoTimeLine();
    }

    if (HoveredNotify >= 0 && !mDraggingNotify && ImGui::IsWindowHovered()) {
        const Asset::FAnimNotifyEvent& Hovered = Notifies[HoveredNotify];
        if (Hovered.mDuration > 0.0) {
            ImGui::SetTooltip("%s | Frame %d (%.3f s)", Hovered.mName.c_str(), HoveredFrame, Hovered.mDuration);
        } else {
            ImGui::SetTooltip("%s | Frame %d", Hovered.mName.c_str(), HoveredFrame);
        }

        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            SelectNotify(Sequence, HoveredNotify);
            mDraggingNotify = CanEdit;
            mNotifyDragStartFrame = HoveredFrame;
            mNotifyDragFrameWidth = FrameWidth;
        }
    }

    if (mDraggingNotify && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        mDraggingNotify = false;

        if (DragFrame != mNotifyDragStartFrame) {
            Asset::FAnimNotifyEvent Notify{ Notifies[mSelectedNotify] };
            Notify.mTime = std::min(Rate.AsSeconds(static_cast<double>(DragFrame)), Sequence.GetPlayLength() - Notify.mDuration);

            return CommitNotify(Sequence, std::move(Notify), true, Error);
        }
    } else if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        mDraggingNotify = false;
    }

    return false;
}

bool FAnimSequenceTimeline::DrawNotifyControls(const FEditorAssetCatalog* Catalog, const std::function<void(const Core::FString&)>& OpenSound, Asset::UAnimSequence& Sequence, double Position, bool CanEdit, Core::FString& Error) {
    const Asset::FFrameRate& Rate{ Sequence.GetDataModel().GetFrameRate() };
    bool Changed{};
    ImGui::BeginDisabled(!CanEdit);

    if (ImGui::Button("+ Notify")) {
        const double Frame{ std::clamp(std::floor(Position * Rate.AsDecimal() + 0.0001), 0.0, static_cast<double>(mEndFrame)) };
        Changed = CommitNotify(Sequence, { "Notify", Rate.AsSeconds(Frame) }, false, Error);
    }

    ImGui::SameLine();
    if (ImGui::Button("+ Notify State") && Sequence.GetPlayLength() > 0.0) {
        const double Duration = std::min(Rate.AsSeconds(5.0), Sequence.GetPlayLength());
        const double Time = std::clamp(Rate.AsSeconds(std::floor(Position * Rate.AsDecimal())), 0.0, Sequence.GetPlayLength() - Duration);
        Changed |= CommitNotify(Sequence, {"NotifyState", Time, Duration}, false, Error);
    }

    const auto& Notifies{ Sequence.GetNotifies() };

    if (!Notifies.empty()) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(std::clamp(ImGui::GetContentRegionAvail().x * 0.4f, 65.0f, 180.0f));
        const char* Current{ mSelectedNotify >= 0 ? Notifies[mSelectedNotify].mName.c_str() : "Select marker" };

        if (ImGui::BeginCombo("##SelectNotify", Current)) {
            for (Int32 Index{}; Index < static_cast<Int32>(Notifies.size()); ++Index) {
                const Asset::FAnimNotifyEvent& Notify{ Notifies[Index] };
                const Core::FString Label{ std::format("{} | Frame {}", Notify.mName, std::round(Notify.mTime * Rate.AsDecimal())) };
                ImGui::PushID(Index);

                if (ImGui::Selectable(Label.c_str(), Index == mSelectedNotify)) {
                    SelectNotify(Sequence, Index);
                }

                ImGui::PopID();
            }

            ImGui::EndCombo();
        }
    }

    if (mSelectedNotify >= 0) {
        ImGui::SameLine();

        if (ImGui::Button("Delete")) {
            auto Edited{ Notifies };
            Edited.erase(Edited.begin() + mSelectedNotify);

            if (Sequence.SetNotifies(std::move(Edited), Error)) {
                SelectNotify(Sequence, -1);
                Changed = true;
            }
        } else {
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Name");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-1.0f);
            ImGui::PushID(mSelectedNotify);

            const bool NameChanged{ ImGui::InputText("##NotifyName", &mNotifyName) };
            const bool NameFinished{ ImGui::IsItemDeactivatedAfterEdit() };
            ImGui::PopID();

            if (NameChanged && mNotifyName.find_first_not_of(" \t") != Core::FString::npos) {
                Asset::FAnimNotifyEvent Notify = Notifies[mSelectedNotify];
                Notify.mName = mNotifyName;
                Changed |= CommitNotify(Sequence, std::move(Notify), true, Error);
            }

            if (NameFinished) {
                SelectNotify(Sequence, mSelectedNotify);
            }
        }
    }

    if (mSelectedNotify >= 0) {
        Asset::FAnimNotifyEvent Notify = Sequence.GetNotifies()[mSelectedNotify];
        Int32 StartFrame = static_cast<Int32>(std::round(Notify.mTime * Rate.AsDecimal()));
        ImGui::SetNextItemWidth(135.0f);
        if (ImGui::InputInt("Start Frame", &StartFrame, 0, 0, ImGuiInputTextFlags_EnterReturnsTrue)) {
            const double Time = Rate.AsSeconds(std::clamp(StartFrame, 0, mEndFrame));
            Notify.mTime = std::min(Time, Sequence.GetPlayLength() - Notify.mDuration);
            Changed |= CommitNotify(Sequence, std::move(Notify), true, Error);
        }
    }

    if (mSelectedNotify >= 0 && Sequence.GetNotifies()[mSelectedNotify].mDuration == 0.0) {
        Asset::FAnimNotifyEvent Notify = Sequence.GetNotifies()[mSelectedNotify];
        const char* ClassLabel = Notify.mNotifyClass.empty() ? "Gameplay event" : Notify.mNotifyClass.c_str();
        if (ImGui::BeginCombo("Notify Class", ClassLabel)) {
            if (ImGui::Selectable("Gameplay event", Notify.mNotifyClass.empty())) {
                Notify.mNotifyClass.clear();
                Notify.mSoundAssets.clear();
                Changed |= CommitNotify(Sequence, Notify, true, Error);
            }
            for (const CoreUObject::UClass* Class : CoreUObject::FReflectionRegistry::GetDerivedClasses(Engine::UAnimNotify::StaticClass())) {
                if (Class->CanCreate() && ImGui::Selectable(Class->GetName().c_str(), Notify.mNotifyClass == Class->GetName())) {
                    Notify.mNotifyClass = Class->GetName();
                    if (!Class->IsChildOf(Engine::UAnimNotify_PlaySound::StaticClass())) Notify.mSoundAssets.clear();
                    Changed |= CommitNotify(Sequence, Notify, true, Error);
                }
            }
            ImGui::EndCombo();
        }

        const CoreUObject::UClass* Class = CoreUObject::FReflectionRegistry::FindClass(Notify.mNotifyClass);
        if (Class && Class->IsChildOf(Engine::UAnimNotify_PlaySound::StaticClass())) {
            if (ImGui::SliderFloat("Volume", &Notify.mSoundVolume, 0.0f, 1.0f, "%.2f")) {
                Changed |= CommitNotify(Sequence, Notify, true, Error);
            }
            for (Int32 Index = 0; Index < static_cast<Int32>(Notify.mSoundAssets.size()); ++Index) {
                ImGui::PushID(Index);
                ImGui::TextUnformatted(Notify.mSoundAssets[Index].c_str());
                ImGui::SameLine();
                if (OpenSound && ImGui::Button("Open Sound")) OpenSound(Notify.mSoundAssets[Index]);
                ImGui::SameLine();
                const bool Remove = ImGui::SmallButton("Remove");
                ImGui::PopID();
                if (Remove) {
                    Notify.mSoundAssets.erase(Notify.mSoundAssets.begin() + Index);
                    Changed |= CommitNotify(Sequence, Notify, true, Error);
                    break;
                }
            }
            if (Catalog && Notify.mSoundAssets.size() < 64 && ImGui::BeginCombo("Sound Asset", "Add Sound")) {
                for (const FEditorAssetEntry& Entry : Catalog->GetEntries()) {
                    if (Entry.GetType() != Asset::EAssetType::Sound) continue;
                    const Core::FString Path = Core::FilePath::ToGenericUtf8(Entry.GetPath());
                    if (std::ranges::find(Notify.mSoundAssets, Path) == Notify.mSoundAssets.end() && ImGui::Selectable(Path.c_str())) {
                        if (Notify.mSoundAssets.empty() && Notify.mName == "Notify") {
                            Notify.mName = Core::FilePath::ToUtf8(Entry.GetPath().stem());
                        }
                        Notify.mSoundAssets.push_back(Path);
                        Changed |= CommitNotify(Sequence, Notify, true, Error);
                        break;
                    }
                }
                ImGui::EndCombo();
            }
        }
    }

    if (mSelectedNotify >= 0 && Sequence.GetNotifies()[mSelectedNotify].mDuration > 0.0) {
        Asset::FAnimNotifyEvent Notify = Sequence.GetNotifies()[mSelectedNotify];
        const double MaxDuration = Sequence.GetPlayLength() - Notify.mTime;
        Int32 Frames = std::max(1, static_cast<Int32>(std::round(Notify.mDuration * Rate.AsDecimal())));
        ImGui::SetNextItemWidth(135.0f);
        if (ImGui::InputInt("Duration (frames)", &Frames)) {
            Notify.mDuration = std::min(Rate.AsSeconds(static_cast<double>(std::max(1, Frames))), MaxDuration);
            Changed |= CommitNotify(Sequence, Notify, true, Error);
        }

        ImGui::SameLine();
        ImGui::SetNextItemWidth(190.0f);
        if (ImGui::BeginCombo("State Class", Notify.mStateClass.empty() ? "Gameplay event" : Notify.mStateClass.c_str())) {
            if (ImGui::Selectable("Gameplay event", Notify.mStateClass.empty())) {
                Notify.mStateClass.clear();
                Notify.mHitComponentName.clear();
                Changed |= CommitNotify(Sequence, Notify, true, Error);
            }
            for (const CoreUObject::UClass* Class : CoreUObject::FReflectionRegistry::GetDerivedClasses(Engine::UAnimNotifyState::StaticClass())) {
                if (Class->CanCreate() && ImGui::Selectable(Class->GetName().c_str(), Notify.mStateClass == Class->GetName())) {
                    Notify.mStateClass = Class->GetName();
                    Notify.mHitComponentName.clear();
                    Changed |= CommitNotify(Sequence, Notify, true, Error);
                }
            }
            ImGui::EndCombo();
        }

        const CoreUObject::UClass* StateClass = CoreUObject::FReflectionRegistry::FindClass(Notify.mStateClass);
        const bool IsMeleeHit = StateClass != nullptr && StateClass->IsChildOf(Engine::UAnimNotifyState_MeleeHit::StaticClass());
        if (IsMeleeHit || Notify.mStateClass == Engine::UAnimNotifyState_Grab::StaticClass()->GetName()) {
            ImGui::PushID(mSelectedNotify);
            Core::FString AbilityTag = Notify.mSourceAbilityTag;
            ImGui::SetNextItemWidth(340.0f);
            if (IsMeleeHit && ImGui::InputText("Source Ability Tag", &AbilityTag, ImGuiInputTextFlags_EnterReturnsTrue)) {
                if (AbilityTag.empty() || Engine::FGameplayTag::Find(AbilityTag).IsValid()) {
                    Notify.mSourceAbilityTag = std::move(AbilityTag);
                    Changed |= CommitNotify(Sequence, Notify, true, Error);
                } else {
                    Error = "Unknown gameplay tag: " + AbilityTag;
                }
            }

            Core::FString HitComponentName = Notify.mHitComponentName.empty() ? "WeaponOverlapBox" : Notify.mHitComponentName;
            const float LabelWidth = ImGui::CalcTextSize("Hit Component").x + ImGui::GetStyle().ItemInnerSpacing.x;
            ImGui::SetNextItemWidth(std::clamp(ImGui::GetContentRegionAvail().x - LabelWidth, 1.0f, 340.0f));
            if (ImGui::InputText("Hit Component", &HitComponentName, ImGuiInputTextFlags_EnterReturnsTrue)) {
                Notify.mHitComponentName = HitComponentName == "WeaponOverlapBox" ? Core::FString{} : std::move(HitComponentName);
                Changed |= CommitNotify(Sequence, Notify, true, Error);
            }
            if (IsMeleeHit) {
                float DamageRatio = Notify.mDamageRatio;
                ImGui::SetNextItemWidth(135.0f);
                if (ImGui::InputFloat("Damage Ratio", &DamageRatio, 0.0f, 0.0f, "%.2f", ImGuiInputTextFlags_EnterReturnsTrue)) {
                    Notify.mDamageRatio = std::max(0.0f, DamageRatio);
                    Changed |= CommitNotify(Sequence, Notify, true, Error);
                }
            }
            ImGui::PopID();
        }
    }

    ImGui::EndDisabled();

    return Changed;
}

void FAnimSequenceTimeline::SelectNotify(const Asset::UAnimSequence& Sequence, Int32 Index) {
    mDraggingNotify = false;
    mSelectedNotify = Index;
    mNotifyName = Index >= 0 ? Sequence.GetNotifies()[Index].mName : Core::FString{};
}

bool FAnimSequenceTimeline::CommitNotify(Asset::UAnimSequence& Sequence, Asset::FAnimNotifyEvent Notify, bool Replace, Core::FString& Error) {
    auto Notifies{ Sequence.GetNotifies() };
    Int32 Index{ mSelectedNotify };

    if (Replace && Notifies[Index].mTime == Notify.mTime) {
        Notifies[Index] = std::move(Notify);
    } else {
        if (Replace) {
            Notifies.erase(Notifies.begin() + Index);
        }

        const auto Position{ std::ranges::upper_bound(Notifies, Notify.mTime, {}, &Asset::FAnimNotifyEvent::mTime) };
        Index = static_cast<Int32>(Position - Notifies.begin());
        Notifies.insert(Position, std::move(Notify));
    }

    if (!Sequence.SetNotifies(std::move(Notifies), Error)) {
        return false;
    }

    SelectNotify(Sequence, Index);

    return true;
}

void FAnimSequenceTimeline::StepFrame(Viewer::FAnimationViewerContent& Preview, const Asset::UAnimSequence& Sequence, Int32 Direction) {
    const double Rate{Sequence.GetDataModel().GetFrameRate().AsDecimal()};
    const double Frame{Preview.GetPosition() * Rate};
    const double Next{Direction < 0 ? std::ceil(Frame - 0.00001) - 1.0 : std::floor(Frame + 0.00001) + 1.0};

    Preview.Seek(Next / Rate);
}

void FAnimSequenceTimeline::DrawTransportBar(Viewer::FAnimationViewerContent& Preview, const Asset::UAnimSequence& Sequence) {
    const ImGuiStyle& Style{ImGui::GetStyle()};
    const float Height{ImGui::GetFrameHeight() + Style.WindowPadding.y};
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{Style.WindowPadding.x, Style.WindowPadding.y * 0.5f});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2{2.0f, Style.ItemSpacing.y});

    if (ImGui::BeginChild("##AnimationTransport", {0.0f, Height}, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        const float Width{ImGui::GetContentRegionAvail().x};
        const float StartX{ImGui::GetCursorPosX()};
        const float RowY{ImGui::GetCursorPosY()};
        const double Time{Preview.GetPosition()};
        const double Rate{Sequence.GetDataModel().GetFrameRate().AsDecimal()};
        const Int32 Frame{static_cast<Int32>(std::floor(Time * Rate + 0.0001))};

        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%d / %u  (%.3fs)", Frame, Sequence.GetDataModel().GetNumberOfFrames(), Time);

        const bool Reverse{Preview.IsPlaying() && Preview.GetPlayRate() < 0.0f};
        const bool Forward{Preview.IsPlaying() && !Reverse};
        const float ButtonsWidth{ImGui::GetFrameHeight() * 7.0f + ImGui::GetStyle().ItemSpacing.x * 6.0f};

        ImGui::SameLine();
        ImGui::SetCursorPos({StartX + std::max((Width - ButtonsWidth) * 0.5f, 0.0f), RowY});
        ImGui::BeginDisabled(!Preview.IsReady());

        if (TransportButton("##ToStart", ETransportIcon::ToStart, false, "To Start (Home)")) {
            Preview.Seek(0.0);
        }

        ImGui::SameLine();

        if (TransportButton("##PreviousFrame", ETransportIcon::PreviousFrame, false, "Previous Frame (Left)")) {
            StepFrame(Preview, Sequence, -1);
        }

        ImGui::SameLine();

        if (TransportButton("##Reverse", Reverse ? ETransportIcon::Pause : ETransportIcon::PlayReverse, Reverse, Reverse ? "Pause (Space)" : "Play Reverse")) {
            if (Reverse) {
                Preview.Pause();
            } else {
                Preview.SetPlayRate(-std::max(std::abs(Preview.GetPlayRate()), 0.1f));
                Preview.Play();
            }
        }

        ImGui::SameLine();

        if (TransportButton("##Play", Forward ? ETransportIcon::Pause : ETransportIcon::Play, Forward, Forward ? "Pause (Space)" : "Play Forward")) {
            if (Forward) {
                Preview.Pause();
            } else {
                Preview.SetPlayRate(std::max(std::abs(Preview.GetPlayRate()), 0.1f));
                Preview.Play();
            }
        }

        ImGui::SameLine();

        if (TransportButton("##NextFrame", ETransportIcon::NextFrame, false, "Next Frame (Right)")) {
            StepFrame(Preview, Sequence, 1);
        }

        ImGui::SameLine();

        if (TransportButton("##ToEnd", ETransportIcon::ToEnd, false, "To End (End)")) {
            Preview.Seek(Sequence.GetPlayLength());
        }

        ImGui::EndDisabled();
        ImGui::SameLine();

        if (TransportButton("##Loop", ETransportIcon::Loop, Preview.IsLooping(), Preview.IsLooping() ? "Loop: On" : "Loop: Off")) {
            Preview.SetLooping(!Preview.IsLooping());
        }

        const float Speed{std::abs(Preview.GetPlayRate())};
        const Core::FString SpeedLabel{Speed < 1.0f ? std::format("x{:.2g}", Speed) : std::format("x{:.1f}", Speed)};
        const float ComboWidth{ImGui::CalcTextSize("x0.25").x + ImGui::GetFrameHeight() + Style.FramePadding.x * 2.0f};

        ImGui::SameLine();
        ImGui::SetCursorPos({StartX + std::max(Width - ComboWidth, 0.0f), RowY});
        ImGui::SetNextItemWidth(ComboWidth);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4{0.0f, 0.0f, 0.0f, 0.0f});
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{0.0f, 0.0f, 0.0f, 0.0f});

        if (ImGui::BeginCombo("##Speed", SpeedLabel.c_str())) {
            for (const float Candidate : Core::TStaticArray<float, 6>{0.1f, 0.25f, 0.5f, 1.0f, 1.5f, 2.0f}) {
                const Core::FString Label{Candidate < 1.0f ? std::format("x{:.2g}", Candidate) : std::format("x{:.1f}", Candidate)};
                const bool Selected{Candidate == Speed};

                if (ImGui::Selectable(Label.c_str(), Selected)) {
                    Preview.SetPlayRate(Preview.GetPlayRate() < 0.0f ? -Candidate : Candidate);
                }

                if (Selected) {
                    ImGui::SetItemDefaultFocus();
                }
            }

            ImGui::EndCombo();
        }

        ImGui::PopStyleColor(2);

        if (ImGui::IsItemHovered()) {
            ImGui::SetTooltip("Play Speed");
        }
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
}
