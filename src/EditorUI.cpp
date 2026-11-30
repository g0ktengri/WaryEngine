#include "EditorUI.h"
#include "EditorIcons.h"
#include "imgui.h"
#include "imgui_internal.h" // DockBuilder* & TabBar API on docking branch
#include "imgui_impl_sdl2.h"
#include "imgui_impl_opengl3.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace {

using EditorIcons::Icon;

constexpr float kPi = 3.14159265358979323846f;
constexpr float kRadToDeg = 180.0f / kPi;
constexpr float kDegToRad = kPi / 180.0f;
constexpr size_t kMaxUndoDepth = 50;
constexpr float kTopToolbarHeight = 46.0f;

// High-Contrast Medium-Dark Studio Gray Palette (Unity Pro / Blender 4.x / Photoshop Studio Gray)
const ImVec4 kCanvasBg      = ImVec4(0.137f, 0.149f, 0.173f, 1.00f); // #23262C Docking / gutter / frame bg
const ImVec4 kPanelBg       = ImVec4(0.184f, 0.200f, 0.231f, 1.00f); // #2F333B Panel & menu bar surface
const ImVec4 kBarBg         = ImVec4(0.220f, 0.235f, 0.275f, 1.00f); // #383C46 Top bar / strips / active title bars
const ImVec4 kCardBg        = ImVec4(0.235f, 0.255f, 0.294f, 1.00f); // #3C414B Elevated cards & modals
const ImVec4 kCardBorder    = ImVec4(0.357f, 0.384f, 0.447f, 1.00f); // #5B6272 Crisp 1px card border
const ImVec4 kInputBg       = ImVec4(0.145f, 0.161f, 0.188f, 1.00f); // #252930 Recessed inputs / lists / code
const ImVec4 kInputBorder   = ImVec4(0.345f, 0.373f, 0.439f, 1.00f); // #585F70 Crisp 1px input border
const ImVec4 kHairline      = ImVec4(0.322f, 0.345f, 0.400f, 1.00f); // #525866 Crisp 1px panel/section borders
const ImVec4 kTextPrimary   = ImVec4(0.949f, 0.957f, 0.973f, 1.00f); // #F2F4F8 Bright primary text
const ImVec4 kTextSecondary = ImVec4(0.710f, 0.737f, 0.788f, 1.00f); // #B5BCC9 Lifted readable hints & counts

// 3-Tier Architectural Solid Button Palette (0px sharp square corners, crisp 1px borders, zero neon)
const ImVec4 kBtnSecBg      = ImVec4(0.278f, 0.302f, 0.353f, 1.00f); // #474D5A Tactile secondary button
const ImVec4 kBtnSecHover   = ImVec4(0.333f, 0.361f, 0.420f, 1.00f); // #555C6B
const ImVec4 kBtnSecActive  = ImVec4(0.243f, 0.263f, 0.310f, 1.00f); // #3E434F
const ImVec4 kBtnSecBorder  = ImVec4(0.416f, 0.447f, 0.522f, 1.00f); // #6A7285
const ImVec4 kBtnSecText    = ImVec4(0.957f, 0.965f, 0.980f, 1.00f); // #F4F6FA

// Calm Muted Sage Play Button (zero neon green)
const ImVec4 kBtnPlayBg     = ImVec4(0.212f, 0.478f, 0.353f, 1.00f); // #367A5A
const ImVec4 kBtnPlayHover  = ImVec4(0.255f, 0.561f, 0.416f, 1.00f); // #418F6A
const ImVec4 kBtnPlayDark   = ImVec4(0.169f, 0.388f, 0.286f, 1.00f); // #2B6349
const ImVec4 kBtnPlayBorder = ImVec4(0.349f, 0.659f, 0.510f, 1.00f); // #59A882

// Calm Muted Bronze Pause Button (zero neon orange)
const ImVec4 kBtnPauseBg     = ImVec4(0.549f, 0.447f, 0.259f, 1.00f); // #8C7242
const ImVec4 kBtnPauseHover  = ImVec4(0.631f, 0.518f, 0.306f, 1.00f); // #A1844E
const ImVec4 kBtnPauseDark   = ImVec4(0.451f, 0.365f, 0.212f, 1.00f); // #735D36
const ImVec4 kBtnPauseBorder = ImVec4(0.729f, 0.612f, 0.392f, 1.00f); // #BA9C64

// Distinct Solid Slate Stop Button (NOT red!)
const ImVec4 kBtnStopBg     = ImVec4(0.322f, 0.345f, 0.400f, 1.00f); // #525866
const ImVec4 kBtnStopHover  = ImVec4(0.384f, 0.412f, 0.478f, 1.00f); // #62697A
const ImVec4 kBtnStopActive = ImVec4(0.271f, 0.290f, 0.341f, 1.00f); // #454A57
const ImVec4 kBtnStopBorder = ImVec4(0.478f, 0.510f, 0.588f, 1.00f); // #7A8296
const ImVec4 kBtnStopText   = ImVec4(0.957f, 0.965f, 0.980f, 1.00f); // #F4F6FA

// Restrained Destructive Crimson — ONLY for Delete Object, Clear All Tiles, Console/Script Error!
const ImVec4 kBtnDangerBg     = ImVec4(0.651f, 0.220f, 0.220f, 1.00f); // #A63838
const ImVec4 kBtnDangerHov    = ImVec4(0.741f, 0.267f, 0.267f, 1.00f); // #BD4444
const ImVec4 kBtnDangerDark   = ImVec4(0.541f, 0.180f, 0.180f, 1.00f); // #8A2E2E
const ImVec4 kBtnDangerBorder = ImVec4(0.831f, 0.357f, 0.357f, 1.00f); // #D45B5B

// Calm Steel-Blue Primary / Active Toggle (zero neon blue)
const ImVec4 kToggleBlueBg     = ImVec4(0.282f, 0.463f, 0.639f, 1.00f); // #4876A3
const ImVec4 kToggleBlueHov    = ImVec4(0.337f, 0.533f, 0.722f, 1.00f); // #5688B8
const ImVec4 kToggleBlueDrk    = ImVec4(0.235f, 0.400f, 0.561f, 1.00f); // #3C668F
const ImVec4 kToggleBlueBorder = ImVec4(0.451f, 0.635f, 0.812f, 1.00f); // #73A2CF

// Lifted Desaturated Studio Semantic Tints (high contrast on #2F333B / #3C414B, zero neon)
const ImVec4 kPrefabSteel   = ImVec4(0.545f, 0.722f, 0.890f, 1.00f); // #8BB8E3
const ImVec4 kAxisXColor    = ImVec4(0.510f, 0.306f, 0.306f, 1.00f); // #824E4E lifted matte clay
const ImVec4 kAxisYColor    = ImVec4(0.298f, 0.478f, 0.357f, 1.00f); // #4C7A5B lifted matte moss
const ImVec4 kGoldBadge     = ImVec4(0.871f, 0.757f, 0.451f, 1.00f); // #DEC173 muted warm gold
const ImVec4 kSageTint      = ImVec4(0.541f, 0.769f, 0.639f, 1.00f); // #8AC4A3 soft sage
const ImVec4 kSteelText     = ImVec4(0.576f, 0.722f, 0.859f, 1.00f); // #93B8DB soft steel
const ImVec4 kWarnAmber     = ImVec4(0.871f, 0.725f, 0.451f, 1.00f); // #DEB973 muted amber
const ImVec4 kErrCrimson    = ImVec4(0.890f, 0.482f, 0.482f, 1.00f); // #E37B7B restrained error text
const ImVec4 kPlotSteel     = ImVec4(0.486f, 0.655f, 0.816f, 1.00f); // #7CA7D0 profiler sparkline
const ImVec4 kFpsNeutralTxt = ImVec4(0.910f, 0.925f, 0.957f, 1.00f); // #E8ECF4 calm crisp FPS readout

struct SolidBtnStyle {
    ImVec4 bg;
    ImVec4 hover;
    ImVec4 active;
    ImVec4 border;
    ImVec4 text;
    bool semibold = true;
};

SolidBtnStyle SecondaryStyle() {
    return {kBtnSecBg, kBtnSecHover, kBtnSecActive, kBtnSecBorder, kBtnSecText, false};
}

SolidBtnStyle PrimaryStyle(const ImVec4& accent, const ImVec4& hover, const ImVec4& dark) {
    const ImVec4 border(std::min(1.0f, accent.x + 0.169f),
                        std::min(1.0f, accent.y + 0.172f),
                        std::min(1.0f, accent.z + 0.173f), 1.00f);
    return {accent, hover, dark, border, ImVec4(1.000f, 1.000f, 1.000f, 1.00f), true};
}

SolidBtnStyle EmeraldStyle() {
    return {kBtnPlayBg, kBtnPlayHover, kBtnPlayDark, kBtnPlayBorder, ImVec4(1.000f, 1.000f, 1.000f, 1.00f), true};
}

SolidBtnStyle AmberStyle() {
    return {kBtnPauseBg, kBtnPauseHover, kBtnPauseDark, kBtnPauseBorder, ImVec4(1.000f, 1.000f, 1.000f, 1.00f), true};
}

SolidBtnStyle StopButtonStyle() {
    return {kBtnStopBg, kBtnStopHover, kBtnStopActive, kBtnStopBorder, kBtnStopText, true};
}

SolidBtnStyle DangerStyle() {
    return {kBtnDangerBg, kBtnDangerHov, kBtnDangerDark, kBtnDangerBorder, ImVec4(1.000f, 1.000f, 1.000f, 1.00f), true};
}

SolidBtnStyle ActiveToggleBlueStyle() {
    return {kToggleBlueBg, kToggleBlueHov, kToggleBlueDrk, kToggleBlueBorder, ImVec4(1.000f, 1.000f, 1.000f, 1.00f), true};
}

SolidBtnStyle ActiveToggleGreenStyle() {
    return {kBtnPlayBg, kBtnPlayHover, kBtnPlayDark, kBtnPlayBorder, ImVec4(1.000f, 1.000f, 1.000f, 1.00f), true};
}

// Sharp 0px architectural solid button with crisp 1px border, pixel-snapped optional vector icon, and centered label
bool DrawSolidButton(const char* label,
                     const char* id,
                     ImVec2 size,
                     const SolidBtnStyle& st,
                     ImFont* fontSemibold,
                     Icon icon = Icon::None,
                     float iconSize = 12.0f) {
    if (st.semibold && fontSemibold) ImGui::PushFont(fontSemibold);

    const bool hasIcon = (icon != Icon::None);
    const bool hasLabel = (label && label[0] != '\0');
    const ImVec2 textSz = hasLabel ? ImGui::CalcTextSize(label) : ImVec2(0.0f, 0.0f);
    const float iconGap = (hasIcon && hasLabel) ? ((iconSize <= 11.0f) ? 4.0f : 5.0f) : 0.0f;
    const float contentW = (hasIcon ? iconSize : 0.0f) + iconGap + textSz.x;
    const float autoW = contentW + 16.0f;
    const float autoH = std::max(ImGui::GetFrameHeight(), textSz.y + 8.0f);
    const ImVec2 btnSz(size.x > 0.0f ? size.x : (size.x < 0.0f ? size.x : autoW),
                       size.y > 0.0f ? size.y : autoH);

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_Button, st.bg);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, st.hover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, st.active);
    ImGui::PushStyleColor(ImGuiCol_Border, st.border);
    ImGui::PushStyleColor(ImGuiCol_Text, st.text);

    bool clicked = false;
    if (!hasIcon) {
        std::string full = std::string(hasLabel ? label : "") + "##" + id;
        clicked = ImGui::Button(full.c_str(), btnSz);
    } else {
        const ImVec2 pMin = ImGui::GetCursorScreenPos();
        std::string full = std::string("##") + id;
        clicked = ImGui::Button(full.c_str(), btnSz);
        const ImVec2 pMax = ImGui::GetItemRectMax();
        const float actualW = pMax.x - pMin.x;
        const float actualH = pMax.y - pMin.y;
        const float startX = std::floor(pMin.x + std::max(4.0f, (actualW - contentW) * 0.5f));
        const float midY = std::floor((pMin.y + pMax.y) * 0.5f);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImU32 fg = ImGui::GetColorU32(st.text);

        EditorIcons::DrawIcon(dl, icon, ImVec2(startX + iconSize * 0.5f, midY), iconSize, fg);
        if (hasLabel) {
            dl->AddText(ImVec2(startX + iconSize + iconGap, std::floor(pMin.y + (actualH - textSz.y) * 0.5f)), fg, label);
        }
    }

    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(2);
    if (st.semibold && fontSemibold) ImGui::PopFont();
    return clicked;
}

// Recessed search box with embedded pixel-snapped magnifying glass on left and crisp [Close] clear button
bool DrawSearchInput(const char* id,
                     const char* hint,
                     char* buf,
                     size_t bufSize,
                     float width,
                     ImFont* fontSemibold) {
    const bool hasText = (buf && buf[0] != '\0');
    const float clearW = hasText ? 26.0f : 0.0f;
    const float avail = (width < 0.0f) ? ImGui::GetContentRegionAvail().x : width;
    const float inputW = std::max(50.0f, avail - (clearW > 0.0f ? clearW + 4.0f : 0.0f));
    const ImVec2 startPos = ImGui::GetCursorScreenPos();

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(24.0f, ImGui::GetStyle().FramePadding.y));
    ImGui::SetNextItemWidth(inputW);
    const bool changed = ImGui::InputTextWithHint(id, hint, buf, bufSize);
    const ImVec2 rMin = ImGui::GetItemRectMin();
    const ImVec2 rMax = ImGui::GetItemRectMax();
    ImGui::PopStyleVar();

    (void)startPos;
    const float midY = std::floor((rMin.y + rMax.y) * 0.5f);
    EditorIcons::DrawIcon(ImGui::GetWindowDrawList(), Icon::Search,
                          ImVec2(std::floor(rMin.x + 12.0f), midY), 11.0f, ImGui::GetColorU32(kTextSecondary));

    if (hasText) {
        ImGui::SameLine(0.0f, 4.0f);
        std::string clrId = std::string("Clr_") + id;
        if (DrawSolidButton("", clrId.c_str(), ImVec2(clearW, rMax.y - rMin.y), SecondaryStyle(), fontSemibold, Icon::Close, 10.0f)) {
            buf[0] = '\0';
            return true;
        }
    }
    return changed;
}

// Strict 2-column Inspector property row: fixed left label column + aligned right control column
float BeginPropRow(const char* label, float labelW = 92.0f) {
    const float startX = ImGui::GetCursorPosX();
    const float startY = ImGui::GetCursorPosY();
    const float frameH = ImGui::GetFrameHeight();
    const float textH = ImGui::GetTextLineHeight();
    const float availW = ImGui::GetContentRegionAvail().x;
    const float actualLabelW = std::min(labelW, std::max(56.0f, availW * 0.40f));
    const float ctrlW = std::max(60.0f, availW - actualLabelW - 6.0f);

    ImGui::SetCursorPosY(startY + std::floor((frameH - textH) * 0.5f));
    ImGui::TextColored(kTextSecondary, "%s", label);
    ImGui::SameLine();
    ImGui::SetCursorPos(ImVec2(startX + actualLabelW + 6.0f, startY));
    ImGui::SetNextItemWidth(ctrlW);
    return ctrlW;
}

const char* EditorThemeDisplayName(ThemeAccent accent) {
    switch (accent) {
        case ThemeAccent::Crimson: return "Graphite Slate";
        case ThemeAccent::Cobalt:  return "Steel Blue";
        case ThemeAccent::Emerald: return "Muted Sage";
        case ThemeAccent::Violet:  return "Dusty Indigo";
        case ThemeAccent::Amber:   return "Warm Bronze";
    }
    return "Steel Blue";
}

void GetThemeAccentPalette(ThemeAccent accent,
                           ImVec4& mainCol,
                           ImVec4& hoverCol,
                           ImVec4& darkCol,
                           ImVec4& borderCol,
                           ImVec4& brightCol) {
    switch (accent) {
        case ThemeAccent::Crimson:
            // Legacy enum 0 mapped to lifted Graphite Slate — red NEVER leaks as a general UI accent!
            mainCol   = ImVec4(0.369f, 0.404f, 0.471f, 1.00f); // #5E6778
            hoverCol  = ImVec4(0.431f, 0.471f, 0.549f, 1.00f); // #6E788C
            darkCol   = ImVec4(0.310f, 0.341f, 0.400f, 1.00f); // #4F5766
            borderCol = ImVec4(0.522f, 0.565f, 0.651f, 1.00f); // #8590A6
            brightCol = ImVec4(0.659f, 0.702f, 0.780f, 1.00f); // #A8B3C7
            break;
        case ThemeAccent::Cobalt:
            // Default lifted calm Steel Blue
            mainCol   = ImVec4(0.282f, 0.463f, 0.639f, 1.00f); // #4876A3
            hoverCol  = ImVec4(0.337f, 0.533f, 0.722f, 1.00f); // #5688B8
            darkCol   = ImVec4(0.235f, 0.400f, 0.561f, 1.00f); // #3C668F
            borderCol = ImVec4(0.451f, 0.635f, 0.812f, 1.00f); // #73A2CF
            brightCol = ImVec4(0.392f, 0.584f, 0.769f, 1.00f); // #6495C4
            break;
        case ThemeAccent::Emerald:
            // Lifted calm Muted Sage
            mainCol   = ImVec4(0.212f, 0.478f, 0.353f, 1.00f); // #367A5A
            hoverCol  = ImVec4(0.255f, 0.561f, 0.416f, 1.00f); // #418F6A
            darkCol   = ImVec4(0.169f, 0.388f, 0.286f, 1.00f); // #2B6349
            borderCol = ImVec4(0.349f, 0.659f, 0.510f, 1.00f); // #59A882
            brightCol = ImVec4(0.431f, 0.722f, 0.580f, 1.00f); // #6EB894
            break;
        case ThemeAccent::Violet:
            // Lifted calm Dusty Indigo
            mainCol   = ImVec4(0.365f, 0.396f, 0.600f, 1.00f); // #5D6599
            hoverCol  = ImVec4(0.431f, 0.467f, 0.690f, 1.00f); // #6E77B0
            darkCol   = ImVec4(0.302f, 0.329f, 0.510f, 1.00f); // #4D5482
            borderCol = ImVec4(0.514f, 0.549f, 0.769f, 1.00f); // #838CC4
            brightCol = ImVec4(0.604f, 0.639f, 0.851f, 1.00f); // #9AA3D9
            break;
        case ThemeAccent::Amber:
            // Lifted calm Warm Bronze
            mainCol   = ImVec4(0.549f, 0.447f, 0.259f, 1.00f); // #8C7242
            hoverCol  = ImVec4(0.631f, 0.518f, 0.306f, 1.00f); // #A1844E
            darkCol   = ImVec4(0.451f, 0.365f, 0.212f, 1.00f); // #735D36
            borderCol = ImVec4(0.729f, 0.612f, 0.392f, 1.00f); // #BA9C64
            brightCol = ImVec4(0.812f, 0.686f, 0.463f, 1.00f); // #CFAF76
            break;
    }
}

void PushUndo(std::vector<std::vector<EntitySnapshot>>& undoStack,
              std::vector<std::vector<EntitySnapshot>>& redoStack,
              const std::vector<EntitySnapshot>& snapshot) {
    undoStack.push_back(snapshot);
    if (undoStack.size() > kMaxUndoDepth) {
        undoStack.erase(undoStack.begin());
    }
    redoStack.clear();
}

std::string ToLowerCopy(const std::string& input) {
    std::string out = input;
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return out;
}

bool ContainsCaseInsensitive(const std::string& haystack, const char* needle) {
    if (!needle || needle[0] == '\0') {
        return true;
    }
    return ToLowerCopy(haystack).find(ToLowerCopy(needle)) != std::string::npos;
}

std::string FileBasename(const std::string& path, const char* fallback = "untitled") {
    if (path.empty()) {
        return fallback;
    }
    std::filesystem::path p(path);
    std::string fn = p.filename().string();
    return fn.empty() ? path : fn;
}

std::string ResolveBottomTabWindowName(const std::string& tabName) {
    const std::string lower = ToLowerCopy(tabName);
    if (lower == "assets" || lower == "asset" || lower == "asset browser" || lower == "assetbrowser" || lower == "project") {
        return "Assets";
    }
    if (lower == "console" || lower == "log" || lower == "logs") {
        return "Console";
    }
    if (lower == "animation" || lower == "timeline" || lower == "anim") {
        return "Animation";
    }
    if (lower == "tilemap" || lower == "tile" || lower == "palette") {
        return "Tilemap";
    }
    if (lower == "script" || lower == "script editor" || lower == "code") {
        return "Script Editor";
    }
    if (lower == "profiler" || lower == "stats" || lower == "perf") {
        return "Profiler";
    }
    return tabName;
}

const char* LayoutPresetName(LayoutPreset preset) {
    switch (preset) {
        case LayoutPreset::Default:      return "Default";
        case LayoutPreset::DualViewport: return "Split Scene + Game";
        case LayoutPreset::Animation:    return "Animation";
        case LayoutPreset::Scripting:    return "Scripting";
    }
    return "Default";
}

float GameAspectRatioValue(GameAspect aspect) {
    switch (aspect) {
        case GameAspect::Free:        return 0.0f;
        case GameAspect::Aspect16x9:  return 16.0f / 9.0f;
        case GameAspect::Aspect16x10: return 16.0f / 10.0f;
        case GameAspect::Aspect4x3:   return 4.0f / 3.0f;
        case GameAspect::Aspect9x16:  return 9.0f / 16.0f;
    }
    return 0.0f;
}

void BuildDockLayout(ImGuiID dockspaceId, float dockW, float dockH, LayoutPreset preset, bool useFBO) {
    const float safeW = std::max(dockW, 1.0f);
    const float safeH = std::max(dockH, 1.0f);

    ImGuiDockNodeFlags rootFlags = static_cast<ImGuiDockNodeFlags>(ImGuiDockNodeFlags_DockSpace);
    if (!useFBO) {
        rootFlags = static_cast<ImGuiDockNodeFlags>(
            static_cast<int>(rootFlags) | static_cast<int>(ImGuiDockNodeFlags_PassthruCentralNode));
    }

    ImGui::DockBuilderAddNode(dockspaceId, rootFlags);
    ImGui::DockBuilderSetNodeSize(dockspaceId, ImVec2(safeW, safeH));

    ImGuiID centerId = dockspaceId;

    if (preset == LayoutPreset::DualViewport) {
        ImGuiID leftId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Left, 0.18f, nullptr, &centerId);
        ImGuiID rightId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Right, 0.305f, nullptr, &centerId);
        ImGuiID bottomId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Down, 0.27f, nullptr, &centerId);
        ImGuiID gameId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Right, 0.50f, nullptr, &centerId);

        ImGui::DockBuilderDockWindow("Hierarchy", leftId);
        ImGui::DockBuilderDockWindow("Inspector", rightId);
        ImGui::DockBuilderDockWindow("Scene", centerId);
        ImGui::DockBuilderDockWindow("Game", gameId);
        ImGui::DockBuilderDockWindow("Assets", bottomId);
        ImGui::DockBuilderDockWindow("Console", bottomId);
        ImGui::DockBuilderDockWindow("Animation", bottomId);
        ImGui::DockBuilderDockWindow("Tilemap", bottomId);
        ImGui::DockBuilderDockWindow("Script Editor", bottomId);
        ImGui::DockBuilderDockWindow("Profiler", bottomId);
    } else if (preset == LayoutPreset::Animation) {
        ImGuiID leftId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Left, 0.18f, nullptr, &centerId);
        ImGuiID rightId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Right, 0.293f, nullptr, &centerId);
        ImGuiID bottomId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Down, 0.34f, nullptr, &centerId);
        ImGuiID topRightId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Right, 0.46f, nullptr, &centerId);

        ImGui::DockBuilderDockWindow("Hierarchy", leftId);
        ImGui::DockBuilderDockWindow("Inspector", rightId);
        ImGui::DockBuilderDockWindow("Scene", centerId);
        ImGui::DockBuilderDockWindow("Game", topRightId);
        ImGui::DockBuilderDockWindow("Script Editor", topRightId);
        ImGui::DockBuilderDockWindow("Animation", bottomId);
        ImGui::DockBuilderDockWindow("Assets", bottomId);
        ImGui::DockBuilderDockWindow("Console", bottomId);
        ImGui::DockBuilderDockWindow("Tilemap", bottomId);
        ImGui::DockBuilderDockWindow("Profiler", bottomId);
    } else if (preset == LayoutPreset::Scripting) {
        ImGuiID leftId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Left, 0.18f, nullptr, &centerId);
        ImGuiID rightId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Right, 0.293f, nullptr, &centerId);
        ImGuiID bottomId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Down, 0.27f, nullptr, &centerId);
        ImGuiID scriptId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Right, 0.48f, nullptr, &centerId);

        ImGui::DockBuilderDockWindow("Hierarchy", leftId);
        ImGui::DockBuilderDockWindow("Inspector", rightId);
        ImGui::DockBuilderDockWindow("Scene", centerId);
        ImGui::DockBuilderDockWindow("Game", centerId);
        ImGui::DockBuilderDockWindow("Script Editor", scriptId);
        ImGui::DockBuilderDockWindow("Console", bottomId);
        ImGui::DockBuilderDockWindow("Assets", bottomId);
        ImGui::DockBuilderDockWindow("Animation", bottomId);
        ImGui::DockBuilderDockWindow("Tilemap", bottomId);
        ImGui::DockBuilderDockWindow("Profiler", bottomId);
    } else {
        // Default Calm Studio Workspace: Left 20% Hierarchy, Right 27% Inspector, Center Top 73% Scene/Game, Bottom 27% Assets/Console
        ImGuiID leftId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Left, 0.20f, nullptr, &centerId);
        ImGuiID rightId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Right, 0.3375f, nullptr, &centerId); // 27% of total
        ImGuiID bottomId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Down, 0.27f, nullptr, &centerId);

        ImGui::DockBuilderDockWindow("Hierarchy", leftId);
        ImGui::DockBuilderDockWindow("Inspector", rightId);
        ImGui::DockBuilderDockWindow("Scene", centerId);
        ImGui::DockBuilderDockWindow("Game", centerId);
        ImGui::DockBuilderDockWindow("Assets", bottomId);
        ImGui::DockBuilderDockWindow("Console", bottomId);
        ImGui::DockBuilderDockWindow("Animation", bottomId);
        ImGui::DockBuilderDockWindow("Tilemap", bottomId);
        ImGui::DockBuilderDockWindow("Script Editor", bottomId);
        ImGui::DockBuilderDockWindow("Profiler", bottomId);
    }

    ImGui::DockBuilderFinish(dockspaceId);
}

enum class EntityTemplate {
    Empty,
    EmptySprite,
    StaticPlatform,
    DynamicBox,
    BouncyCircle,
    PointLight,
    MainCamera,
    AudioSource,
    ParticleEmitter,
    Tilemap,
    ScriptedObject,
    UIHudText,
    UIProgressBar,
    Player,
    CollectibleCoin,
    BouncePad,
    Hazard,
    GoalBeacon
};

EntityID SpawnEntityTemplate(EntityTemplate tmpl,
                             Registry& registry,
                             const Camera& cam,
                             std::vector<std::vector<EntitySnapshot>>& undoStack,
                             std::vector<std::vector<EntitySnapshot>>& redoStack,
                             EntityID& selected,
                             EntityID parentId = kNullEntity) {
    PushUndo(undoStack, redoStack, registry.Snapshot());

    EntityID id = kNullEntity;
    const float sx = (parentId != kNullEntity) ? 0.0f : cam.x;
    const float sy = (parentId != kNullEntity) ? 0.0f : cam.y;

    switch (tmpl) {
        case EntityTemplate::Empty: {
            id = registry.Create("Empty Group");
            registry.transforms.Add(id, {sx, sy, 0.0f, 1.0f, 1.0f});
            break;
        }
        case EntityTemplate::EmptySprite: {
            id = registry.Create("Sprite");
            registry.transforms.Add(id, {sx, sy, 0.0f, 0.50f, 0.50f});
            Sprite s;
            s.color[0] = 0.90f; s.color[1] = 0.93f; s.color[2] = 0.98f;
            s.shape = SpriteShape::RoundedQuad;
            registry.sprites.Add(id, s);
            break;
        }
        case EntityTemplate::StaticPlatform: {
            id = registry.Create("Platform");
            registry.Tag(id) = "Ground";
            registry.Layer(id) = 2;
            registry.transforms.Add(id, {sx, sy, 0.0f, 2.20f, 0.40f});
            Sprite s;
            s.color[0] = 0.24f; s.color[1] = 0.33f; s.color[2] = 0.48f;
            s.shape = SpriteShape::RoundedQuad;
            registry.sprites.Add(id, s);
            Physics p;
            p.hasGravity = false;
            p.isStatic = true;
            p.bodyType = BodyType::Static;
            p.restitution = 0.1f;
            p.friction = 0.90f;
            registry.physics.Add(id, p);
            break;
        }
        case EntityTemplate::DynamicBox: {
            id = registry.Create("Dynamic Box");
            registry.transforms.Add(id, {sx, sy, 0.0f, 0.44f, 0.44f});
            Sprite s;
            s.color[0] = 0.86f; s.color[1] = 0.58f; s.color[2] = 0.28f;
            s.layer = 1;
            s.shape = SpriteShape::RoundedQuad;
            registry.sprites.Add(id, s);
            Physics p;
            p.hasGravity = true;
            p.isStatic = false;
            p.bodyType = BodyType::Dynamic;
            p.restitution = 0.20f;
            p.friction = 0.85f;
            registry.physics.Add(id, p);
            break;
        }
        case EntityTemplate::BouncyCircle: {
            id = registry.Create("Bouncy Ball");
            registry.transforms.Add(id, {sx, sy, 0.0f, 0.38f, 0.38f});
            Sprite s;
            s.color[0] = 0.38f; s.color[1] = 0.62f; s.color[2] = 0.74f;
            s.layer = 2;
            s.shape = SpriteShape::Circle;
            registry.sprites.Add(id, s);
            Physics p;
            p.hasGravity = true;
            p.isStatic = false;
            p.bodyType = BodyType::Dynamic;
            p.colliderShape = ColliderShape::Circle;
            p.restitution = 0.88f;
            p.friction = 0.95f;
            registry.physics.Add(id, p);
            break;
        }
        case EntityTemplate::PointLight: {
            id = registry.Create("Point Light");
            registry.transforms.Add(id, {sx, sy, 0.0f, 0.28f, 0.28f});
            Light2D l;
            l.enabled = true;
            l.color[0] = 0.90f; l.color[1] = 0.74f; l.color[2] = 0.48f;
            l.intensity = 1.35f;
            l.radius = 2.8f;
            l.falloff = 1.7f;
            l.castGlow = true;
            registry.lights.Add(id, l);
            break;
        }
        case EntityTemplate::MainCamera: {
            id = registry.Create("Main Camera");
            registry.Tag(id) = "MainCamera";
            registry.transforms.Add(id, {sx, sy, 0.0f, 0.40f, 0.40f});
            Camera2D c;
            c.isPrimary = true;
            c.zoom = cam.zoom;
            c.followPlayer = true;
            registry.cameras.Add(id, c);
            break;
        }
        case EntityTemplate::AudioSource: {
            id = registry.Create("Audio Source");
            registry.transforms.Add(id, {sx, sy, 0.0f, 0.32f, 0.32f});
            AudioSource a;
            a.clipName = "chime";
            a.volume = 0.8f;
            a.playOnAwake = true;
            registry.audioSources.Add(id, a);
            break;
        }
        case EntityTemplate::ParticleEmitter: {
            id = registry.Create("Particle Emitter");
            registry.transforms.Add(id, {sx, sy, 0.0f, 0.30f, 0.30f});
            Sprite s;
            s.color[0] = 0.84f; s.color[1] = 0.66f; s.color[2] = 0.36f;
            s.alpha = 0.85f;
            s.layer = 1;
            s.shape = SpriteShape::SoftGlow;
            registry.sprites.Add(id, s);
            ParticleEmitter em;
            em.enabled = true;
            em.rate = 32.0f;
            em.speedMin = 0.6f;
            em.speedMax = 1.8f;
            em.angleMin = 0.9f;
            em.angleMax = 2.24f;
            registry.emitters.Add(id, em);
            break;
        }
        case EntityTemplate::Tilemap: {
            id = registry.Create("Tilemap Grid");
            registry.Tag(id) = "Ground";
            registry.Layer(id) = 2;
            registry.transforms.Add(id, {0.0f, 0.0f, 0.0f, 1.0f, 1.0f});
            Tilemap2D tm;
            tm.cellWidth = 0.5f;
            tm.cellHeight = 0.5f;
            tm.layer = -1;
            registry.tilemaps.Add(id, tm);
            break;
        }
        case EntityTemplate::ScriptedObject: {
            id = registry.Create("Scripted Object");
            registry.transforms.Add(id, {sx, sy, 0.0f, 0.45f, 0.45f});
            Sprite s;
            s.color[0] = 0.49f; s.color[1] = 0.50f; s.color[2] = 0.72f;
            s.layer = 1;
            s.shape = SpriteShape::RoundedQuad;
            registry.sprites.Add(id, s);
            ScriptComponent sc;
            sc.enabled = true;
            sc.scriptName = "Spinner";
            sc.sourceCode = "on_update:\nrotate(1.8 * dt)\n";
            registry.scripts.Add(id, sc);
            break;
        }
        case EntityTemplate::UIHudText: {
            id = registry.Create("HUD Score Text");
            registry.transforms.Add(id, {0.0f, 0.0f, 0.0f, 0.2f, 0.2f});
            UIElement ui;
            ui.kind = UIKind::Text;
            ui.anchor = UIAnchor::TopLeft;
            ui.offsetX = 16.0f;
            ui.offsetY = 16.0f;
            ui.width = 160.0f;
            ui.height = 30.0f;
            ui.text = "Score: 0";
            ui.bindToScore = true;
            registry.uiElements.Add(id, ui);
            break;
        }
        case EntityTemplate::UIProgressBar: {
            id = registry.Create("HUD Progress Bar");
            registry.transforms.Add(id, {0.0f, 0.0f, 0.0f, 0.2f, 0.2f});
            UIElement ui;
            ui.kind = UIKind::ProgressBar;
            ui.anchor = UIAnchor::TopRight;
            ui.offsetX = -16.0f;
            ui.offsetY = 16.0f;
            ui.width = 170.0f;
            ui.height = 24.0f;
            ui.text = "Coins";
            ui.color[0] = 0.34f; ui.color[1] = 0.62f; ui.color[2] = 0.50f; ui.color[3] = 1.0f;
            ui.bindToCoins = true;
            registry.uiElements.Add(id, ui);
            break;
        }
        case EntityTemplate::Player: {
            id = registry.Create("Player");
            registry.Tag(id) = "Player";
            registry.Layer(id) = 1;
            registry.transforms.Add(id, {sx, sy, 0.0f, 0.42f, 0.52f});
            Sprite s;
            s.color[0] = 0.76f; s.color[1] = 0.44f; s.color[2] = 0.36f;
            s.layer = 2;
            s.shape = SpriteShape::RoundedQuad;
            registry.sprites.Add(id, s);
            Physics p;
            p.hasGravity = true;
            p.isStatic = false;
            p.bodyType = BodyType::Dynamic;
            p.restitution = 0.0f;
            p.friction = 0.85f;
            registry.physics.Add(id, p);
            Gameplay g;
            g.role = EntityRole::Player;
            g.moveSpeed = 3.4f;
            g.jumpForce = 5.8f;
            g.originX = sx;
            g.originY = sy;
            registry.gameplay.Add(id, g);
            break;
        }
        case EntityTemplate::CollectibleCoin: {
            id = registry.Create("Coin");
            registry.Tag(id) = "Collectible";
            registry.Layer(id) = 4;
            registry.transforms.Add(id, {sx, sy, 0.0f, 0.32f, 0.32f});
            Sprite s;
            s.color[0] = 0.84f; s.color[1] = 0.69f; s.color[2] = 0.34f;
            s.layer = 1;
            s.shape = SpriteShape::Circle;
            registry.sprites.Add(id, s);
            Physics p;
            p.hasGravity = false;
            p.isStatic = true;
            p.bodyType = BodyType::Static;
            p.colliderShape = ColliderShape::Circle;
            p.isTrigger = true;
            registry.physics.Add(id, p);
            Gameplay g;
            g.role = EntityRole::Collectible;
            g.originX = sx;
            g.originY = sy;
            registry.gameplay.Add(id, g);
            ParticleEmitter em;
            em.enabled = true;
            em.rate = 6.0f;
            em.speedMin = 0.15f;
            em.speedMax = 0.55f;
            em.sizeStart = 0.045f;
            em.sizeEnd = 0.008f;
            em.gravity = 0.2f;
            em.colorStart[0] = 0.88f; em.colorStart[1] = 0.76f; em.colorStart[2] = 0.44f;
            em.colorEnd[0] = 0.72f;   em.colorEnd[1] = 0.54f;   em.colorEnd[2] = 0.26f;
            registry.emitters.Add(id, em);
            break;
        }
        case EntityTemplate::BouncePad: {
            id = registry.Create("Bounce Pad");
            registry.Tag(id) = "Ground";
            registry.Layer(id) = 2;
            registry.transforms.Add(id, {sx, sy, 0.0f, 0.90f, 0.24f});
            Sprite s;
            s.color[0] = 0.34f; s.color[1] = 0.62f; s.color[2] = 0.54f;
            s.layer = 1;
            s.shape = SpriteShape::RoundedQuad;
            registry.sprites.Add(id, s);
            Physics p;
            p.hasGravity = false;
            p.isStatic = true;
            p.bodyType = BodyType::Static;
            p.restitution = 0.90f;
            registry.physics.Add(id, p);
            Gameplay g;
            g.role = EntityRole::BouncePad;
            g.bounceForce = 7.8f;
            g.originX = sx;
            g.originY = sy;
            registry.gameplay.Add(id, g);
            break;
        }
        case EntityTemplate::Hazard: {
            id = registry.Create("Hazard");
            registry.Tag(id) = "Hazard";
            registry.Layer(id) = 6;
            registry.transforms.Add(id, {sx, sy, 0.0f, 1.40f, 0.36f});
            Sprite s;
            s.color[0] = 0.68f; s.color[1] = 0.28f; s.color[2] = 0.24f;
            s.layer = 1;
            s.shape = SpriteShape::RoundedQuad;
            registry.sprites.Add(id, s);
            Physics p;
            p.hasGravity = false;
            p.isStatic = true;
            p.bodyType = BodyType::Static;
            p.isTrigger = true;
            registry.physics.Add(id, p);
            Gameplay g;
            g.role = EntityRole::Hazard;
            g.originX = sx;
            g.originY = sy;
            registry.gameplay.Add(id, g);
            break;
        }
        case EntityTemplate::GoalBeacon: {
            id = registry.Create("Goal Beacon");
            registry.Tag(id) = "Goal";
            registry.Layer(id) = 6;
            registry.transforms.Add(id, {sx, sy, 0.0f, 0.55f, 1.10f});
            Sprite s;
            s.color[0] = 0.36f; s.color[1] = 0.68f; s.color[2] = 0.64f;
            s.layer = 1;
            s.shape = SpriteShape::RoundedQuad;
            registry.sprites.Add(id, s);
            Physics p;
            p.hasGravity = false;
            p.isStatic = true;
            p.bodyType = BodyType::Static;
            p.isTrigger = true;
            registry.physics.Add(id, p);
            Gameplay g;
            g.role = EntityRole::Goal;
            g.originX = sx;
            g.originY = sy;
            registry.gameplay.Add(id, g);
            ParticleEmitter em;
            em.enabled = true;
            em.rate = 24.0f;
            em.speedMin = 0.5f;
            em.speedMax = 1.6f;
            em.angleMin = 0.7f;
            em.angleMax = 2.44f;
            em.sizeStart = 0.07f;
            em.sizeEnd = 0.015f;
            em.gravity = 0.45f;
            em.colorStart[0] = 0.46f; em.colorStart[1] = 0.74f; em.colorStart[2] = 0.70f;
            em.colorEnd[0] = 0.30f;   em.colorEnd[1] = 0.50f;   em.colorEnd[2] = 0.68f;
            registry.emitters.Add(id, em);
            break;
        }
    }

    if (id != kNullEntity) {
        if (parentId != kNullEntity && registry.Exists(parentId)) {
            registry.SetParent(id, parentId, false);
        }
        selected = id;
        Logger::Info("Created object '" + registry.Name(id) + "'", "Editor");
    }
    return id;
}

void DrawEntityTemplateMenuItems(Registry& registry,
                                 const Camera& cam,
                                 std::vector<std::vector<EntitySnapshot>>& undoStack,
                                 std::vector<std::vector<EntitySnapshot>>& redoStack,
                                 EntityID& selected,
                                 bool enabled) {
    struct Entry { const char* label; EntityTemplate tmpl; };
    static const Entry kBasic[] = {
        {"Empty Group",     EntityTemplate::Empty},
        {"Sprite",          EntityTemplate::EmptySprite},
        {"Static Platform", EntityTemplate::StaticPlatform},
        {"Dynamic Box",     EntityTemplate::DynamicBox},
        {"Bouncy Ball",     EntityTemplate::BouncyCircle},
    };
    static const Entry kGameplay[] = {
        {"Player",       EntityTemplate::Player},
        {"Coin",         EntityTemplate::CollectibleCoin},
        {"Bounce Pad",   EntityTemplate::BouncePad},
        {"Hazard",       EntityTemplate::Hazard},
        {"Goal Beacon",  EntityTemplate::GoalBeacon},
    };
    static const Entry kWorld[] = {
        {"Point Light 2D",   EntityTemplate::PointLight},
        {"Main Camera 2D",   EntityTemplate::MainCamera},
        {"Audio Source",     EntityTemplate::AudioSource},
        {"Particle Emitter", EntityTemplate::ParticleEmitter},
        {"Tilemap Grid",     EntityTemplate::Tilemap},
        {"Scripted Object",  EntityTemplate::ScriptedObject},
        {"UI HUD Text",      EntityTemplate::UIHudText},
        {"UI Progress Bar",  EntityTemplate::UIProgressBar},
    };

    ImGui::TextDisabled("2D Shapes & Physics");
    for (const auto& e : kBasic) {
        if (ImGui::MenuItem(e.label, nullptr, false, enabled)) {
            SpawnEntityTemplate(e.tmpl, registry, cam, undoStack, redoStack, selected);
        }
    }
    ImGui::Separator();
    ImGui::TextDisabled("Gameplay");
    for (const auto& e : kGameplay) {
        if (ImGui::MenuItem(e.label, nullptr, false, enabled)) {
            SpawnEntityTemplate(e.tmpl, registry, cam, undoStack, redoStack, selected);
        }
    }
    ImGui::Separator();
    ImGui::TextDisabled("Lighting, Camera & UI");
    for (const auto& e : kWorld) {
        if (ImGui::MenuItem(e.label, nullptr, false, enabled)) {
            SpawnEntityTemplate(e.tmpl, registry, cam, undoStack, redoStack, selected);
        }
    }
}

bool IsEmptyGroupFolder(const Registry& registry, EntityID id) {
    if (!registry.Exists(id)) return false;
    if (registry.GetChildren(id).empty()) return false;
    return !registry.sprites.Has(id) &&
           !registry.physics.Has(id) &&
           !registry.gameplay.Has(id) &&
           !registry.lights.Has(id) &&
           !registry.cameras.Has(id) &&
           !registry.tilemaps.Has(id) &&
           !registry.emitters.Has(id) &&
           !registry.uiElements.Has(id);
}

unsigned int LookupTextureGLId(const std::string& name,
                               const std::map<std::string, TextureInfo>& textureInfos,
                               int* outW = nullptr,
                               int* outH = nullptr) {
    auto it = textureInfos.find(name);
    if (it == textureInfos.end()) it = textureInfos.find("default");
    if (it == textureInfos.end()) {
        if (outW) *outW = 0;
        if (outH) *outH = 0;
        return 0;
    }
    if (outW) *outW = it->second.width;
    if (outH) *outH = it->second.height;
    return it->second.glId;
}

bool DrawAxisDragFloat(const char* label,
                       const char* id,
                       float* value,
                       float speed,
                       float minVal,
                       float maxVal,
                       const ImVec4& axisColor,
                       float totalWidth,
                       ImGuiSliderFlags flags = 0) {
    const float capWidth = 22.0f;
    const float inputWidth = std::max(36.0f, totalWidth - capWidth);
    const float h = ImGui::GetFrameHeight();

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, ImGui::GetStyle().ItemSpacing.y));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_Button, axisColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, axisColor);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, axisColor);
    ImGui::PushStyleColor(ImGuiCol_Border, kCardBorder);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.000f, 1.000f, 1.000f, 1.0f));
    const ImVec2 capMin = ImGui::GetCursorScreenPos();
    std::string capId = std::string("##cap_") + id;
    ImGui::Button(capId.c_str(), ImVec2(capWidth, h));
    const ImVec2 ts = ImGui::CalcTextSize(label);
    ImGui::GetWindowDrawList()->AddText(
        ImVec2(std::floor(capMin.x + (capWidth - ts.x) * 0.5f),
               std::floor(capMin.y + (h - ts.y) * 0.5f)),
        IM_COL32(255, 255, 255, 255), label);
    ImGui::PopStyleColor(5);

    ImGui::SameLine();
    ImGui::SetNextItemWidth(inputWidth);
    bool changed = ImGui::DragFloat(id, value, speed, minVal, maxVal, "%.2f", flags);
    ImGui::PopStyleVar(2);
    return changed;
}

bool MatchesHierarchyFilter(const Registry& registry, EntityID id, const char* query) {
    if (!query || query[0] == '\0') return true;
    const std::string q = ToLowerCopy(query);
    if (q.rfind("tag:", 0) == 0) {
        return ToLowerCopy(registry.Tag(id)).find(q.substr(4)) != std::string::npos;
    }
    if (q.rfind("t:", 0) == 0) {
        const std::string comp = q.substr(2);
        if (comp.empty()) return true;
        if (std::string("light").find(comp) != std::string::npos && registry.lights.Has(id)) return true;
        if (std::string("camera").find(comp) != std::string::npos && registry.cameras.Has(id)) return true;
        if (std::string("script").find(comp) != std::string::npos && registry.scripts.Has(id)) return true;
        if (std::string("audio").find(comp) != std::string::npos && registry.audioSources.Has(id)) return true;
        if (std::string("tilemap").find(comp) != std::string::npos && registry.tilemaps.Has(id)) return true;
        if (std::string("physics").find(comp) != std::string::npos && registry.physics.Has(id)) return true;
        if ((std::string("particle").find(comp) != std::string::npos || std::string("emitter").find(comp) != std::string::npos) && registry.emitters.Has(id)) return true;
        if (std::string("animator").find(comp) != std::string::npos && registry.animators.Has(id)) return true;
        if (std::string("uielement").find(comp) != std::string::npos && registry.uiElements.Has(id)) return true;
        if (std::string("sprite").find(comp) != std::string::npos && registry.sprites.Has(id)) return true;
        if (std::string("gameplay").find(comp) != std::string::npos && registry.gameplay.Has(id)) return true;
        return false;
    }
    return ToLowerCopy(registry.Name(id)).find(q) != std::string::npos ||
           ToLowerCopy(registry.Tag(id)).find(q) != std::string::npos;
}

Icon PrimaryEntityIcon(const Registry& registry, EntityID id, ImVec4& outColor) {
    if (IsEmptyGroupFolder(registry, id)) {
        outColor = ImVec4(0.64f, 0.68f, 0.74f, 0.92f);
        return Icon::Folder;
    }
    if (!registry.PrefabSource(id).empty()) {
        outColor = kPrefabSteel;
        return Icon::Prefab;
    }
    if (registry.cameras.Has(id)) {
        outColor = ImVec4(0.55f, 0.70f, 0.84f, 1.0f);
        return Icon::Camera;
    }
    if (registry.lights.Has(id)) {
        const Light2D& l = registry.lights.Get(id);
        outColor = ImVec4(l.color[0] * 0.45f + kGoldBadge.x * 0.55f,
                          l.color[1] * 0.45f + kGoldBadge.y * 0.55f,
                          l.color[2] * 0.45f + kGoldBadge.z * 0.55f, 1.0f);
        return Icon::Light;
    }
    if (registry.tilemaps.Has(id)) {
        outColor = ImVec4(0.47f, 0.69f, 0.62f, 1.0f);
        return Icon::Tilemap;
    }
    if (registry.uiElements.Has(id)) {
        outColor = ImVec4(0.63f, 0.62f, 0.78f, 1.0f);
        return Icon::UI;
    }
    if (registry.audioSources.Has(id)) {
        outColor = ImVec4(0.78f, 0.65f, 0.42f, 1.0f);
        return Icon::Audio;
    }
    if (registry.scripts.Has(id)) {
        outColor = ImVec4(0.56f, 0.70f, 0.82f, 1.0f);
        return Icon::Script;
    }
    if (registry.emitters.Has(id) && !registry.gameplay.Has(id)) {
        outColor = ImVec4(0.79f, 0.66f, 0.42f, 1.0f);
        return Icon::Particle;
    }
    if (registry.sprites.Has(id)) {
        const Sprite& s = registry.sprites.Get(id);
        outColor = ImVec4(s.color[0] * 0.80f + 0.14f, s.color[1] * 0.80f + 0.14f, s.color[2] * 0.80f + 0.14f, 1.0f);
        return Icon::Sprite;
    }
    outColor = ImVec4(0.60f, 0.63f, 0.68f, 1.0f);
    return Icon::Transform;
}

// Sharp 0px Architectural Component Card Header (with crisp 1px border, clean icon, title, Reset & Remove)
bool BeginSolidComponentCard(const char* title,
                             const char* idSuffix,
                             Icon icon,
                             const ImVec4& accentTint,
                             ImFont* fontSemibold,
                             bool* keepOpen,
                             bool& outReset,
                             bool& outCopy,
                             bool& outPaste,
                             bool canCopy,
                             bool canPaste) {
    outReset = false;
    outCopy = false;
    outPaste = false;

    ImGui::PushID(idSuffix);
    const ImVec2 headerMin = ImGui::GetCursorScreenPos();
    const float availW = ImGui::GetContentRegionAvail().x;
    const float headerH = 30.0f;
    ImDrawList* dl = ImGui::GetWindowDrawList();

    dl->AddRectFilled(headerMin, ImVec2(headerMin.x + availW, headerMin.y + headerH),
                      ImGui::GetColorU32(kCardBg), 0.0f);
    dl->AddRect(headerMin, ImVec2(headerMin.x + availW, headerMin.y + headerH),
                ImGui::GetColorU32(kCardBorder), 0.0f);

    const float resetBtnW = 64.0f;
    const float remBtnW = (keepOpen != nullptr) ? 24.0f : 0.0f;
    const float rightBtnsW = resetBtnW + (remBtnW > 0.0f ? remBtnW + 4.0f : 0.0f) + 6.0f;
    const float toggleW = std::max(70.0f, availW - rightBtnsW);

    ImGuiStorage* storage = ImGui::GetStateStorage();
    const ImGuiID openKey = ImGui::GetID("##SolidCardOpen");
    bool isOpen = storage->GetBool(openKey, true);

    if (ImGui::InvisibleButton("##CardToggle", ImVec2(toggleW, headerH))) {
        isOpen = !isOpen;
        storage->SetBool(openKey, isOpen);
    }
    if (ImGui::IsItemHovered()) {
        dl->AddRectFilled(headerMin, ImVec2(headerMin.x + toggleW, headerMin.y + headerH),
                          IM_COL32(255, 255, 255, 16), 0.0f);
    }
    if (ImGui::BeginPopupContextItem("##CardCtx")) {
        if (ImGui::MenuItem("Reset Component")) outReset = true;
        if (canCopy && ImGui::MenuItem("Copy Values")) outCopy = true;
        if (canCopy && ImGui::MenuItem("Paste Values", nullptr, false, canPaste)) outPaste = true;
        if (keepOpen != nullptr) {
            ImGui::Separator();
            if (ImGui::MenuItem("Remove Component")) *keepOpen = false;
        }
        ImGui::EndPopup();
    }

    const float midY = std::floor(headerMin.y + headerH * 0.5f);
    EditorIcons::DrawIcon(dl, isOpen ? Icon::ChevronDown : Icon::ChevronRight,
                          ImVec2(std::floor(headerMin.x + 13.0f), midY),
                          9.0f, IM_COL32(215, 222, 234, 240));
    EditorIcons::DrawIcon(dl, icon,
                          ImVec2(std::floor(headerMin.x + 31.0f), midY),
                          13.0f, ImGui::GetColorU32(accentTint));

    if (fontSemibold) ImGui::PushFont(fontSemibold);
    const float textY = std::floor(headerMin.y + (headerH - ImGui::GetTextLineHeight()) * 0.5f);
    dl->AddText(ImVec2(std::floor(headerMin.x + 44.0f), textY), ImGui::GetColorU32(kTextPrimary), title);
    if (fontSemibold) ImGui::PopFont();

    // Flush right-aligned Reset (icon+label) + crisp vector Close icon
    const float btnY = headerMin.y + 4.0f;
    const float btnH = headerH - 8.0f;
    ImGui::SetCursorScreenPos(ImVec2(headerMin.x + availW - rightBtnsW + 2.0f, btnY));
    if (DrawSolidButton("Reset", "CReset", ImVec2(resetBtnW, btnH), SecondaryStyle(), fontSemibold, Icon::Reset, 10.0f)) {
        outReset = true;
    }
    if (keepOpen != nullptr) {
        ImGui::SetCursorScreenPos(ImVec2(headerMin.x + availW - remBtnW - 4.0f, btnY));
        SolidBtnStyle xSt = SecondaryStyle();
        xSt.text = kTextSecondary;
        if (DrawSolidButton("", "CRem", ImVec2(remBtnW, btnH), xSt, fontSemibold, Icon::Close, 10.0f)) {
            *keepOpen = false;
        }
        ImGui::SetItemTooltip("Remove Component");
    }

    ImGui::SetCursorScreenPos(ImVec2(headerMin.x, headerMin.y + headerH + 6.0f));
    ImGui::PopID();
    return isOpen;
}

struct TilePresetDef {
    const char* name;
    float color[3];
    SpriteShape shape;
    bool solid;
};

const TilePresetDef kTilePresets[] = {
    {"Stone Brick", {0.37f, 0.40f, 0.46f}, SpriteShape::RoundedQuad, true},
    {"Grass Top",   {0.31f, 0.54f, 0.37f}, SpriteShape::RoundedQuad, true},
    {"Moss Floor",  {0.27f, 0.42f, 0.35f}, SpriteShape::Quad,        true},
    {"Lava Hazard", {0.68f, 0.31f, 0.25f}, SpriteShape::RoundedQuad, false},
    {"Wood Crate",  {0.64f, 0.46f, 0.28f}, SpriteShape::RoundedQuad, true},
    {"Ice Block",   {0.48f, 0.66f, 0.76f}, SpriteShape::RoundedQuad, true},
    {"Teal Stone",  {0.34f, 0.58f, 0.56f}, SpriteShape::RoundedQuad, false},
};

} // namespace

EditorUI::EditorUI() {
    tileBrush.color[0] = kTilePresets[0].color[0];
    tileBrush.color[1] = kTilePresets[0].color[1];
    tileBrush.color[2] = kTilePresets[0].color[2];
    tileBrush.shape = kTilePresets[0].shape;
    tileBrush.solid = kTilePresets[0].solid;
    tileBrush.textureName = "default";
    scriptCodeBuf.fill('\0');
}

EditorUI::~EditorUI() {
    if (ImGui::GetCurrentContext() != nullptr) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext();
    }
}

void EditorUI::Init(SDL_Window* window, SDL_GLContext ctx) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

    // Crisp multi-font typography: Segoe UI 16px Regular + Semibold, Cascadia Mono 14px
    if (std::filesystem::exists("C:/Windows/Fonts/segoeui.ttf")) {
        fontRegular = io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeui.ttf", 16.0f);
    } else {
        fontRegular = io.Fonts->AddFontDefault();
    }

    if (std::filesystem::exists("C:/Windows/Fonts/seguisb.ttf")) {
        fontSemibold = io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/seguisb.ttf", 16.0f);
    } else {
        fontSemibold = fontRegular;
    }

    if (std::filesystem::exists("C:/Windows/Fonts/CascadiaMono.ttf")) {
        fontMono = io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/CascadiaMono.ttf", 14.0f);
    } else if (std::filesystem::exists("C:/Windows/Fonts/consola.ttf")) {
        fontMono = io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/consola.ttf", 14.0f);
    } else {
        fontMono = fontRegular;
    }

    SetupUIStyle(ThemeAccent::Cobalt);
    ImGui_ImplSDL2_InitForOpenGL(window, ctx);
    ImGui_ImplOpenGL3_Init("#version 330");

    perfFrequency = static_cast<double>(SDL_GetPerformanceFrequency());
    lastPerfCounter = SDL_GetPerformanceCounter();
}

void EditorUI::SetTool(EditorTool tool) {
    currentTool = tool;
    switch (tool) {
        case EditorTool::Select:    gizmo.mode = GizmoMode::Select; break;
        case EditorTool::Move:      gizmo.mode = GizmoMode::Move;   break;
        case EditorTool::Rotate:    gizmo.mode = GizmoMode::Rotate; break;
        case EditorTool::Scale:     gizmo.mode = GizmoMode::Scale;  break;
        case EditorTool::Rect:      gizmo.mode = GizmoMode::Rect;   break;
        case EditorTool::TilePaint: gizmo.mode = GizmoMode::Select; break;
    }
}

void EditorUI::SetGizmoMode(GizmoMode m) {
    gizmo.mode = m;
    switch (m) {
        case GizmoMode::Select: currentTool = EditorTool::Select; break;
        case GizmoMode::Move:   currentTool = EditorTool::Move;   break;
        case GizmoMode::Rotate: currentTool = EditorTool::Rotate; break;
        case GizmoMode::Scale:  currentTool = EditorTool::Scale;  break;
        case GizmoMode::Rect:   currentTool = EditorTool::Rect;   break;
    }
}

void EditorUI::RequestResetLayout(LayoutPreset preset) {
    pendingResetLayout = true;
    pendingLayoutPreset = preset;
    currentLayoutPreset = preset;
}

void EditorUI::SelectBottomTab(const std::string& tabName) {
    const std::string resolved = ResolveBottomTabWindowName(tabName);
    if (resolved == "Assets") showAssets = true;
    else if (resolved == "Console") showConsole = true;
    else if (resolved == "Animation") showAnimation = true;
    else if (resolved == "Tilemap") showTilemap = true;
    else if (resolved == "Script Editor") showScriptEditor = true;
    else if (resolved == "Profiler") showProfiler = true;
    pendingBottomTab = resolved;
}

void EditorUI::OpenWindow(const std::string& winName) {
    const std::string lower = ToLowerCopy(winName);
    if (lower == "settings" || lower == "project settings") {
        showProjectSettings = true;
    } else if (lower == "animation" || lower == "timeline") {
        showAnimation = true;
        pendingBottomTab = "Animation";
    } else if (lower == "tilemap" || lower == "tile" || lower == "palette") {
        showTilemap = true;
        pendingBottomTab = "Tilemap";
    } else if (lower == "script" || lower == "script editor" || lower == "code") {
        showScriptEditor = true;
        if (currentLayoutPreset == LayoutPreset::Animation || currentLayoutPreset == LayoutPreset::Scripting) {
            pendingTopTab = "Script Editor";
            topTabFocusTicks = 2;
        } else {
            pendingBottomTab = "Script Editor";
        }
    } else if (lower == "export" || lower == "build") {
        openExportModal = true;
    } else if (lower == "game") {
        showGameView = true;
        pendingTopTab = "Game";
        topTabFocusTicks = 2;
    } else if (lower == "project" || lower == "assets") {
        showAssets = true;
        pendingBottomTab = "Assets";
    } else if (lower == "console") {
        showConsole = true;
        pendingBottomTab = "Console";
    } else if (lower == "profiler") {
        showProfiler = true;
        pendingBottomTab = "Profiler";
    } else if (lower == "hierarchy") {
        showHierarchy = true;
    } else if (lower == "inspector") {
        showInspector = true;
    }
}

ViewportTargets EditorUI::Draw(SDL_Window* window,
                               Registry& registry,
                               Camera& cam,
                               EntityID& selected,
                               std::vector<std::vector<EntitySnapshot>>& undoStack,
                               std::vector<std::vector<EntitySnapshot>>& redoStack,
                               SceneSettings& settings,
                               EditorMode mode,
                               const PlayStats& playStats,
                               const RenderStats& renderStats,
                               const ProfilerMetrics& profiler,
                               const std::vector<std::string>& textureList,
                               const std::map<std::string, TextureInfo>& textureInfos,
                               const std::vector<std::string>& audioClipList,
                               const std::map<std::string, AudioClipInfo>& audioClipInfos,
                               unsigned int sceneTexId,
                               unsigned int gameTexId,
                               bool useFBO,
                               EditorActions& actions) {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();

    if (settings.themeAccent != appliedAccent) {
        ApplyAccentColors(settings.themeAccent);
    }

    // Frame timing & 120-frame ring buffer
    if (perfFrequency <= 0.0) {
        perfFrequency = static_cast<double>(SDL_GetPerformanceFrequency());
    }
    const Uint64 nowCounter = SDL_GetPerformanceCounter();
    const double dtSec = (lastPerfCounter != 0 && perfFrequency > 0.0)
        ? static_cast<double>(nowCounter - lastPerfCounter) / perfFrequency
        : 0.0;
    lastPerfCounter = nowCounter;

    if (profiler.frameMs > 0.0f) {
        lastFrameMs = profiler.frameMs;
        fpsSmoothed = (profiler.fps > 0.0f) ? profiler.fps : (1000.0f / std::max(profiler.frameMs, 0.01f));
        frameTimeHistory[static_cast<size_t>(frameTimeIndex)] = lastFrameMs;
        frameTimeIndex = (frameTimeIndex + 1) % kFrameHistorySize;
        if (frameTimeCount < kFrameHistorySize) ++frameTimeCount;
    } else if (dtSec > 0.0 && dtSec < 1.0) {
        const float instantMs = static_cast<float>(dtSec * 1000.0);
        const float instantFps = static_cast<float>(1.0 / dtSec);
        lastFrameMs = instantMs;
        fpsSmoothed = (fpsSmoothed > 0.0f) ? (fpsSmoothed * 0.90f + instantFps * 0.10f) : instantFps;
        frameTimeHistory[static_cast<size_t>(frameTimeIndex)] = instantMs;
        frameTimeIndex = (frameTimeIndex + 1) % kFrameHistorySize;
        if (frameTimeCount < kFrameHistorySize) ++frameTimeCount;
    }

    if (selected != kNullEntity && !registry.Exists(selected)) {
        selected = kNullEntity;
    }
    if (inspectorLocked && lockedInspectEntity != kNullEntity && !registry.Exists(lockedInspectEntity)) {
        inspectorLocked = false;
        lockedInspectEntity = kNullEntity;
    }

    if (mode != EditorMode::Edit) {
        wasActive = false;
        editCommittedChange = false;
        gizmoDidDrag = false;
        tileStrokeActive = false;
        tileStrokeModified = false;
    }

    int winW = 1280, winH = 720;
    SDL_GetWindowSize(window, &winW, &winH);

    // 1. Clean Everyday Menu Bar
    const float menuBarH = DrawMainMenuBar(registry, cam, selected, undoStack, redoStack, settings, mode, actions);

    // 2. Unified 48px Solid Top Action Bar (zero mystery icons!)
    ImGuiViewport* mainVp = ImGui::GetMainViewport();
    const float vpX = mainVp ? mainVp->Pos.x : 0.0f;
    const float vpY = mainVp ? mainVp->Pos.y : 0.0f;
    const float vpW = mainVp ? mainVp->Size.x : static_cast<float>(winW);
    const float vpH = mainVp ? mainVp->Size.y : static_cast<float>(winH);

    DrawTopToolbar(menuBarH, vpW, settings, mode, playStats, profiler, actions);

    // 3. Modals & Floating Project Settings
    const float dockTopY = vpY + menuBarH + kTopToolbarHeight;
    DrawSaveAsModal(settings, actions);
    DrawSavePrefabModal(registry, actions);
    DrawExportBuildModal(settings, actions);
    DrawProjectSettingsWindow(dockTopY, settings, profiler, actions);

    // 4. DockSpace Host Window cleanly starting right under Menu Bar + 48px Action Bar
    const float dockW = std::max(1.0f, vpW);
    const float dockH = std::max(1.0f, vpH - (menuBarH + kTopToolbarHeight));
    const ImGuiID dockspaceId = ImHashStr("WaryCleanStudioDockSpace");

    if (pendingResetLayout || !layoutInitialized) {
        const bool noDockTree = (ImGui::DockBuilderGetNode(dockspaceId) == nullptr);
        const bool missingAssetsOrGame =
            (ImGui::FindWindowSettingsByID(ImHashStr("Assets")) == nullptr) ||
            (ImGui::FindWindowSettingsByID(ImHashStr("Game")) == nullptr);

        if (pendingResetLayout || noDockTree || missingAssetsOrGame) {
            ImGui::DockBuilderRemoveNode(dockspaceId);
            BuildDockLayout(dockspaceId, dockW, dockH, pendingLayoutPreset, useFBO);

            if (pendingResetLayout) {
                showHierarchy = true;
                showInspector = true;
                showGameView = true;
                showAssets = true;
                showConsole = true;
                // Progressive disclosure: specialized tools only open automatically for their dedicated workspace
                // (or if explicitly requested via OpenWindow / SelectBottomTab!)
                if (pendingLayoutPreset == LayoutPreset::Animation) {
                    showAnimation = true;
                } else if (pendingLayoutPreset == LayoutPreset::Scripting) {
                    showScriptEditor = true;
                }
                pendingResetLayout = false;
            }

            if (pendingBottomTab.empty()) {
                if (pendingLayoutPreset == LayoutPreset::Animation) {
                    showAnimation = true;
                    pendingBottomTab = "Animation";
                } else if (pendingLayoutPreset == LayoutPreset::Scripting) {
                    pendingBottomTab = "Console";
                } else {
                    pendingBottomTab = "Assets";
                }
            }
            if (pendingTopTab.empty() && pendingLayoutPreset != LayoutPreset::DualViewport) {
                pendingTopTab = "Scene";
                topTabFocusTicks = 2;
            }
        }
        layoutInitialized = true;
    }

    ImGui::SetNextWindowPos(ImVec2(vpX, dockTopY));
    ImGui::SetNextWindowSize(ImVec2(dockW, dockH));
    if (mainVp) {
        ImGui::SetNextWindowViewport(mainVp->ID);
    }

    const ImGuiWindowFlags hostFlags =
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoNavFocus |
        ImGuiWindowFlags_NoDocking |
        ImGuiWindowFlags_NoSavedSettings;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, useFBO ? kCanvasBg : ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    ImGui::Begin("##WaryDockHost", nullptr, hostFlags);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);

    const ImGuiDockNodeFlags dockFlags = useFBO
        ? ImGuiDockNodeFlags_None
        : ImGuiDockNodeFlags_PassthruCentralNode;
    ImGui::DockSpace(dockspaceId, ImVec2(0.0f, 0.0f), dockFlags);
    ImGui::End();

    int mxInt = 0, myInt = 0;
    SDL_GetMouseState(&mxInt, &myInt);
    const float mx = static_cast<float>(mxInt);
    const float my = static_cast<float>(myInt);

    ViewportTargets targets{};
    bool gizmoActive = false;
    bool anyInspectorEditActive = false;

    const bool maximizedGamePlay = (mode == EditorMode::Play && settings.maximizeOnPlay);

    if (maximizedGamePlay) {
        lastSceneHovered = false;
        targets.sceneVisible = false;
        DrawGameWindow(registry, settings, mode, playStats, renderStats, profiler,
                       gameTexId, useFBO, true, dockTopY, dockW, dockH, targets, actions);
    } else {
        // 5. Pure Unobstructed Scene & Game Viewports
        DrawSceneWindow(registry, cam, selected, undoStack, redoStack, settings, mode,
                        renderStats, profiler, sceneTexId, useFBO, mx, my, targets, actions, gizmoActive);

        DrawGameWindow(registry, settings, mode, playStats, renderStats, profiler,
                       gameTexId, useFBO, false, dockTopY, dockW, dockH, targets, actions);

        // 6. Calm Hierarchy, Breathable Inspector & Progressive-Disclosure Tool Windows
        DrawHierarchyPanel(registry, cam, selected, undoStack, redoStack, settings, mode, actions);
        DrawInspectorPanel(registry, cam, selected, undoStack, redoStack, settings, mode,
                           textureList, textureInfos, audioClipList, actions, anyInspectorEditActive);

        DrawAssetsPanel(registry, selected, undoStack, redoStack, settings, mode,
                        textureList, textureInfos, audioClipList, audioClipInfos, actions);
        DrawConsolePanel(settings, actions);
        DrawAnimationWindow(registry, selected, undoStack, redoStack, mode, actions);
        DrawTilemapWindow(registry, cam, selected, undoStack, redoStack, mode, textureList);
        DrawScriptEditorWindow(registry, selected, undoStack, redoStack, mode);
        DrawProfilerPanel(renderStats, profiler, mode);

        // Reliable programmatic tab selection after DockBuilderFinish
        auto applyDockTabFocus = [](const char* winName) -> bool {
            ImGuiWindow* w = ImGui::FindWindowByName(winName);
            if (!w) return false;
            if (w->DockNode && w->DockNode->TabBar) {
                w->DockNode->TabBar->NextSelectedTabId = w->TabId;
                w->DockNode->TabBar->SelectedTabId = w->TabId;
                w->DockNode->SelectedTabId = w->TabId;
                ImGui::FocusWindow(w);
                return true;
            }
            if (w->DockNode && w->DockNode->Windows.Size <= 1) {
                ImGui::FocusWindow(w);
                return true;
            }
            return false;
        };

        if (!pendingBottomTab.empty()) {
            if (pendingBottomTab != trackedBottomTabRequest) {
                trackedBottomTabRequest = pendingBottomTab;
                bottomTabFocusTicks = 2;
            }
            const std::string targetWin = ResolveBottomTabWindowName(trackedBottomTabRequest);
            if (targetWin == "Assets") showAssets = true;
            else if (targetWin == "Console") showConsole = true;
            else if (targetWin == "Animation") showAnimation = true;
            else if (targetWin == "Tilemap") showTilemap = true;
            else if (targetWin == "Script Editor") showScriptEditor = true;
            else if (targetWin == "Profiler") showProfiler = true;

            if (applyDockTabFocus(targetWin.c_str())) {
                if (--bottomTabFocusTicks <= 0) {
                    pendingBottomTab.clear();
                    trackedBottomTabRequest.clear();
                }
            }
        }
        if (!pendingTopTab.empty() && topTabFocusTicks > 0) {
            if (applyDockTabFocus(pendingTopTab.c_str())) {
                if (--topTabFocusTicks <= 0) {
                    pendingTopTab.clear();
                }
            }
        }
    }

    // Commit Undo snapshot once continuous gizmo or Inspector edit completes
    if (mode == EditorMode::Edit) {
        const bool stillEditing = anyInspectorEditActive || gizmoActive;
        if (!stillEditing && wasActive) {
            if (editCommittedChange || gizmoDidDrag) {
                PushUndo(undoStack, redoStack, preEditState);
            }
            wasActive = false;
            editCommittedChange = false;
            gizmoDidDrag = false;
        }
    }

    return targets;
}

float EditorUI::DrawMainMenuBar(Registry& registry,
                                const Camera& cam,
                                EntityID& selected,
                                std::vector<std::vector<EntitySnapshot>>& undoStack,
                                std::vector<std::vector<EntitySnapshot>>& redoStack,
                                SceneSettings& settings,
                                EditorMode mode,
                                EditorActions& actions) {
    float barHeight = 26.0f;
    if (!ImGui::BeginMainMenuBar()) {
        return barHeight;
    }
    barHeight = ImGui::GetWindowHeight();

    const bool isEditMode = (mode == EditorMode::Edit);
    const bool hasSelection = (selected != kNullEntity && registry.Exists(selected));

    if (ImGui::BeginMenu("File")) {
        if (ImGui::MenuItem("New Blank Scene")) actions.loadPreset = DemoPreset::Blank;
        ImGui::Separator();
        if (ImGui::MenuItem("Save", "Ctrl+S")) {
            actions.saveRequested = true;
            forceAssetRefresh = true;
        }
        if (ImGui::MenuItem("Save As...")) {
            std::string base = FileBasename(settings.currentScenePath, "my_scene.wary");
            std::strncpy(saveAsFilename, base.c_str(), sizeof(saveAsFilename) - 1);
            saveAsFilename[sizeof(saveAsFilename) - 1] = '\0';
            openSaveAsPopup = true;
        }
        if (ImGui::MenuItem("Load Scene (scene.wary)")) {
            actions.scenePathAction = "scene.wary";
            actions.loadRequested = true;
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Export Standalone Game...")) openExportModal = true;
        if (ImGui::MenuItem("Screenshot", "F12")) actions.screenshotRequested = true;
        ImGui::Separator();
        if (ImGui::MenuItem("Exit")) actions.exitRequested = true;
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Edit")) {
        if (ImGui::MenuItem("Undo", "Ctrl+Z", false, isEditMode && !undoStack.empty())) actions.undoRequested = true;
        if (ImGui::MenuItem("Redo", "Ctrl+Y", false, isEditMode && !redoStack.empty())) actions.redoRequested = true;
        ImGui::Separator();
        if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, isEditMode && hasSelection)) actions.duplicateRequested = true;
        if (ImGui::MenuItem("Delete", "Del", false, isEditMode && hasSelection)) actions.deleteRequested = true;
        if (ImGui::MenuItem("Deselect", "Esc", false, hasSelection)) selected = kNullEntity;
        ImGui::Separator();
        if (ImGui::MenuItem("Project Settings...")) showProjectSettings = true;
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Objects")) {
        DrawEntityTemplateMenuItems(registry, cam, undoStack, redoStack, selected, isEditMode);
        ImGui::Separator();
        if (ImGui::MenuItem("Save Selected as Prefab...", nullptr, false, isEditMode && hasSelection)) {
            prefabModalEntity = selected;
            std::string defName = registry.Name(selected).empty() ? "prefab" : registry.Name(selected);
            for (char& ch : defName) {
                if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '_' && ch != '-') ch = '_';
            }
            defName += ".wprefab";
            std::strncpy(prefabFilename, defName.c_str(), sizeof(prefabFilename) - 1);
            prefabFilename[sizeof(prefabFilename) - 1] = '\0';
            openSavePrefabPopup = true;
        }
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Demos")) {
        if (ImGui::MenuItem("Platformer Course")) actions.loadPreset = DemoPreset::Platformer;
        if (ImGui::MenuItem("Physics Sandbox")) actions.loadPreset = DemoPreset::PhysicsSandbox;
        if (ImGui::MenuItem("Particle Showcase")) actions.loadPreset = DemoPreset::ParticleShowcase;
        if (ImGui::MenuItem("Tilemap Dungeon")) actions.loadPreset = DemoPreset::TilemapDungeon;
        ImGui::Separator();
        if (ImGui::MenuItem("Blank Scene")) actions.loadPreset = DemoPreset::Blank;
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Tools")) {
        if (ImGui::MenuItem("Tilemap Painter", "B", showTilemap)) OpenWindow("tilemap");
        if (ImGui::MenuItem("Animation Timeline", nullptr, showAnimation)) OpenWindow("animation");
        if (ImGui::MenuItem("Script Editor", nullptr, showScriptEditor)) OpenWindow("script");
        if (ImGui::MenuItem("Performance Profiler", nullptr, showProfiler)) OpenWindow("profiler");
        ImGui::Separator();
        ImGui::MenuItem("Hierarchy", nullptr, &showHierarchy);
        ImGui::MenuItem("Inspector", nullptr, &showInspector);
        ImGui::MenuItem("Assets", nullptr, &showAssets);
        ImGui::MenuItem("Console", nullptr, &showConsole);
        ImGui::MenuItem("Game View", nullptr, &showGameView);
        ImGui::Separator();
        if (ImGui::MenuItem("Split Scene + Game", nullptr, currentLayoutPreset == LayoutPreset::DualViewport)) {
            RequestResetLayout(currentLayoutPreset == LayoutPreset::DualViewport
                                   ? LayoutPreset::Default
                                   : LayoutPreset::DualViewport);
        }
        if (ImGui::MenuItem("Reset Default Layout")) RequestResetLayout(LayoutPreset::Default);
        ImGui::EndMenu();
    }

    if (ImGui::BeginMenu("Debug")) {
        if (ImGui::MenuItem("Spawn 1000 Test Objects", nullptr, false, isEditMode)) {
            PushUndo(undoStack, redoStack, registry.Snapshot());
            for (int i = 0; i < 1000; ++i) {
                const float px = -5.0f + 10.0f * (static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX));
                const float py = -5.0f + 10.0f * (static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX));
                const float r  = static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
                const float g  = static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
                const float b  = static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX);
                EntityID id = registry.Create("Test");
                registry.transforms.Add(id, {px, py, 0.0f, 0.10f, 0.10f});
                registry.sprites.Add(id, {{r, g, b}, "default"});
                registry.physics.Add(id, {false, false, 0.0f});
            }
            Logger::Info("Spawned 1000 test objects (total: " + std::to_string(registry.Entities().size()) + ")", "Debug");
        }
        if (ImGui::MenuItem("Clear All Particles")) actions.clearParticlesRequested = true;
        if (ImGui::MenuItem("Stop All Audio")) actions.stopAllAudioRequested = true;
        ImGui::EndMenu();
    }

    // Right-aligned scene filename + centered sharp 0px SOLID Mode Badge (guaranteed 3px top/bottom inset!)
    const std::string sceneName = FileBasename(settings.currentScenePath, "untitled.wary");
    const char* modeLabel = (mode == EditorMode::Play) ? "PLAYING" : (mode == EditorMode::Paused ? "PAUSED" : "EDIT");
    const ImVec4 badgeFill = (mode == EditorMode::Play)
        ? kBtnPlayBg
        : (mode == EditorMode::Paused ? kBtnPauseBg : kBtnSecBg);
    const ImVec4 badgeBorder = (mode == EditorMode::Play)
        ? kBtnPlayBorder
        : (mode == EditorMode::Paused ? kBtnPauseBorder : kBtnSecBorder);
    const ImVec4 badgeText = ImVec4(1.000f, 1.000f, 1.000f, 1.00f);

    if (fontSemibold) ImGui::PushFont(fontSemibold);
    const float badgeTextW = ImGui::CalcTextSize(modeLabel).x;
    const float badgeTextH = ImGui::GetTextLineHeight();
    if (fontSemibold) ImGui::PopFont();
    const float badgeW = badgeTextW + 18.0f;
    const float sceneW = ImGui::CalcTextSize(sceneName.c_str()).x;
    const float totalRightW = sceneW + 10.0f + badgeW + 10.0f;
    const float targetX = ImGui::GetWindowWidth() - totalRightW;

    if (targetX > ImGui::GetCursorPosX() + 16.0f) {
        ImGui::SetCursorPosX(targetX);
        ImGui::TextColored(kTextSecondary, "%s", sceneName.c_str());
        ImGui::SameLine(0.0f, 10.0f);

        const ImVec2 bp = ImGui::GetCursorScreenPos();
        const float badgeH = std::max(14.0f, barHeight - 6.0f);
        const float badgeY = std::floor(ImGui::GetWindowPos().y + (barHeight - badgeH) * 0.5f);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(ImVec2(std::floor(bp.x), badgeY), ImVec2(std::floor(bp.x + badgeW), badgeY + badgeH),
                          ImGui::GetColorU32(badgeFill), 0.0f);
        dl->AddRect(ImVec2(std::floor(bp.x), badgeY), ImVec2(std::floor(bp.x + badgeW), badgeY + badgeH),
                    ImGui::GetColorU32(badgeBorder), 0.0f);
        if (fontSemibold) ImGui::PushFont(fontSemibold);
        dl->AddText(ImVec2(std::floor(bp.x + (badgeW - badgeTextW) * 0.5f),
                           std::floor(badgeY + (badgeH - badgeTextH) * 0.5f)),
                    ImGui::GetColorU32(badgeText), modeLabel);
        if (fontSemibold) ImGui::PopFont();
    }

    {
        ImDrawList* mdl = ImGui::GetWindowDrawList();
        const ImVec2 mp = ImGui::GetWindowPos();
        const ImVec2 msz = ImGui::GetWindowSize();
        mdl->AddLine(ImVec2(mp.x, mp.y + msz.y - 1.0f), ImVec2(mp.x + msz.x, mp.y + msz.y - 1.0f),
                     ImGui::GetColorU32(kHairline), 1.0f);
    }

    ImGui::EndMainMenuBar();
    return barHeight;
}

void EditorUI::DrawTopToolbar(float menuBarHeight,
                              float winWidth,
                              SceneSettings& settings,
                              EditorMode mode,
                              const PlayStats& playStats,
                              const ProfilerMetrics& profiler,
                              EditorActions& actions) {
    ImGuiViewport* vp = ImGui::GetMainViewport();
    const float vpX = vp ? vp->Pos.x : 0.0f;
    const float vpY = vp ? vp->Pos.y : 0.0f;

    ImGui::SetNextWindowPos(ImVec2(vpX, vpY + menuBarHeight));
    ImGui::SetNextWindowSize(ImVec2(std::max(1.0f, winWidth), kTopToolbarHeight));
    if (vp) ImGui::SetNextWindowViewport(vp->ID);

    const ImGuiWindowFlags tbFlags =
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoDocking |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse |
        ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoNav;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 9.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 4.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, kBarBg);

    if (ImGui::Begin("##TopActionBar", nullptr, tbFlags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 wPos = ImGui::GetWindowPos();
        const ImVec2 wSz = ImGui::GetWindowSize();
        dl->AddLine(ImVec2(wPos.x, wPos.y + wSz.y - 1.0f),
                    ImVec2(wPos.x + wSz.x, wPos.y + wSz.y - 1.0f),
                    ImGui::GetColorU32(kHairline), 1.0f);

        const float btnH = 28.0f;
        const bool isEdit = (mode == EditorMode::Edit);
        const bool isPaused = (mode == EditorMode::Paused);
        const SolidBtnStyle primSt = PrimaryStyle(accentColor, accentHover, accentDark);
        const SolidBtnStyle secSt = SecondaryStyle();

        // --- LEFT GROUP: Segmented Icon+Label Transform Tools (2px inner gap) + 10px Divider + Snap ---
        ImGui::BeginDisabled(!isEdit);
        struct ToolItem { const char* label; const char* id; const char* tip; EditorTool tool; Icon icon; float w; };
        const ToolItem tools[5] = {
            {"Select", "TSelect", "Select Tool (Q)",   EditorTool::Select, Icon::Select, 72.0f},
            {"Move",   "TMove",   "Move Tool (W)",     EditorTool::Move,   Icon::Move,   68.0f},
            {"Rotate", "TRot",    "Rotate Tool (E)",   EditorTool::Rotate, Icon::Rotate, 74.0f},
            {"Scale",  "TScale",  "Scale Tool (R)",    EditorTool::Scale,  Icon::Scale,  66.0f},
            {"Rect",   "TRect",   "2D Rect Tool (T)",  EditorTool::Rect,   Icon::Rect,   62.0f},
        };

        for (int i = 0; i < 5; ++i) {
            if (i > 0) ImGui::SameLine(0.0f, 2.0f);
            const bool active = (currentTool == tools[i].tool);
            if (DrawSolidButton(tools[i].label, tools[i].id, ImVec2(tools[i].w, btnH),
                                active ? primSt : secSt, fontSemibold, tools[i].icon, 12.0f)) {
                SetTool(tools[i].tool);
            }
            ImGui::SetItemTooltip("%s", tools[i].tip);
        }

        // Crisp 10px group divider + Snap toggle
        ImGui::SameLine(0.0f, 10.0f);
        const ImVec2 divP = ImGui::GetCursorScreenPos();
        dl->AddLine(ImVec2(std::floor(divP.x) + 0.5f, divP.y + 4.0f),
                    ImVec2(std::floor(divP.x) + 0.5f, divP.y + btnH - 4.0f),
                    ImGui::GetColorU32(kCardBorder), 1.0f);
        ImGui::Dummy(ImVec2(2.0f, btnH));
        ImGui::SameLine(0.0f, 10.0f);

        if (DrawSolidButton("Snap", "TSnap", ImVec2(64.0f, btnH),
                            settings.snapEnabled ? ActiveToggleBlueStyle() : secSt, fontSemibold, Icon::Snap, 12.0f)) {
            settings.snapEnabled = !settings.snapEnabled;
        }
        ImGui::SetItemTooltip("Snap to Grid & Angles (Hold Ctrl to invert)");
        ImGui::EndDisabled();

        // --- CENTER GROUP: Dual-Coded Transport Controls (2px inner gap) + Crisp Play HUD ---
        const float pauseW = isPaused ? 84.0f : 78.0f;
        const float transportW = isEdit ? (76.0f + 2.0f + 68.0f) : (pauseW + 2.0f + 66.0f + 2.0f + 68.0f);
        char hudBuf[72] = "";
        float hudW = 0.0f;
        if (!isEdit) {
            if (playStats.levelCompleted) {
                std::snprintf(hudBuf, sizeof(hudBuf), "LEVEL COMPLETE  \xC2\xB7  Score %d", playStats.score);
            } else if (playStats.totalCollectibles > 0) {
                std::snprintf(hudBuf, sizeof(hudBuf), "Score %d  \xC2\xB7  Coins %d/%d",
                              playStats.score, playStats.collected, playStats.totalCollectibles);
            } else {
                std::snprintf(hudBuf, sizeof(hudBuf), "Score %d  \xC2\xB7  %.1fs", playStats.score, playStats.elapsedTime);
            }
            if (fontSemibold) ImGui::PushFont(fontSemibold);
            hudW = ImGui::CalcTextSize(hudBuf).x + 18.0f;
            if (fontSemibold) ImGui::PopFont();
        }

        const float rightGroupW = 328.0f;
        const float centerBlockW = transportW + (hudW > 0.0f ? hudW + 8.0f : 0.0f);
        const float leftEdge = ImGui::GetCursorPosX() + 12.0f;
        const float maxCenterX = std::max(leftEdge, wSz.x - rightGroupW - centerBlockW - 18.0f);
        const float centerX = std::clamp(std::floor((wSz.x - centerBlockW) * 0.5f), leftEdge, maxCenterX);

        ImGui::SameLine();
        ImGui::SetCursorPosX(centerX);

        if (isEdit) {
            if (DrawSolidButton("Play", "TBPlay", ImVec2(76.0f, btnH), EmeraldStyle(), fontSemibold, Icon::Play, 11.0f)) {
                actions.playRequested = true;
            }
            ImGui::SetItemTooltip("Start Play Mode (F5)");

            ImGui::SameLine(0.0f, 2.0f);
            if (DrawSolidButton("Step", "TBStepE", ImVec2(68.0f, btnH), secSt, fontSemibold, Icon::Step, 11.0f)) {
                actions.stepRequested = true;
            }
            ImGui::SetItemTooltip("Advance One Simulation Frame");
        } else {
            if (DrawSolidButton(isPaused ? "Resume" : "Pause", "TBPause", ImVec2(pauseW, btnH),
                                isPaused ? EmeraldStyle() : AmberStyle(), fontSemibold,
                                isPaused ? Icon::Play : Icon::Pause, 11.0f)) {
                actions.pauseRequested = true;
            }
            ImGui::SameLine(0.0f, 2.0f);
            if (DrawSolidButton("Step", "TBStepP", ImVec2(66.0f, btnH), secSt, fontSemibold, Icon::Step, 11.0f)) {
                actions.stepRequested = true;
            }
            ImGui::SameLine(0.0f, 2.0f);
            if (DrawSolidButton("Stop", "TBStop", ImVec2(68.0f, btnH), StopButtonStyle(), fontSemibold, Icon::Stop, 10.0f)) {
                actions.stopRequested = true;
            }
            ImGui::SetItemTooltip("Stop Play & Restore Scene (F5)");

            if (hudW > 0.0f && centerX + centerBlockW <= wSz.x - rightGroupW - 14.0f) {
                ImGui::SameLine(0.0f, 8.0f);
                const ImVec2 hp = ImGui::GetCursorScreenPos();
                dl->AddRectFilled(hp, ImVec2(hp.x + hudW, hp.y + btnH), ImGui::GetColorU32(kCardBg), 0.0f);
                dl->AddRect(hp, ImVec2(hp.x + hudW, hp.y + btnH),
                            ImGui::GetColorU32(playStats.levelCompleted ? kGoldBadge : kCardBorder), 0.0f);
                if (fontSemibold) ImGui::PushFont(fontSemibold);
                dl->AddText(ImVec2(std::floor(hp.x + 9.0f), std::floor(hp.y + (btnH - ImGui::GetTextLineHeight()) * 0.5f)),
                            ImGui::GetColorU32(playStats.levelCompleted ? kGoldBadge : kTextPrimary), hudBuf);
                if (fontSemibold) ImGui::PopFont();
            }
        }

        // --- RIGHT GROUP: Dual-Coded Save, Tools, Settings + Uniform 28px FPS Box ---
        const float rightStartX = std::max(ImGui::GetCursorPosX() + 10.0f, wSz.x - rightGroupW - 10.0f);
        if (rightStartX + rightGroupW <= wSz.x + 2.0f) {
            ImGui::SameLine();
            ImGui::SetCursorPosX(rightStartX);

            if (DrawSolidButton("Save", "TBSave", ImVec2(68.0f, btnH), secSt, fontSemibold, Icon::Save, 12.0f)) {
                actions.saveRequested = true;
                forceAssetRefresh = true;
            }
            ImGui::SetItemTooltip("Save Current Scene (Ctrl+S)");

            ImGui::SameLine(0.0f, 2.0f);
            if (DrawSolidButton("Tools", "TBTools", ImVec2(72.0f, btnH), secSt, fontSemibold, Icon::Tools, 12.0f)) {
                ImGui::OpenPopup("##ToolsMenuPopup");
            }
            if (ImGui::BeginPopup("##ToolsMenuPopup")) {
                if (fontSemibold) ImGui::PushFont(fontSemibold);
                ImGui::TextDisabled("Specialized Editors");
                if (fontSemibold) ImGui::PopFont();
                if (ImGui::MenuItem("Tilemap Painter", "B", showTilemap)) OpenWindow("tilemap");
                if (ImGui::MenuItem("Animation Timeline", nullptr, showAnimation)) OpenWindow("animation");
                if (ImGui::MenuItem("Script Editor", nullptr, showScriptEditor)) OpenWindow("script");
                if (ImGui::MenuItem("Performance Profiler", nullptr, showProfiler)) OpenWindow("profiler");
                ImGui::Separator();
                if (fontSemibold) ImGui::PushFont(fontSemibold);
                ImGui::TextDisabled("Workspace Layout");
                if (fontSemibold) ImGui::PopFont();
                for (int i = 0; i < 4; ++i) {
                    const auto lp = static_cast<LayoutPreset>(i);
                    if (ImGui::MenuItem(LayoutPresetName(lp), nullptr, currentLayoutPreset == lp)) {
                        RequestResetLayout(lp);
                    }
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Export Standalone Game...")) openExportModal = true;
                ImGui::EndPopup();
            }

            ImGui::SameLine(0.0f, 2.0f);
            if (DrawSolidButton("Settings", "TBSet", ImVec2(88.0f, btnH),
                                showProjectSettings ? ActiveToggleBlueStyle() : secSt, fontSemibold, Icon::Gear, 12.0f)) {
                showProjectSettings = !showProjectSettings;
            }
            ImGui::SetItemTooltip("Project Settings (Physics Layers, Lighting, Audio, Theme)");

            ImGui::SameLine(0.0f, 10.0f);
            const float showFps = (profiler.fps > 0.0f) ? profiler.fps : fpsSmoothed;
            SolidBtnStyle fpsSt{kCardBg, kBtnSecBg, kInputBg, kCardBorder, kFpsNeutralTxt, false};
            if (showFps > 0.0f && showFps < 30.0f) fpsSt.text = kWarnAmber;

            char fpsLbl[24];
            std::snprintf(fpsLbl, sizeof(fpsLbl), "%.0f FPS", showFps);
            if (fontMono) ImGui::PushFont(fontMono);
            if (DrawSolidButton(fpsLbl, "TBFps", ImVec2(86.0f, btnH), fpsSt, nullptr, Icon::Stats, 11.0f)) {
                OpenWindow("profiler");
            }
            if (fontMono) ImGui::PopFont();
            ImGui::SetItemTooltip("Open Performance Profiler (%.1f ms)",
                                  (profiler.frameMs > 0.0f) ? profiler.frameMs : lastFrameMs);
        }
    }
    ImGui::End();

    ImGui::PopStyleColor();
    ImGui::PopStyleVar(4);
}

void EditorUI::DrawSaveAsModal(SceneSettings& settings, EditorActions& actions) {
    if (openSaveAsPopup) {
        ImGui::OpenPopup("Save Scene As");
        openSaveAsPopup = false;
    }

    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(400.0f, 0.0f), ImGuiCond_Appearing);

    if (ImGui::BeginPopupModal("Save Scene As", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextDisabled("Saves under scenes/ unless a folder path is specified.");
        ImGui::Spacing();
        ImGui::SetNextItemWidth(-1.0f);
        bool enterPressed = ImGui::InputText("##SaveAsPath", saveAsFilename, sizeof(saveAsFilename),
                                             ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        auto commitSave = [&]() {
            std::string raw(saveAsFilename);
            while (!raw.empty() && std::isspace(static_cast<unsigned char>(raw.front()))) raw.erase(raw.begin());
            while (!raw.empty() && std::isspace(static_cast<unsigned char>(raw.back()))) raw.pop_back();
            if (raw.empty()) raw = "my_scene.wary";
            if (ToLowerCopy(raw).size() < 5 || ToLowerCopy(raw).substr(raw.size() - 5) != ".wary") raw += ".wary";
            if (raw.find('/') == std::string::npos && raw.find('\\') == std::string::npos) raw = "scenes/" + raw;
            settings.currentScenePath = raw;
            actions.scenePathAction = raw;
            actions.saveRequested = true;
            forceAssetRefresh = true;
            ImGui::CloseCurrentPopup();
        };

        if (DrawSolidButton("Save Scene", "SaveAsOk", ImVec2(140.0f, 30.0f),
                            PrimaryStyle(accentColor, accentHover, accentDark), fontSemibold, Icon::Save, 12.0f) || enterPressed) {
            commitSave();
        }
        ImGui::SameLine();
        if (DrawSolidButton("Cancel", "SaveAsCancel", ImVec2(100.0f, 30.0f), SecondaryStyle(), fontSemibold) ||
            ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void EditorUI::DrawSavePrefabModal(Registry& registry, EditorActions& actions) {
    if (openSavePrefabPopup) {
        ImGui::OpenPopup("Save Prefab");
        openSavePrefabPopup = false;
    }

    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(400.0f, 0.0f), ImGuiCond_Appearing);

    if (ImGui::BeginPopupModal("Save Prefab", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const std::string entName = registry.Exists(prefabModalEntity) ? registry.Name(prefabModalEntity) : "Object";
        ImGui::Text("Save '%s' and its children as a reusable Prefab:", entName.c_str());
        ImGui::Spacing();
        ImGui::SetNextItemWidth(-1.0f);
        bool enterPressed = ImGui::InputText("##PrefabPath", prefabFilename, sizeof(prefabFilename),
                                             ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        auto commit = [&]() {
            std::string raw(prefabFilename);
            while (!raw.empty() && std::isspace(static_cast<unsigned char>(raw.front()))) raw.erase(raw.begin());
            while (!raw.empty() && std::isspace(static_cast<unsigned char>(raw.back()))) raw.pop_back();
            if (raw.empty()) raw = "prefab.wprefab";
            if (ToLowerCopy(raw).size() < 8 || ToLowerCopy(raw).substr(raw.size() - 8) != ".wprefab") raw += ".wprefab";
            if (raw.find('/') == std::string::npos && raw.find('\\') == std::string::npos) raw = "prefabs/" + raw;
            actions.savePrefabEntity = prefabModalEntity;
            actions.savePrefabPath = raw;
            forceAssetRefresh = true;
            ImGui::CloseCurrentPopup();
        };

        if (DrawSolidButton("Save Prefab", "SavePfbOk", ImVec2(140.0f, 30.0f),
                            ActiveToggleBlueStyle(), fontSemibold, Icon::Save, 12.0f) || enterPressed) {
            commit();
        }
        ImGui::SameLine();
        if (DrawSolidButton("Cancel", "SavePfbCancel", ImVec2(100.0f, 30.0f), SecondaryStyle(), fontSemibold) ||
            ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void EditorUI::DrawExportBuildModal(const SceneSettings& settings, EditorActions& actions) {
    if (openExportModal) {
        ImGui::OpenPopup("Export Standalone Game");
        openExportModal = false;
    }

    ImVec2 center = ImGui::GetMainViewport()->GetCenter();
    ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(460.0f, 0.0f), ImGuiCond_Appearing);

    if (ImGui::BeginPopupModal("Export Standalone Game", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (fontSemibold) ImGui::PushFont(fontSemibold);
        ImGui::TextUnformatted("Offline Windows Game Exporter");
        if (fontSemibold) ImGui::PopFont();
        ImGui::TextDisabled("Creates a self-contained runnable folder for your current scene.");
        ImGui::Spacing();

        ImGui::TextUnformatted("Output Folder");
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputText("##ExportDir", exportDirBuf, sizeof(exportDirBuf));
        ImGui::Spacing();

        ImGui::PushStyleColor(ImGuiCol_ChildBg, kCardBg);
        if (ImGui::BeginChild("##ExportSummary", ImVec2(0.0f, 114.0f), ImGuiChildFlags_Borders)) {
            ImGui::TextColored(kPrefabSteel, "Included in Export Package:");
            ImGui::BulletText("WaryEngine.exe + SDL2.dll runtime");
            ImGui::BulletText("Active Scene (%s) as scene.wary",
                              FileBasename(settings.currentScenePath, "scene.wary").c_str());
            ImGui::BulletText("Assets (textures/audio), Prefabs, and Scripts");
            ImGui::BulletText("PlayGame.bat (--fullscreen-game one-click launcher)");
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();

        ImGui::Spacing();
        if (DrawSolidButton("Export Standalone Build", "DoExport", ImVec2(228.0f, 32.0f),
                            PrimaryStyle(accentColor, accentHover, accentDark), fontSemibold, Icon::Export, 12.0f)) {
            std::string dir(exportDirBuf);
            if (dir.empty()) dir = "exports/MyWaryGame";
            actions.exportBuildDir = dir;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (DrawSolidButton("Cancel", "CancelExport", ImVec2(100.0f, 32.0f), SecondaryStyle(), fontSemibold) ||
            ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void EditorUI::DrawProjectSettingsWindow(float dockTopY,
                                         SceneSettings& settings,
                                         const ProfilerMetrics& profiler,
                                         EditorActions& actions) {
    if (!showProjectSettings) {
        return;
    }

    // Framed cleanly inside the Scene region above the bottom dock
    ImGui::SetNextWindowSize(ImVec2(576.0f, 368.0f), ImGuiCond_Appearing);
    ImGuiViewport* vp = ImGui::GetMainViewport();
    const float centerX = vp ? vp->GetCenter().x : 640.0f;
    ImGui::SetNextWindowPos(ImVec2(centerX, dockTopY + 10.0f), ImGuiCond_Appearing, ImVec2(0.5f, 0.0f));

    if (!ImGui::Begin("Project Settings", &showProjectSettings, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }

    if (ImGui::BeginTabBar("##ProjectSettingsTabs")) {
        if (ImGui::BeginTabItem("Physics 2D")) {
            ImGui::PushItemWidth(220.0f);
            ImGui::SliderFloat("World Gravity", &settings.gravity, -30.0f, 10.0f, "%.1f m/s^2");
            ImGui::PopItemWidth();
            ImGui::Separator();

            if (fontSemibold) ImGui::PushFont(fontSemibold);
            ImGui::TextUnformatted("Layer Collision Matrix (8x8)");
            if (fontSemibold) ImGui::PopFont();
            ImGui::SameLine(0.0f, 10.0f);
            ImGui::TextDisabled("Hover cell for pair");

            constexpr int N = LayerMatrix::kLayerCount;
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(3.0f, 2.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(4.0f, 2.0f));
            if (ImGui::BeginTable("##LayerMatrixTbl", N + 1, ImGuiTableFlags_BordersInner | ImGuiTableFlags_RowBg)) {
                ImGui::TableSetupColumn("Layer", ImGuiTableColumnFlags_WidthFixed, 120.0f);
                for (int col = N - 1; col >= 0; --col) {
                    char colHdr[16];
                    std::snprintf(colHdr, sizeof(colHdr), "L%d", col);
                    ImGui::TableSetupColumn(colHdr, ImGuiTableColumnFlags_WidthFixed, 32.0f);
                }
                ImGui::TableHeadersRow();

                for (int row = 0; row < N; ++row) {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::Text("%d: %s", row, settings.layerMatrix.names[row].c_str());

                    for (int cIdx = 0; cIdx < N; ++cIdx) {
                        const int col = (N - 1) - cIdx;
                        ImGui::TableSetColumnIndex(cIdx + 1);
                        if (col >= row) {
                            ImGui::PushID(row * 16 + col);
                            bool canCol = settings.layerMatrix.CanCollide(row, col);
                            if (ImGui::Checkbox("##m", &canCol)) {
                                settings.layerMatrix.SetCollide(row, col, canCol);
                            }
                            ImGui::SetItemTooltip("%s  x  %s",
                                                  settings.layerMatrix.names[row].c_str(),
                                                  settings.layerMatrix.names[col].c_str());
                            ImGui::PopID();
                        }
                    }
                }
                ImGui::EndTable();
            }
            ImGui::PopStyleVar(2);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Tags & Layers")) {
            if (ImGui::BeginTable("##TagsLayersSplit", 2, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchSame)) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                if (fontSemibold) ImGui::PushFont(fontSemibold);
                ImGui::Text("Tags (%zu)", settings.tags.size());
                if (fontSemibold) ImGui::PopFont();
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 66.0f);
                bool addPressed = ImGui::InputTextWithHint("##NewTag", "New tag...", newTagBuf, sizeof(newTagBuf),
                                                           ImGuiInputTextFlags_EnterReturnsTrue);
                ImGui::SameLine();
                if (DrawSolidButton("Add", "AddTagBtn", ImVec2(56.0f, 0.0f),
                                    PrimaryStyle(accentColor, accentHover, accentDark), fontSemibold) || addPressed) {
                    std::string t(newTagBuf);
                    if (!t.empty() && std::find(settings.tags.begin(), settings.tags.end(), t) == settings.tags.end()) {
                        settings.tags.push_back(t);
                        newTagBuf[0] = '\0';
                        Logger::Info("Added tag '" + t + "'", "Project");
                    }
                }
                ImGui::Spacing();
                if (ImGui::BeginChild("##TagsList", ImVec2(0.0f, 215.0f), ImGuiChildFlags_Borders)) {
                    for (const auto& tg : settings.tags) ImGui::BulletText("%s", tg.c_str());
                }
                ImGui::EndChild();

                ImGui::TableSetColumnIndex(1);
                if (fontSemibold) ImGui::PushFont(fontSemibold);
                ImGui::TextUnformatted("Physics Layers (0 - 7)");
                if (fontSemibold) ImGui::PopFont();
                if (ImGui::BeginChild("##LayersList", ImVec2(0.0f, 250.0f), ImGuiChildFlags_Borders)) {
                    for (int i = 0; i < LayerMatrix::kLayerCount; ++i) {
                        ImGui::TextDisabled("Layer %d:", i);
                        ImGui::SameLine(72.0f);
                        ImGui::TextUnformatted(settings.layerMatrix.names[i].c_str());
                    }
                }
                ImGui::EndChild();
                ImGui::EndTable();
            }
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Lighting")) {
            ImGui::PushItemWidth(220.0f);
            ImGui::Checkbox("Enable 2D Dynamic Lighting", &settings.lighting.enabled);
            ImGui::BeginDisabled(!settings.lighting.enabled);
            ImGui::ColorEdit3("Ambient Color", settings.lighting.ambientColor);
            ImGui::SliderFloat("Ambient Intensity", &settings.lighting.ambientIntensity, 0.0f, 1.5f, "%.2f");
            ImGui::EndDisabled();
            ImGui::Separator();
            ImGui::Checkbox("Enable Screen Vignette", &settings.lighting.vignette);
            ImGui::BeginDisabled(!settings.lighting.vignette);
            ImGui::SliderFloat("Vignette Strength", &settings.lighting.vignetteStrength, 0.0f, 0.85f, "%.2f");
            ImGui::EndDisabled();
            ImGui::PopItemWidth();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Audio")) {
            ImGui::PushItemWidth(240.0f);
            if (ImGui::SliderFloat("Master Volume", &uiMasterVolume, 0.0f, 1.0f, "%.2f")) {
                actions.setMasterVolume = uiMasterVolume;
            }
            if (ImGui::Checkbox("Mute All Audio", &uiAudioMuted)) {
                actions.toggleMuteAudioRequested = true;
            }
            ImGui::PopItemWidth();
            ImGui::Spacing();
            if (DrawSolidButton("Stop All Voices", "StopAllAud", ImVec2(150.0f, 30.0f), SecondaryStyle(), fontSemibold)) {
                actions.stopAllAudioRequested = true;
            }
            ImGui::Spacing();
            ImGui::TextDisabled("Loaded Clips: %d   |   Active Voices: %d",
                                profiler.loadedAudioClips, profiler.activeAudioVoices);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Theme")) {
            if (fontSemibold) ImGui::PushFont(fontSemibold);
            ImGui::TextUnformatted("Editor Accent Color");
            if (fontSemibold) ImGui::PopFont();
            ImGui::Spacing();

            const float themeBtnW = std::max(96.0f, (ImGui::GetContentRegionAvail().x - 24.0f) / 5.0f);
            for (int i = 0; i < 5; ++i) {
                const auto acc = static_cast<ThemeAccent>(i);
                ImVec4 cMain, cHov, cDrk, cBdr, cBrt;
                GetThemeAccentPalette(acc, cMain, cHov, cDrk, cBdr, cBrt);
                if (i > 0) ImGui::SameLine(0.0f, 6.0f);
                SolidBtnStyle st = PrimaryStyle(cMain, cHov, cDrk);
                st.border = (settings.themeAccent == acc) ? ImVec4(0.92f, 0.94f, 0.97f, 0.95f) : cBdr;
                char tid[24];
                std::snprintf(tid, sizeof(tid), "Thm%d", i);
                if (DrawSolidButton(EditorThemeDisplayName(acc), tid, ImVec2(themeBtnW, 32.0f), st, fontSemibold)) {
                    settings.themeAccent = acc;
                    ApplyAccentColors(acc);
                }
            }

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::PushItemWidth(200.0f);
            ImGui::DragFloat("Grid Snap Size", &settings.snapSize, 0.05f, 0.05f, 4.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::DragFloat("Rotate Snap (deg)", &settings.rotateSnapDeg, 1.0f, 1.0f, 90.0f, "%.0f deg", ImGuiSliderFlags_AlwaysClamp);
            ImGui::Checkbox("Clear Console on Play", &settings.clearConsoleOnPlay);
            ImGui::Checkbox("Maximize Game View on Play", &settings.maximizeOnPlay);
            ImGui::PopItemWidth();
            ImGui::EndTabItem();
        }

        ImGui::EndTabBar();
    }

    ImGui::End();
}

void EditorUI::DrawSceneWindow(Registry& registry,
                               const Camera& cam,
                               EntityID& selected,
                               std::vector<std::vector<EntitySnapshot>>& undoStack,
                               std::vector<std::vector<EntitySnapshot>>& redoStack,
                               SceneSettings& settings,
                               EditorMode mode,
                               const RenderStats& renderStats,
                               const ProfilerMetrics& profiler,
                               unsigned int sceneTexId,
                               bool useFBO,
                               float mouseScreenX,
                               float mouseScreenY,
                               ViewportTargets& targets,
                               EditorActions& actions,
                               bool& gizmoActiveOut) {
    (void)profiler;
    ImGuiWindowClass sceneClass;
    sceneClass.DockNodeFlagsOverrideSet = ImGuiDockNodeFlags_NoUndocking;
    ImGui::SetNextWindowClass(&sceneClass);

    const ImGuiWindowFlags sceneFlags =
        (useFBO ? 0 : ImGuiWindowFlags_NoBackground) |
        ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse |
        ImGuiWindowFlags_NoCollapse;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    const bool sceneOpen = ImGui::Begin("Scene", nullptr, sceneFlags);
    ImGui::PopStyleVar();

    targets.sceneVisible = sceneOpen;
    if (!sceneOpen) {
        lastSceneHovered = false;
        ImGui::End();
        return;
    }

    const float winW = ImGui::GetContentRegionAvail().x;
    const bool iconOnlyLeft = (winW < 475.0f);
    const bool compactRight = (winW < 545.0f);
    const SolidBtnStyle secSt = SecondaryStyle();
    const SolidBtnStyle blueOn = ActiveToggleBlueStyle();
    const SolidBtnStyle greenOn = ActiveToggleGreenStyle();

    // --- Top Solid 34px Viewport Control Strip (vertically centered 24px dual-coded buttons!) ---
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kBarBg);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 5.0f));
    if (ImGui::BeginChild("##SceneTopStrip", ImVec2(0.0f, 34.0f), ImGuiChildFlags_AlwaysUseWindowPadding,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImDrawList* bdl = ImGui::GetWindowDrawList();
        const ImVec2 bp = ImGui::GetWindowPos();
        const ImVec2 bsz = ImGui::GetWindowSize();
        bdl->AddLine(ImVec2(bp.x, bp.y + bsz.y - 1.0f), ImVec2(bp.x + bsz.x, bp.y + bsz.y - 1.0f),
                     ImGui::GetColorU32(kHairline), 1.0f);

        const float bh = 24.0f;
        if (DrawSolidButton(iconOnlyLeft ? "" : "Grid", "ScGrid", ImVec2(iconOnlyLeft ? 28.0f : 62.0f, bh),
                            settings.showGrid ? blueOn : secSt, fontSemibold, Icon::Grid, 12.0f)) {
            settings.showGrid = !settings.showGrid;
        }
        if (iconOnlyLeft) ImGui::SetItemTooltip("Toggle 2D Grid");

        ImGui::SameLine(0.0f, 2.0f);
        if (DrawSolidButton(iconOnlyLeft ? "" : "Lights", "ScLights", ImVec2(iconOnlyLeft ? 28.0f : 70.0f, bh),
                            settings.lighting.enabled ? blueOn : secSt, fontSemibold, Icon::Light, 12.0f)) {
            settings.lighting.enabled = !settings.lighting.enabled;
        }
        if (iconOnlyLeft) ImGui::SetItemTooltip("Toggle 2D Dynamic Lighting");

        ImGui::SameLine(0.0f, 2.0f);
        if (DrawSolidButton(iconOnlyLeft ? "" : "Colliders", "ScCol", ImVec2(iconOnlyLeft ? 28.0f : 86.0f, bh),
                            settings.showColliders ? greenOn : secSt, fontSemibold, Icon::Collider, 12.0f)) {
            settings.showColliders = !settings.showColliders;
        }
        if (iconOnlyLeft) ImGui::SetItemTooltip("Toggle Physics Collider Wireframes");

        ImGui::SameLine(0.0f, 2.0f);
        if (DrawSolidButton(iconOnlyLeft ? "" : "Gizmos", "ScAllGiz", ImVec2(iconOnlyLeft ? 28.0f : 76.0f, bh),
                            showAllGizmos ? blueOn : secSt, fontSemibold, Icon::EyeOpen, 12.0f)) {
            showAllGizmos = !showAllGizmos;
        }
        ImGui::SetItemTooltip("Show all Light & Camera markers (off = selected object only)");
        const float leftEndX = ImGui::GetItemRectMax().x - bp.x;

        // Right-aligned Split + Reset + divider + vertically-centered zoom readout box (zero overlap guaranteed!)
        const bool isDual = (currentLayoutPreset == LayoutPreset::DualViewport);
        const bool showSplitText = (!compactRight || (iconOnlyLeft && winW >= 305.0f));
        const bool showResetText = !compactRight;
        const float splitW = showSplitText ? 64.0f : 28.0f;
        const float resetW = showResetText ? 68.0f : 28.0f;
        const float zoomW = 46.0f;
        const float rightNeed = splitW + 2.0f + resetW + 13.0f + zoomW;
        const float rx = bsz.x - rightNeed - 8.0f;

        if (rx > leftEndX + 8.0f) {
            ImGui::SameLine();
            ImGui::SetCursorPosX(rx);
            if (DrawSolidButton(showSplitText ? "Split" : "", "ScSplit", ImVec2(splitW, bh),
                                isDual ? blueOn : secSt, fontSemibold, Icon::Split, 12.0f)) {
                RequestResetLayout(isDual ? LayoutPreset::Default : LayoutPreset::DualViewport);
            }
            ImGui::SetItemTooltip("Toggle side-by-side Scene + Game viewports");

            ImGui::SameLine(0.0f, 2.0f);
            if (DrawSolidButton(showResetText ? "Reset" : "", "ScResetCam", ImVec2(resetW, bh),
                                secSt, fontSemibold, Icon::Reset, 11.0f)) {
                actions.resetCameraRequested = true;
            }
            ImGui::SetItemTooltip("Reset Scene Camera");

            ImGui::SameLine(0.0f, 6.0f);
            const ImVec2 dPos = ImGui::GetCursorScreenPos();
            bdl->AddLine(ImVec2(std::floor(dPos.x) + 0.5f, dPos.y + 3.0f),
                         ImVec2(std::floor(dPos.x) + 0.5f, dPos.y + bh - 3.0f),
                         ImGui::GetColorU32(kCardBorder), 1.0f);
            ImGui::Dummy(ImVec2(1.0f, bh));
            ImGui::SameLine(0.0f, 6.0f);

            const ImVec2 zp = ImGui::GetCursorScreenPos();
            bdl->AddRectFilled(zp, ImVec2(zp.x + zoomW, zp.y + bh), ImGui::GetColorU32(kInputBg), 0.0f);
            bdl->AddRect(zp, ImVec2(zp.x + zoomW, zp.y + bh), ImGui::GetColorU32(kInputBorder), 0.0f);
            char zBuf[16];
            std::snprintf(zBuf, sizeof(zBuf), "%.0f%%", cam.zoom * 100.0f);
            if (fontMono) ImGui::PushFont(fontMono);
            const ImVec2 zts = ImGui::CalcTextSize(zBuf);
            bdl->AddText(ImVec2(std::floor(zp.x + (zoomW - zts.x) * 0.5f),
                                std::floor(zp.y + (bh - zts.y) * 0.5f)),
                         ImGui::GetColorU32(kTextPrimary), zBuf);
            if (fontMono) ImGui::PopFont();
            ImGui::Dummy(ImVec2(zoomW, bh));
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    // --- Center: Pure Unobstructed OpenGL FBO Canvas ---
    // Keep outer ItemSpacing(0, 0) active through Image/Dummy so the full 26px bottom strip stays flush inside Scene bounds
    const float statusBarH = 26.0f;
    const ImVec2 availAfterTop = ImGui::GetContentRegionAvail();
    const float canvasW = std::max(0.0f, availAfterTop.x);
    const float canvasH = std::max(0.0f, availAfterTop.y - statusBarH);
    const ImVec2 canvasOrigin = ImGui::GetCursorScreenPos();

    targets.sceneRect = ViewportRect{canvasOrigin.x, canvasOrigin.y, canvasW, canvasH};
    const ViewportRect& vp = targets.sceneRect;
    const bool validVp = (vp.width > 1.0f && vp.height > 1.0f);

    if (validVp) {
        if (useFBO && sceneTexId != 0) {
            ImGui::Image(static_cast<ImTextureID>(static_cast<intptr_t>(sceneTexId)),
                         ImVec2(vp.width, vp.height), ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
        } else {
            ImGui::Dummy(ImVec2(vp.width, vp.height));
        }
    }
    ImGui::PopStyleVar(); // outer ItemSpacing(0, 0)

    const bool canvasHovered = validVp && ImGui::IsItemHovered();
    lastSceneHovered = canvasHovered;
    ImDrawList* dl = ImGui::GetWindowDrawList();

    if (validVp) {
        // Parent-child link lines for selected object only
        if (selected != kNullEntity && registry.Exists(selected) && registry.transforms.Has(selected)) {
            const Transform selW = registry.GetWorldTransform(selected);
            const EntityID par = registry.GetParent(selected);
            if (par != kNullEntity && registry.transforms.Has(par) && !IsEmptyGroupFolder(registry, par)) {
                const Transform pw = registry.GetWorldTransform(par);
                DrawParentLink(dl, pw.x, pw.y, selW.x, selW.y, cam, vp);
            }
            for (EntityID ch : registry.GetChildren(selected)) {
                if (registry.transforms.Has(ch)) {
                    const Transform cw = registry.GetWorldTransform(ch);
                    DrawParentLink(dl, selW.x, selW.y, cw.x, cw.y, cam, vp);
                }
            }
        }

        // Camera2D Frustums: selected camera only by default, or all cameras when "All Gizmos" ON
        if (settings.showCameraFrustums) {
            float frustumAspect = GameAspectRatioValue(settings.gameAspect);
            if (frustumAspect <= 0.01f) frustumAspect = 16.0f / 9.0f;
            for (EntityID id : registry.cameras.Ids()) {
                if (!showAllGizmos && id != selected) continue;
                if (!registry.ActiveInHierarchy(id) || !registry.transforms.Has(id)) continue;
                const Transform wt = registry.GetWorldTransform(id);
                const Camera2D& c2 = registry.cameras.Get(id);
                DrawCameraFrustum(dl, wt.x, wt.y, std::max(0.05f, c2.zoom), frustumAspect, cam, vp, c2.isPrimary);
            }
        }

        // Light2D Gizmos: selected light only by default, or all lights when "All Gizmos" ON
        if (settings.showLights) {
            for (EntityID id : registry.lights.Ids()) {
                if (!showAllGizmos && id != selected) continue;
                if (!registry.ActiveInHierarchy(id) || !registry.transforms.Has(id)) continue;
                const Light2D& l = registry.lights.Get(id);
                if (!l.enabled) continue;
                const Transform wt = registry.GetWorldTransform(id);
                DrawLightGizmo(dl, wt.x, wt.y, l.radius, l.color, cam, vp, id == selected);
            }
        }

        // Collider & Velocity Overlays (only when user toggled Colliders/Velocities ON)
        if (settings.showColliders || settings.showVelocities) {
            for (EntityID id : registry.physics.Ids()) {
                if (!registry.ActiveInHierarchy(id) || !registry.transforms.Has(id)) continue;
                const Transform wt = registry.GetWorldTransform(id);
                const Physics& p = registry.physics.Get(id);
                const bool isStaticBody = p.isStatic || (p.bodyType == BodyType::Static);
                if (settings.showColliders) {
                    if (p.colliderShape == ColliderShape::Circle) {
                        const float radius = 0.5f * std::max(std::abs(wt.sx * p.colliderSizeScaleX),
                                                             std::abs(wt.sy * p.colliderSizeScaleY));
                        DrawCircleCollider(dl, wt.x + p.colliderOffsetX, wt.y + p.colliderOffsetY,
                                           radius, cam, vp, isStaticBody, p.isTrigger);
                    } else {
                        Transform colT = wt;
                        colT.x += p.colliderOffsetX;
                        colT.y += p.colliderOffsetY;
                        colT.sx *= p.colliderSizeScaleX;
                        colT.sy *= p.colliderSizeScaleY;
                        DrawColliderBox(dl, colT, cam, vp, isStaticBody, p.isTrigger);
                    }
                }
                if (settings.showVelocities) {
                    DrawVelocityVector(dl, wt, p.vx, p.vy, cam, vp);
                }
            }
        }

        // Edit Mode: Tilemap Painting OR Gizmo + Rotated Picking
        if (mode == EditorMode::Edit) {
            if (currentTool == EditorTool::TilePaint) {
                EntityID tmId = kNullEntity;
                if (selected != kNullEntity && registry.tilemaps.Has(selected)) tmId = selected;
                else if (!registry.tilemaps.Ids().empty()) tmId = registry.tilemaps.Ids().front();

                if (tmId != kNullEntity && registry.transforms.Has(tmId)) {
                    Tilemap2D& tm = registry.tilemaps.Get(tmId);
                    const Transform wt = registry.GetWorldTransform(tmId);
                    float wx = 0.0f, wy = 0.0f;
                    ScreenToWorld(mouseScreenX, mouseScreenY, cam, vp, wx, wy);
                    const int gx = static_cast<int>(std::floor((wx - wt.x) / std::max(0.05f, tm.cellWidth)));
                    const int gy = static_cast<int>(std::floor((wy - wt.y) / std::max(0.05f, tm.cellHeight)));

                    DrawTilemapOverlay(dl, wt.x, wt.y, tm.cellWidth, tm.cellHeight, gx, gy, canvasHovered, cam, vp);

                    const bool leftDown = ImGui::IsMouseDown(ImGuiMouseButton_Left);
                    const bool rightDown = ImGui::IsMouseDown(ImGuiMouseButton_Right);
                    if (canvasHovered && (leftDown || rightDown)) {
                        if (!tileStrokeActive) {
                            preTileStrokeState = registry.Snapshot();
                            tileStrokeActive = true;
                            tileStrokeModified = false;
                        }
                        if (rightDown || tileEraseMode) {
                            if (tm.RemoveTile(gx, gy)) tileStrokeModified = true;
                        } else {
                            tm.SetTile(gx, gy, tileBrush);
                            tileStrokeModified = true;
                        }
                    } else if (tileStrokeActive && !leftDown && !rightDown) {
                        if (tileStrokeModified) PushUndo(undoStack, redoStack, preTileStrokeState);
                        tileStrokeActive = false;
                        tileStrokeModified = false;
                    }
                }
            } else {
                const ImGuiIO& io = ImGui::GetIO();
                const bool effectiveSnap = io.KeyCtrl ? !settings.snapEnabled : settings.snapEnabled;
                const bool shiftHeld = io.KeyShift;

                if (selected != kNullEntity && registry.Exists(selected) &&
                    registry.transforms.Has(selected) && !IsEmptyGroupFolder(registry, selected)) {
                    Transform wt = registry.GetWorldTransform(selected);
                    if (registry.Locked(selected)) {
                        DrawSelectionOutline(dl, wt, cam, vp, IM_COL32(194, 162, 100, 200));
                    } else {
                        DrawSelectionOutline(dl, wt, cam, vp, IM_COL32(170, 200, 232, 225));

                        std::vector<EntitySnapshot> preGizmoCandidate;
                        const bool clickedInScene = ImGui::IsMouseClicked(ImGuiMouseButton_Left) && canvasHovered;
                        if (!gizmo.IsDragging() && !wasActive && clickedInScene) {
                            preGizmoCandidate = registry.Snapshot();
                        }

                        gizmoActiveOut = gizmo.Update(wt, cam, vp,
                                                      ImGui::IsMouseDown(ImGuiMouseButton_Left),
                                                      clickedInScene,
                                                      ImGui::IsMouseReleased(ImGuiMouseButton_Left),
                                                      mouseScreenX, mouseScreenY,
                                                      effectiveSnap, settings.snapSize,
                                                      settings.rotateSnapDeg, shiftHeld,
                                                      settings.localGizmoSpace);

                        if (gizmoActiveOut) {
                            registry.SetWorldTransform(selected, wt);
                            gizmoDidDrag = true;
                            if (!wasActive) {
                                preEditState = preGizmoCandidate.empty() ? registry.Snapshot() : std::move(preGizmoCandidate);
                                wasActive = true;
                            }
                        }
                        gizmo.Draw(dl, wt, cam, vp, settings.localGizmoSpace);
                    }
                }

                // Rotated picking in reverse Z-layer order; empty click deselects
                if (!gizmoActiveOut && !gizmo.IsHoveringHandle() &&
                    ImGui::IsMouseClicked(ImGuiMouseButton_Left) && canvasHovered) {
                    float wx = 0.0f, wy = 0.0f;
                    ScreenToWorld(mouseScreenX, mouseScreenY, cam, vp, wx, wy);

                    EntityID picked = kNullEntity;
                    int pickedLayer = std::numeric_limits<int>::min();
                    for (EntityID id : registry.Entities()) {
                        if (!registry.ActiveInHierarchy(id) || registry.Locked(id) || !registry.transforms.Has(id)) continue;
                        if (IsEmptyGroupFolder(registry, id)) continue;
                        Transform wt = registry.GetWorldTransform(id);
                        if (std::abs(wt.sx) < 0.15f) wt.sx = 0.25f;
                        if (std::abs(wt.sy) < 0.15f) wt.sy = 0.25f;
                        const int layer = registry.sprites.Has(id) ? registry.sprites.Get(id).layer : 0;
                        if (layer >= pickedLayer && CheckPointInsideRotated(wt, wx, wy)) {
                            picked = id;
                            pickedLayer = layer;
                        }
                    }
                    selected = picked;
                }
            }
        }
    }

    // --- Bottom Solid 26px Status Strip (regular UI font, crisp middots, pixel-centered vertically!) ---
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kBarBg);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 0.0f));
    if (ImGui::BeginChild("##SceneBottomStrip", ImVec2(0.0f, statusBarH), ImGuiChildFlags_AlwaysUseWindowPadding,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImDrawList* sdl = ImGui::GetWindowDrawList();
        const ImVec2 sp = ImGui::GetWindowPos();
        const ImVec2 ssz = ImGui::GetWindowSize();
        sdl->AddLine(sp, ImVec2(sp.x + ssz.x, sp.y), ImGui::GetColorU32(kHairline), 1.0f);

        const float textY = std::floor((statusBarH - ImGui::GetTextLineHeight()) * 0.5f);
        ImGui::SetCursorPosY(textY);

        const bool inVp = validVp &&
            mouseScreenX >= vp.x && mouseScreenX <= vp.x + vp.width &&
            mouseScreenY >= vp.y && mouseScreenY <= vp.y + vp.height;

        char leftBuf[160];
        if (inVp) {
            float wx = 0.0f, wy = 0.0f;
            ScreenToWorld(mouseScreenX, mouseScreenY, cam, vp, wx, wy);
            if (ssz.x >= 540.0f) {
                std::snprintf(leftBuf, sizeof(leftBuf),
                              "Cursor: %.2f, %.2f  \xC2\xB7  Tool: %s  \xC2\xB7  RMB Pan  \xC2\xB7  Scroll Zoom  \xC2\xB7  F Focus",
                              wx, wy, EditorToolName(currentTool));
            } else {
                std::snprintf(leftBuf, sizeof(leftBuf), "Cursor: %.2f, %.2f  \xC2\xB7  %s",
                              wx, wy, EditorToolName(currentTool));
            }
        } else {
            if (ssz.x >= 520.0f) {
                std::snprintf(leftBuf, sizeof(leftBuf),
                              "Scene Ready  \xC2\xB7  Tool: %s  \xC2\xB7  RMB Pan  \xC2\xB7  Scroll Zoom  \xC2\xB7  F Focus",
                              EditorToolName(currentTool));
            } else {
                std::snprintf(leftBuf, sizeof(leftBuf), "Scene Ready  \xC2\xB7  Tool: %s",
                              EditorToolName(currentTool));
            }
        }
        ImGui::TextColored(kTextSecondary, "%s", leftBuf);

        char rightBuf[64];
        if (ssz.x >= 440.0f) {
            std::snprintf(rightBuf, sizeof(rightBuf), "%d Draw %s  \xC2\xB7  %zu %s",
                          renderStats.drawCalls, (renderStats.drawCalls == 1) ? "Call" : "Calls",
                          registry.Entities().size(), (registry.Entities().size() == 1) ? "Object" : "Objects");
        } else {
            std::snprintf(rightBuf, sizeof(rightBuf), "%d DC  \xC2\xB7  %zu Obj",
                          renderStats.drawCalls, registry.Entities().size());
        }
        const float rw = ImGui::CalcTextSize(rightBuf).x;
        const float rx = ssz.x - rw - 10.0f;
        if (rx > ImGui::GetCursorPosX() + 14.0f) {
            ImGui::SameLine();
            ImGui::SetCursorPos(ImVec2(rx, textY));
            ImGui::TextColored(kTextSecondary, "%s", rightBuf);
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    ImGui::End();
}

void EditorUI::DrawGameWindow(const Registry& registry,
                              SceneSettings& settings,
                              EditorMode mode,
                              const PlayStats& playStats,
                              const RenderStats& renderStats,
                              const ProfilerMetrics& profiler,
                              unsigned int gameTexId,
                              bool useFBO,
                              bool maximizedOverlay,
                              float dockTopY,
                              float dockW,
                              float dockH,
                              ViewportTargets& targets,
                              EditorActions& actions) {
    if (!showGameView && !maximizedOverlay) {
        targets.gameVisible = false;
        lastGameHovered = false;
        return;
    }

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    const char* winTitle = "Game";
    if (maximizedOverlay) {
        ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(ImVec2(vp ? vp->Pos.x : 0.0f, dockTopY));
        ImGui::SetNextWindowSize(ImVec2(dockW, dockH));
        flags |= ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoDocking;
        winTitle = "##GameMaximized";
    }

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    const bool open = ImGui::Begin(winTitle, maximizedOverlay ? nullptr : &showGameView, flags);
    ImGui::PopStyleVar();

    targets.gameVisible = open;
    if (!open) {
        lastGameHovered = false;
        ImGui::End();
        return;
    }

    const SolidBtnStyle secSt = SecondaryStyle();
    const SolidBtnStyle blueOn = ActiveToggleBlueStyle();
    const float gwBar = ImGui::GetContentRegionAvail().x;
    const bool compact = (gwBar < 395.0f);
    const bool ultraNarrow = (gwBar < 312.0f);

    // Top Solid 34px Control Strip (vertically centered 24px dual-coded buttons!)
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kBarBg);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(compact ? 6.0f : 8.0f, 5.0f));
    if (ImGui::BeginChild("##GameTopStrip", ImVec2(0.0f, 34.0f), ImGuiChildFlags_AlwaysUseWindowPadding,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        ImDrawList* bdl = ImGui::GetWindowDrawList();
        const ImVec2 bp = ImGui::GetWindowPos();
        const ImVec2 bsz = ImGui::GetWindowSize();
        bdl->AddLine(ImVec2(bp.x, bp.y + bsz.y - 1.0f), ImVec2(bp.x + bsz.x, bp.y + bsz.y - 1.0f),
                     ImGui::GetColorU32(kHairline), 1.0f);

        const float bh = 24.0f;
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 4.0f));
        ImGui::SetNextItemWidth(compact ? 114.0f : 124.0f);
        if (ImGui::BeginCombo("##AspectCombo", GameAspectName(settings.gameAspect))) {
            for (int i = 0; i <= static_cast<int>(GameAspect::Aspect9x16); ++i) {
                const auto a = static_cast<GameAspect>(i);
                if (ImGui::Selectable(GameAspectName(a), settings.gameAspect == a)) settings.gameAspect = a;
            }
            ImGui::EndCombo();
        }
        ImGui::PopStyleVar();

        const float gap = compact ? 3.0f : 4.0f;
        ImGui::SameLine(0.0f, gap);
        if (DrawSolidButton(ultraNarrow ? "" : (uiAudioMuted ? "Muted" : "Mute"), "GmMute",
                            ImVec2(ultraNarrow ? 28.0f : 64.0f, bh),
                            uiAudioMuted ? AmberStyle() : secSt, fontSemibold,
                            uiAudioMuted ? Icon::AudioMuted : Icon::Audio, 12.0f)) {
            uiAudioMuted = !uiAudioMuted;
            actions.toggleMuteAudioRequested = true;
        }
        ImGui::SetItemTooltip(uiAudioMuted ? "Unmute Game Audio" : "Mute Game Audio");

        ImGui::SameLine(0.0f, gap);
        if (DrawSolidButton(ultraNarrow ? "" : "Stats", "GmStats",
                            ImVec2(ultraNarrow ? 28.0f : 62.0f, bh),
                            showGameStats ? blueOn : secSt, fontSemibold, Icon::Stats, 12.0f)) {
            showGameStats = !showGameStats;
        }
        ImGui::SetItemTooltip("Toggle Game Overlay Stats");

        ImGui::SameLine(0.0f, gap);
        if (DrawSolidButton(ultraNarrow ? "" : (compact ? "Max" : "Max on Play"), "GmMax",
                            ImVec2(ultraNarrow ? 28.0f : (compact ? 58.0f : 106.0f), bh),
                            settings.maximizeOnPlay ? blueOn : secSt, fontSemibold, Icon::Maximize, 11.0f)) {
            settings.maximizeOnPlay = !settings.maximizeOnPlay;
        }
        ImGui::SetItemTooltip("Maximize Game Viewport on Play");
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(); // outer ItemSpacing(0, 0)

    const ImVec2 areaOrigin = ImGui::GetCursorScreenPos();
    const ImVec2 areaSize = ImGui::GetContentRegionAvail();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    dl->AddRectFilled(areaOrigin, ImVec2(areaOrigin.x + areaSize.x, areaOrigin.y + areaSize.y), IM_COL32(35, 38, 44, 255));

    float gx = areaOrigin.x;
    float gy = areaOrigin.y;
    float gw = std::max(0.0f, areaSize.x);
    float gh = std::max(0.0f, areaSize.y);
    const float desiredAspect = GameAspectRatioValue(settings.gameAspect);
    if (desiredAspect > 0.01f && gw > 2.0f && gh > 2.0f) {
        const float curAspect = gw / gh;
        if (curAspect > desiredAspect) {
            const float newW = gh * desiredAspect;
            gx += (gw - newW) * 0.5f;
            gw = newW;
        } else {
            const float newH = gw / desiredAspect;
            gy += (gh - newH) * 0.5f;
            gh = newH;
        }
    }

    targets.gameRect = ViewportRect{gx, gy, gw, gh};

    if (gw > 1.0f && gh > 1.0f) {
        if (useFBO && gameTexId != 0) {
            ImGui::SetCursorScreenPos(ImVec2(gx, gy));
            ImGui::Image(static_cast<ImTextureID>(static_cast<intptr_t>(gameTexId)),
                         ImVec2(gw, gh), ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
        } else {
            const char* ph = "Game Camera View";
            const ImVec2 ts = ImGui::CalcTextSize(ph);
            dl->AddText(ImVec2(gx + (gw - ts.x) * 0.5f, gy + (gh - ts.y) * 0.5f), IM_COL32(130, 140, 160, 200), ph);
        }

        dl->PushClipRect(ImVec2(gx, gy), ImVec2(gx + gw, gy + gh), true);

        // Render Canvas UIElement HUDs anchored inside letterboxed Game rect
        for (EntityID id : registry.uiElements.Ids()) {
            if (!registry.ActiveInHierarchy(id)) continue;
            const UIElement& ui = registry.uiElements.Get(id);

            float rx = gx, ry = gy;
            switch (ui.anchor) {
                case UIAnchor::TopLeft:      rx = gx + ui.offsetX;                          ry = gy + ui.offsetY; break;
                case UIAnchor::TopCenter:    rx = gx + (gw - ui.width) * 0.5f + ui.offsetX; ry = gy + ui.offsetY; break;
                case UIAnchor::TopRight:     rx = gx + gw - ui.width + ui.offsetX;          ry = gy + ui.offsetY; break;
                case UIAnchor::Center:       rx = gx + (gw - ui.width) * 0.5f + ui.offsetX; ry = gy + (gh - ui.height) * 0.5f + ui.offsetY; break;
                case UIAnchor::BottomLeft:   rx = gx + ui.offsetX;                          ry = gy + gh - ui.height + ui.offsetY; break;
                case UIAnchor::BottomCenter: rx = gx + (gw - ui.width) * 0.5f + ui.offsetX; ry = gy + gh - ui.height + ui.offsetY; break;
                case UIAnchor::BottomRight:  rx = gx + gw - ui.width + ui.offsetX;          ry = gy + gh - ui.height + ui.offsetY; break;
            }

            std::string displayText = ui.text;
            float progressVal = std::clamp(ui.value, 0.0f, 1.0f);
            if (ui.bindToScore) {
                displayText = "Score: " + std::to_string(playStats.score);
            } else if (ui.bindToCoins) {
                displayText = "Coins: " + std::to_string(playStats.collected) + " / " + std::to_string(playStats.totalCollectibles);
                if (playStats.totalCollectibles > 0) {
                    progressVal = std::clamp(static_cast<float>(playStats.collected) / static_cast<float>(playStats.totalCollectibles), 0.0f, 1.0f);
                }
            } else if (ui.bindToTimer) {
                char tBuf[48];
                std::snprintf(tBuf, sizeof(tBuf), "Time: %.1fs", playStats.elapsedTime);
                displayText = tBuf;
            }

            const ImVec2 pMin(rx, ry);
            const ImVec2 pMax(rx + ui.width, ry + ui.height);
            const ImU32 fgCol = ImGui::GetColorU32(ImVec4(ui.color[0], ui.color[1], ui.color[2], ui.color[3]));
            const ImU32 bgCol = ImGui::GetColorU32(ImVec4(ui.bgColor[0], ui.bgColor[1], ui.bgColor[2], ui.bgColor[3]));

            if (ui.kind == UIKind::Panel) {
                dl->AddRectFilled(pMin, pMax, bgCol, 0.0f);
                dl->AddRect(pMin, pMax, IM_COL32(255, 255, 255, 36), 0.0f);
                if (!displayText.empty()) {
                    const ImVec2 ts = ImGui::CalcTextSize(displayText.c_str());
                    dl->AddText(ImVec2(pMin.x + 10.0f, pMin.y + (ui.height - ts.y) * 0.5f), fgCol, displayText.c_str());
                }
            } else if (ui.kind == UIKind::ProgressBar) {
                dl->AddRectFilled(pMin, pMax, bgCol, 0.0f);
                if (progressVal > 0.001f) {
                    dl->AddRectFilled(ImVec2(pMin.x + 2.0f, pMin.y + 2.0f),
                                      ImVec2(pMin.x + 2.0f + (ui.width - 4.0f) * progressVal, pMax.y - 2.0f),
                                      fgCol, 0.0f);
                }
                dl->AddRect(pMin, pMax, IM_COL32(255, 255, 255, 45), 0.0f);
                if (!displayText.empty()) {
                    const ImVec2 ts = ImGui::CalcTextSize(displayText.c_str());
                    dl->AddText(ImVec2(pMin.x + (ui.width - ts.x) * 0.5f, pMin.y + (ui.height - ts.y) * 0.5f),
                                IM_COL32(242, 245, 248, 245), displayText.c_str());
                }
            } else {
                if (ui.bgColor[3] > 0.02f) {
                    dl->AddRectFilled(pMin, pMax, bgCol, 0.0f);
                    dl->AddRect(pMin, pMax, IM_COL32(255, 255, 255, 26), 0.0f);
                }
                if (fontSemibold) ImGui::PushFont(fontSemibold);
                const ImVec2 ts = ImGui::CalcTextSize(displayText.c_str());
                dl->AddText(ImVec2(pMin.x + 8.0f, pMin.y + (ui.height - ts.y) * 0.5f), fgCol, displayText.c_str());
                if (fontSemibold) ImGui::PopFont();
            }
        }

        if (showGameStats && gw > 210.0f && gh > 110.0f) {
            const ImVec2 sMin(gx + gw - 196.0f, gy + 10.0f);
            const ImVec2 sMax(gx + gw - 10.0f, gy + 114.0f);
            dl->AddRectFilled(sMin, sMax, ImGui::GetColorU32(kCardBg), 0.0f);
            dl->AddRect(sMin, sMax, ImGui::GetColorU32(kCardBorder), 0.0f);
            if (fontMono) ImGui::PushFont(fontMono);
            char st[192];
            std::snprintf(st, sizeof(st), "FPS:    %.0f (%.1fms)\nDraw:   %d DC / %d B\nQuads:  %d Ent / %d Tile\nLights: %d  |  Audio: %d\nMode:   %s",
                          (profiler.fps > 0.0f) ? profiler.fps : fpsSmoothed,
                          (profiler.frameMs > 0.0f) ? profiler.frameMs : lastFrameMs,
                          renderStats.drawCalls, renderStats.textureBatches,
                          renderStats.entityQuads, renderStats.tileQuads,
                          renderStats.lightCount, profiler.activeAudioVoices,
                          (mode == EditorMode::Play) ? "PLAYING" : (mode == EditorMode::Paused ? "PAUSED" : "PREVIEW"));
            dl->AddText(ImVec2(sMin.x + 10.0f, sMin.y + 8.0f), IM_COL32(226, 232, 246, 245), st);
            if (fontMono) ImGui::PopFont();
        }

        dl->PopClipRect();
    }

    lastGameHovered = ImGui::IsWindowHovered();
    ImGui::End();
}

void EditorUI::DrawHierarchyPanel(Registry& registry,
                                  const Camera& cam,
                                  EntityID& selected,
                                  std::vector<std::vector<EntitySnapshot>>& undoStack,
                                  std::vector<std::vector<EntitySnapshot>>& redoStack,
                                  const SceneSettings& settings,
                                  EditorMode mode,
                                  EditorActions& actions) {
    if (!showHierarchy) {
        return;
    }
    if (!ImGui::Begin("Hierarchy", &showHierarchy, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }

    const bool isEditMode = (mode == EditorMode::Edit);
    const auto& allIds = registry.Entities();

    // Detect scene reload/switch so empty folder groups auto-collapse cleanly on new scene load
    const std::string firstName = allIds.empty() ? "" : registry.Name(allIds.front());
    if (settings.currentScenePath != lastTreeScenePath || firstName != lastTreeFirstEntityName) {
        collapsedNodes.clear();
        seenGroupEntities.clear();
        lastTreeScenePath = settings.currentScenePath;
        lastTreeFirstEntityName = firstName;
    }
    for (EntityID id : allIds) {
        if (IsEmptyGroupFolder(registry, id) && seenGroupEntities.find(id) == seenGroupEntities.end()) {
            seenGroupEntities.insert(id);
            collapsedNodes.insert(id);
        }
    }

    // Full-width Solid Primary "[+] Add Object" CTA
    ImGui::BeginDisabled(!isEditMode);
    if (DrawSolidButton("Add Object", "HierAddObj", ImVec2(-1.0f, 30.0f),
                        PrimaryStyle(accentColor, accentHover, accentDark), fontSemibold, Icon::Plus, 12.0f)) {
        ImGui::OpenPopup("HierarchyCreatePopup");
    }
    ImGui::EndDisabled();

    if (ImGui::BeginPopup("HierarchyCreatePopup")) {
        DrawEntityTemplateMenuItems(registry, cam, undoStack, redoStack, selected, isEditMode);
        ImGui::EndPopup();
    }

    // Embedded-icon Search Box + Clean Sub-header & Divider
    DrawSearchInput("##HSearch", "Search objects...", hierarchySearch, sizeof(hierarchySearch), -1.0f, fontSemibold);
    ImGui::Spacing();
    if (fontSemibold) ImGui::PushFont(fontSemibold);
    ImGui::TextColored(kTextSecondary, "%zu %s", allIds.size(), (allIds.size() == 1) ? "Object" : "Objects");
    if (fontSemibold) ImGui::PopFont();
    ImGui::Separator();

    // Calm 26px Scene Graph Rows
    if (ImGui::BeginChild("##HierarchyTree", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None)) {
        const bool filtering = (hierarchySearch[0] != '\0');
        if (filtering) {
            for (EntityID id : allIds) {
                if (MatchesHierarchyFilter(registry, id, hierarchySearch)) {
                    DrawHierarchyNode(id, 0, registry, cam, selected, undoStack, redoStack, mode, actions);
                }
            }
        } else {
            for (EntityID id : allIds) {
                if (registry.GetParent(id) == kNullEntity) {
                    DrawHierarchyNode(id, 0, registry, cam, selected, undoStack, redoStack, mode, actions);
                }
            }
        }

        // Subtle Unparent Drop Zone
        ImGui::Spacing();
        const float remH = std::max(28.0f, ImGui::GetContentRegionAvail().y);
        ImGui::InvisibleButton("##UnparentDropZone", ImVec2(-1.0f, remH));
        if (ImGui::BeginDragDropTarget()) {
            ImVec2 rMin = ImGui::GetItemRectMin();
            ImVec2 rMax = ImGui::GetItemRectMax();
            ImGui::GetWindowDrawList()->AddRect(rMin, rMax, ImGui::GetColorU32(accentBright), 0.0f);
            ImGui::GetWindowDrawList()->AddText(ImVec2(rMin.x + 10.0f, rMin.y + 6.0f),
                                                ImGui::GetColorU32(accentBright), "Drop here to move to root");
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("WARY_ENTITY_ID")) {
                EntityID dropped = *static_cast<const EntityID*>(payload->Data);
                if (registry.Exists(dropped) && registry.GetParent(dropped) != kNullEntity) {
                    if (isEditMode) PushUndo(undoStack, redoStack, registry.Snapshot());
                    registry.SetParent(dropped, kNullEntity, true);
                    Logger::Info("Moved '" + registry.Name(dropped) + "' to root", "Hierarchy");
                }
            }
            ImGui::EndDragDropTarget();
        }
    }
    ImGui::EndChild();

    ImGui::End();
}

void EditorUI::DrawHierarchyNode(EntityID id,
                                 int depth,
                                 Registry& registry,
                                 const Camera& cam,
                                 EntityID& selected,
                                 std::vector<std::vector<EntitySnapshot>>& undoStack,
                                 std::vector<std::vector<EntitySnapshot>>& redoStack,
                                 EditorMode mode,
                                 EditorActions& actions) {
    if (!registry.Exists(id)) return;

    const bool isEditMode = (mode == EditorMode::Edit);
    const std::vector<EntityID> children = registry.GetChildren(id);
    const bool hasChildren = !children.empty();
    const bool isExpanded = (collapsedNodes.find(id) == collapsedNodes.end());
    const bool activeSelf = registry.Active(id);
    const bool activeHier = registry.ActiveInHierarchy(id);
    const bool locked = registry.Locked(id);
    const bool isSelected = (id == selected);
    const bool isPrefab = !registry.PrefabSource(id).empty();
    const bool isGroup = IsEmptyGroupFolder(registry, id);

    ImGui::PushID(static_cast<int>(id));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float rowH = 26.0f;
    const float indentPx = static_cast<float>(depth) * 16.0f;

    const ImVec2 rowStart = ImGui::GetCursorScreenPos();
    const float rowAvailW = ImGui::GetContentRegionAvail().x;
    const ImVec2 mouse = ImGui::GetMousePos();
    const bool rowMouseOver = ImGui::IsWindowHovered() &&
        mouse.x >= rowStart.x && mouse.x <= rowStart.x + rowAvailW &&
        mouse.y >= rowStart.y && mouse.y <= rowStart.y + rowH;

    // Clean vertical tree indentation guide
    if (depth > 0) {
        for (int d = 1; d <= depth; ++d) {
            const float gx = rowStart.x + static_cast<float>(d - 1) * 16.0f + 8.0f;
            dl->AddLine(ImVec2(gx, rowStart.y), ImVec2(gx, rowStart.y + rowH), IM_COL32(255, 255, 255, 42), 1.0f);
        }
    }

    if (indentPx > 0.0f) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indentPx);
    }

    // Chevron expand/collapse arrow
    if (hasChildren) {
        const ImVec2 cp = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##Exp", ImVec2(16.0f, rowH))) {
            if (isExpanded) collapsedNodes.insert(id);
            else collapsedNodes.erase(id);
        }
        EditorIcons::DrawIcon(dl, isExpanded ? Icon::ChevronDown : Icon::ChevronRight,
                              ImVec2(cp.x + 8.0f, cp.y + rowH * 0.5f), 9.0f, IM_COL32(215, 222, 234, 240));
    } else {
        ImGui::Dummy(ImVec2(16.0f, rowH));
    }

    // Single crisp category icon
    ImGui::SameLine(0.0f, 3.0f);
    ImVec4 iconCol;
    const Icon typeIcon = PrimaryEntityIcon(registry, id, iconCol);
    if (!activeHier) iconCol.w *= 0.40f;
    const ImVec2 ip = ImGui::GetCursorScreenPos();
    EditorIcons::DrawIcon(dl, typeIcon, ImVec2(ip.x + 8.0f, ip.y + rowH * 0.5f), 13.0f, ImGui::GetColorU32(iconCol));
    ImGui::Dummy(ImVec2(17.0f, rowH));
    ImGui::SameLine(0.0f, 5.0f);

    // Reserve space on right for hover/inactive Eye toggle (zero noisy column!)
    const bool showEyeBtn = (!activeSelf || rowMouseOver);
    const float eyeReserveW = showEyeBtn ? 24.0f : 0.0f;

    if (isSelected) {
        const ImVec4 selBg = (appliedAccent == ThemeAccent::Cobalt)
            ? ImVec4(0.247f, 0.357f, 0.471f, 1.00f) // #3F5B78
            : ImVec4(kPanelBg.x * 0.30f + accentColor.x * 0.70f,
                     kPanelBg.y * 0.30f + accentColor.y * 0.70f,
                     kPanelBg.z * 0.30f + accentColor.z * 0.70f, 1.00f);
        const ImVec4 selHov(std::min(1.0f, selBg.x + 0.045f), std::min(1.0f, selBg.y + 0.048f), std::min(1.0f, selBg.z + 0.055f), 1.00f);
        const ImVec4 selAct(std::max(0.0f, selBg.x - 0.035f), std::max(0.0f, selBg.y - 0.035f), std::max(0.0f, selBg.z - 0.035f), 1.00f);
        ImGui::PushStyleColor(ImGuiCol_Header, selBg);
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, selHov);
        ImGui::PushStyleColor(ImGuiCol_HeaderActive, selAct);
    }

    ImVec4 textCol = isSelected
        ? ImVec4(1.000f, 1.000f, 1.000f, 1.00f)
        : (isPrefab ? kPrefabSteel : (isGroup ? ImVec4(0.92f, 0.94f, 0.97f, 1.0f) : kTextPrimary));
    if (!activeHier) textCol.w = 0.50f;
    ImGui::PushStyleColor(ImGuiCol_Text, textCol);

    const std::string& entName = registry.Name(id);
    const std::string displayName = entName.empty() ? "<Unnamed>" : entName;
    const std::string label = displayName + "##NodeSel";
    const ImVec2 selPos = ImGui::GetCursorScreenPos();
    const float selW = std::max(40.0f, ImGui::GetContentRegionAvail().x - eyeReserveW);

    if (isGroup && fontSemibold) ImGui::PushFont(fontSemibold);
    if (ImGui::Selectable(label.c_str(), isSelected, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(selW, rowH))) {
        selected = id;
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            if (isGroup) {
                if (isExpanded) collapsedNodes.insert(id);
                else collapsedNodes.erase(id);
            } else {
                actions.focusSelectedRequested = true;
            }
        }
    }
    if (isGroup && fontSemibold) ImGui::PopFont();
    ImGui::PopStyleColor();
    if (isSelected) ImGui::PopStyleColor(3);

    // Consistent right-aligned metadata at 10px right margin: group child count OR calm role badge
    std::string rightMeta;
    ImVec4 rightMetaCol = ImVec4(0.659f, 0.690f, 0.745f, 1.00f); // #A8B0BE subtle muted count
    if (isGroup) {
        rightMeta = std::to_string(children.size());
    } else if (registry.gameplay.Has(id)) {
        const EntityRole r = registry.gameplay.Get(id).role;
        if (r == EntityRole::Player) { rightMeta = "Player"; rightMetaCol = ImVec4(0.84f, 0.87f, 0.92f, 0.95f); }
        else if (r == EntityRole::Goal) { rightMeta = "Goal"; rightMetaCol = kSageTint; }
    } else if (registry.cameras.Has(id) && registry.cameras.Get(id).isPrimary) {
        rightMeta = "Camera"; rightMetaCol = kSteelText;
    }

    if (!rightMeta.empty() && !showEyeBtn) {
        if (!activeHier) rightMetaCol.w *= 0.45f;
        const ImVec2 ts = ImGui::CalcTextSize(rightMeta.c_str());
        const float bx = std::floor(rowStart.x + rowAvailW - ts.x - 10.0f);
        const float nameEnd = selPos.x + ImGui::CalcTextSize(displayName.c_str()).x + 10.0f;
        if (bx > nameEnd) {
            dl->AddText(ImVec2(bx, std::floor(selPos.y + (rowH - ts.y) * 0.5f)),
                        ImGui::GetColorU32(rightMetaCol), rightMeta.c_str());
        }
    }

    // Hover / Inactive Eye visibility toggle on right edge
    if (showEyeBtn) {
        ImGui::SameLine(0.0f, 2.0f);
        const ImVec2 ep = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##Eye", ImVec2(20.0f, rowH))) {
            if (isEditMode) PushUndo(undoStack, redoStack, registry.Snapshot());
            registry.Active(id) = !activeSelf;
        }
        EditorIcons::DrawIcon(dl, activeSelf ? Icon::EyeOpen : Icon::EyeClosed,
                              ImVec2(ep.x + 10.0f, ep.y + rowH * 0.5f), 12.0f,
                              activeSelf ? IM_COL32(236, 240, 248, 240) : IM_COL32(168, 176, 192, 200));
        ImGui::SetItemTooltip(activeSelf ? "Hide Object" : "Show Object");
    }

    // Drag-and-Drop Reparenting
    if (isEditMode && ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
        ImGui::SetDragDropPayload("WARY_ENTITY_ID", &id, sizeof(EntityID));
        ImGui::Text("Move '%s' under...", entName.c_str());
        ImGui::EndDragDropSource();
    }
    if (isEditMode && ImGui::BeginDragDropTarget()) {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("WARY_ENTITY_ID")) {
            EntityID dropped = *static_cast<const EntityID*>(payload->Data);
            if (dropped != id && registry.Exists(dropped) && !registry.IsDescendantOf(id, dropped)) {
                PushUndo(undoStack, redoStack, registry.Snapshot());
                if (registry.SetParent(dropped, id, true)) {
                    collapsedNodes.erase(id);
                    Logger::Info("Parented '" + registry.Name(dropped) + "' under '" + entName + "'", "Hierarchy");
                }
            }
        }
        ImGui::EndDragDropTarget();
    }

    // Context Menu
    if (ImGui::BeginPopupContextItem("##NodeCtx")) {
        selected = id;
        if (ImGui::MenuItem("Create Child", nullptr, false, isEditMode)) {
            collapsedNodes.erase(id);
            SpawnEntityTemplate(EntityTemplate::EmptySprite, registry, cam, undoStack, redoStack, selected, id);
        }
        if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, isEditMode)) actions.duplicateRequested = true;
        if (ImGui::MenuItem("Save as Prefab...", nullptr, false, isEditMode)) {
            prefabModalEntity = id;
            std::string defName = entName.empty() ? "prefab" : entName;
            for (char& ch : defName) {
                if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '_' && ch != '-') ch = '_';
            }
            defName += ".wprefab";
            std::strncpy(prefabFilename, defName.c_str(), sizeof(prefabFilename) - 1);
            prefabFilename[sizeof(prefabFilename) - 1] = '\0';
            openSavePrefabPopup = true;
        }
        if (ImGui::MenuItem("Unparent", nullptr, false, isEditMode && registry.GetParent(id) != kNullEntity)) {
            PushUndo(undoStack, redoStack, registry.Snapshot());
            registry.SetParent(id, kNullEntity, true);
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Focus Camera", "F")) actions.focusSelectedRequested = true;
        if (ImGui::MenuItem(activeSelf ? "Hide Object" : "Show Object")) {
            if (isEditMode) PushUndo(undoStack, redoStack, registry.Snapshot());
            registry.Active(id) = !activeSelf;
        }
        if (ImGui::MenuItem(locked ? "Unlock" : "Lock in Scene")) {
            if (isEditMode) PushUndo(undoStack, redoStack, registry.Snapshot());
            registry.Locked(id) = !locked;
        }
        ImGui::Separator();
        if (isEditMode) ImGui::PushStyleColor(ImGuiCol_Text, kErrCrimson);
        if (ImGui::MenuItem("Delete", "Del", false, isEditMode)) actions.deleteRequested = true;
        if (isEditMode) ImGui::PopStyleColor();
        ImGui::EndPopup();
    }

    ImGui::PopID();

    if (hasChildren && isExpanded && hierarchySearch[0] == '\0') {
        for (EntityID childId : children) {
            DrawHierarchyNode(childId, depth + 1, registry, cam, selected, undoStack, redoStack, mode, actions);
        }
    }
}

void EditorUI::DrawInspectorPanel(Registry& registry,
                                  Camera& cam,
                                  EntityID& selected,
                                  std::vector<std::vector<EntitySnapshot>>& undoStack,
                                  std::vector<std::vector<EntitySnapshot>>& redoStack,
                                  SceneSettings& settings,
                                  EditorMode mode,
                                  const std::vector<std::string>& textureList,
                                  const std::map<std::string, TextureInfo>& textureInfos,
                                  const std::vector<std::string>& audioClipList,
                                  EditorActions& actions,
                                  bool& anyEditActiveThisFrame) {
    if (!showInspector) return;
    if (!ImGui::Begin("Inspector", &showInspector, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }

    const bool isEditMode = (mode == EditorMode::Edit);
    const SolidBtnStyle secSt = SecondaryStyle();
    const SolidBtnStyle primSt = PrimaryStyle(accentColor, accentHover, accentDark);
    const SolidBtnStyle blueOn = ActiveToggleBlueStyle();

    EntityID target = (inspectorLocked && lockedInspectEntity != kNullEntity && registry.Exists(lockedInspectEntity))
        ? lockedInspectEntity
        : selected;
    if (target != kNullEntity && !registry.Exists(target)) target = kNullEntity;

    // --- Nothing Selected: Clean Scene Quick Setup Card ---
    if (target == kNullEntity) {
        if (fontSemibold) ImGui::PushFont(fontSemibold);
        ImGui::TextUnformatted("Scene Quick Setup");
        if (fontSemibold) ImGui::PopFont();
        ImGui::TextDisabled("Click any object in the Scene or Hierarchy to edit it.");
        ImGui::Spacing();

        // Demo Switcher Card
        ImGui::PushStyleColor(ImGuiCol_ChildBg, kCardBg);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 10.0f));
        if (ImGui::BeginChild("##QuickDemoCard", ImVec2(0.0f, 132.0f), ImGuiChildFlags_Borders,
                              ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
            if (fontSemibold) ImGui::PushFont(fontSemibold);
            ImGui::TextUnformatted("Switch Demo Scene");
            if (fontSemibold) ImGui::PopFont();
            ImGui::Spacing();
            const float halfW = (ImGui::GetContentRegionAvail().x - 6.0f) * 0.5f;
            if (DrawSolidButton("Platformer", "QDemoPlat", ImVec2(halfW, 28.0f), secSt, fontSemibold))
                actions.loadPreset = DemoPreset::Platformer;
            ImGui::SameLine(0.0f, 6.0f);
            if (DrawSolidButton("Physics Sandbox", "QDemoPhys", ImVec2(halfW, 28.0f), secSt, fontSemibold))
                actions.loadPreset = DemoPreset::PhysicsSandbox;
            if (DrawSolidButton("Particles", "QDemoPart", ImVec2(halfW, 28.0f), secSt, fontSemibold))
                actions.loadPreset = DemoPreset::ParticleShowcase;
            ImGui::SameLine(0.0f, 6.0f);
            if (DrawSolidButton("Tilemap Dungeon", "QDemoDung", ImVec2(halfW, 28.0f), secSt, fontSemibold))
                actions.loadPreset = DemoPreset::TilemapDungeon;
            if (DrawSolidButton("New Blank Scene", "QDemoBlank", ImVec2(-1.0f, 26.0f), secSt, fontSemibold))
                actions.loadPreset = DemoPreset::Blank;
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();

        ImGui::Spacing();

        // Quick World Toggles & Gravity Card
        ImGui::PushStyleColor(ImGuiCol_ChildBg, kCardBg);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 10.0f));
        if (ImGui::BeginChild("##QuickWorldCard", ImVec2(0.0f, 182.0f), ImGuiChildFlags_Borders,
                              ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
            if (fontSemibold) ImGui::PushFont(fontSemibold);
            ImGui::TextUnformatted("World & Viewport");
            if (fontSemibold) ImGui::PopFont();
            ImGui::Spacing();

            const float halfW = (ImGui::GetContentRegionAvail().x - 6.0f) * 0.5f;
            if (DrawSolidButton("2D Lighting", "QSetLgt", ImVec2(halfW, 28.0f),
                                settings.lighting.enabled ? blueOn : secSt, fontSemibold, Icon::Light, 12.0f)) {
                settings.lighting.enabled = !settings.lighting.enabled;
            }
            ImGui::SameLine(0.0f, 6.0f);
            if (DrawSolidButton("World Grid", "QSetGrd", ImVec2(halfW, 28.0f),
                                settings.showGrid ? blueOn : secSt, fontSemibold, Icon::Grid, 12.0f)) {
                settings.showGrid = !settings.showGrid;
            }

            ImGui::Spacing();
            BeginPropRow("Gravity", 82.0f);
            ImGui::SliderFloat("##QGrav", &settings.gravity, -30.0f, 10.0f, "%.1f");
            BeginPropRow("Sky Color", 82.0f);
            ImGui::ColorEdit3("##QSky", settings.bgColor);
            ImGui::Spacing();

            if (DrawSolidButton("Reset View", "QResetCam", ImVec2(halfW, 28.0f), secSt, fontSemibold, Icon::Reset, 11.0f)) {
                actions.resetCameraRequested = true;
            }
            ImGui::SameLine(0.0f, 6.0f);
            if (DrawSolidButton("Settings", "QProjSet", ImVec2(halfW, 28.0f), primSt, fontSemibold, Icon::Gear, 12.0f)) {
                showProjectSettings = true;
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();

        (void)cam;
        ImGui::End();
        return;
    }

    // --- Entity Selected: Lazy Pre-Edit Snapshot ---
    std::vector<EntitySnapshot> preSnap;
    auto ensurePreSnap = [&]() -> const std::vector<EntitySnapshot>& {
        if (preSnap.empty()) preSnap = registry.Snapshot();
        return preSnap;
    };
    const bool interactive = isEditMode &&
        (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) ||
         ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows) ||
         ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId));
    if (interactive && !wasActive) ensurePreSnap();

    auto trackContinuous = [&](bool changed) {
        if (!isEditMode) return;
        if (ImGui::IsItemActivated() && !wasActive) {
            preEditState = ensurePreSnap();
            wasActive = true;
            editCommittedChange = false;
        }
        if (changed) {
            if (!wasActive) {
                preEditState = ensurePreSnap();
                wasActive = true;
            }
            editCommittedChange = true;
        }
        if (ImGui::IsItemActive()) anyEditActiveThisFrame = true;
    };

    auto trackColorEdit = [&](bool changed) {
        if (!isEditMode) return;
        if (changed) {
            if (!wasActive) {
                preEditState = ensurePreSnap();
                wasActive = true;
            }
            editCommittedChange = true;
        }
        if (ImGui::IsItemActive() || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
            if (wasActive) anyEditActiveThisFrame = true;
        }
    };

    auto commitDiscrete = [&]() {
        if (isEditMode) PushUndo(undoStack, redoStack, ensurePreSnap());
    };

    // --- Sharp Architectural Object Header Card ---
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kCardBg);
    ImGui::PushStyleColor(ImGuiCol_Border, kCardBorder);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 8.0f));
    if (ImGui::BeginChild("##ObjHeaderCard", ImVec2(0.0f, 122.0f), ImGuiChildFlags_Borders,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        // Row 1: [Active Checkbox] [Object Name] [Pin]
        bool& activeRef = registry.Active(target);
        if (ImGui::Checkbox("##InsActive", &activeRef)) commitDiscrete();
        ImGui::SetItemTooltip("Show / Hide Object");

        ImGui::SameLine(0.0f, 6.0f);
        const float lockW = inspectorLocked ? 78.0f : 60.0f;
        ImGui::SetNextItemWidth(std::max(80.0f, ImGui::GetContentRegionAvail().x - lockW - 6.0f));
        std::string& nameRef = registry.Name(target);
        char nameBuf[128];
        std::strncpy(nameBuf, nameRef.c_str(), sizeof(nameBuf) - 1);
        nameBuf[sizeof(nameBuf) - 1] = '\0';
        if (ImGui::InputText("##InsName", nameBuf, sizeof(nameBuf))) {
            nameRef = nameBuf;
            trackContinuous(true);
        } else trackContinuous(false);

        ImGui::SameLine(0.0f, 6.0f);
        if (DrawSolidButton(inspectorLocked ? "Pinned" : "Pin", "InsPin", ImVec2(lockW, ImGui::GetFrameHeight()),
                            inspectorLocked ? AmberStyle() : secSt, fontSemibold, Icon::Pin, 11.0f)) {
            inspectorLocked = !inspectorLocked;
            lockedInspectEntity = inspectorLocked ? target : kNullEntity;
        }
        ImGui::SetItemTooltip("Pin Inspector to this object");

        // Row 2: Equal-width dual-coded [Focus] + [Duplicate]
        const float halfW = std::floor((ImGui::GetContentRegionAvail().x - 6.0f) * 0.5f);
        if (DrawSolidButton("Focus", "InsFocus", ImVec2(halfW, 26.0f), secSt, fontSemibold, Icon::Focus, 12.0f)) {
            selected = target;
            actions.focusSelectedRequested = true;
        }
        ImGui::SameLine(0.0f, 6.0f);
        ImGui::BeginDisabled(!isEditMode);
        if (DrawSolidButton("Duplicate", "InsDup", ImVec2(halfW, 26.0f), secSt, fontSemibold, Icon::Duplicate, 11.0f)) {
            selected = target;
            actions.duplicateRequested = true;
        }
        ImGui::EndDisabled();

        // Row 3: Clean 2-Column Tag & Layer Selectors (labels above, zero repeated "Tag:" prefix!)
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 2.0f));
        const float rowStartX = ImGui::GetCursorPosX();
        ImGui::TextColored(kTextSecondary, "Tag");
        ImGui::SameLine();
        ImGui::SetCursorPosX(rowStartX + halfW + 6.0f);
        ImGui::TextColored(kTextSecondary, "Layer");

        ImGui::SetNextItemWidth(halfW);
        std::string& tagRef = registry.Tag(target);
        if (ImGui::BeginCombo("##TagCombo", tagRef.c_str())) {
            for (const auto& t : settings.tags) {
                if (ImGui::Selectable(t.c_str(), tagRef == t)) { commitDiscrete(); tagRef = t; }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine(0.0f, 6.0f);
        ImGui::SetNextItemWidth(halfW);
        int& layerRef = registry.Layer(target);
        const int cl = std::clamp(layerRef, 0, LayerMatrix::kLayerCount - 1);
        if (ImGui::BeginCombo("##LayerCombo", settings.layerMatrix.names[cl].c_str())) {
            for (int i = 0; i < LayerMatrix::kLayerCount; ++i) {
                if (ImGui::Selectable(settings.layerMatrix.names[i].c_str(), cl == i)) { commitDiscrete(); layerRef = i; }
            }
            ImGui::EndCombo();
        }
        ImGui::PopStyleVar();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(2);

    // Calm Steel-Blue Prefab Bar with sharp solid buttons
    if (!registry.PrefabSource(target).empty()) {
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.204f, 0.275f, 0.349f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(kPrefabSteel.x, kPrefabSteel.y, kPrefabSteel.z, 0.72f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 6.0f));
        if (ImGui::BeginChild("##PrefabBar", ImVec2(0.0f, 60.0f), ImGuiChildFlags_Borders,
                              ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
            ImGui::TextColored(kPrefabSteel, "Prefab: %s", FileBasename(registry.PrefabSource(target)).c_str());
            const float bw = (ImGui::GetContentRegionAvail().x - 10.0f) / 3.0f;
            ImGui::BeginDisabled(!isEditMode);
            if (DrawSolidButton("Revert", "PfbRev", ImVec2(bw, 24.0f), secSt, fontSemibold)) {
                selected = target; actions.revertPrefabRequested = true;
            }
            ImGui::SameLine(0.0f, 5.0f);
            if (DrawSolidButton("Apply", "PfbApp", ImVec2(bw, 24.0f), blueOn, fontSemibold)) {
                selected = target; actions.applyPrefabRequested = true;
            }
            ImGui::SameLine(0.0f, 5.0f);
            if (DrawSolidButton("Unpack", "PfbUnp", ImVec2(bw, 24.0f), secSt, fontSemibold)) {
                commitDiscrete(); registry.PrefabSource(target).clear();
            }
            ImGui::EndDisabled();
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(2);
    }

    ImGui::Spacing();
    bool cReset = false, cCopy = false, cPaste = false;

    // --- 1. Transform (Strict 2-Column Property Grid) ---
    if (registry.transforms.Has(target)) {
        if (BeginSolidComponentCard("Transform", "CompTransform", Icon::Transform, accentBright, fontSemibold,
                                    nullptr, cReset, cCopy, cPaste, true, clipboard.transform.has_value())) {
            Transform& t = registry.transforms.Get(target);
            if (cReset) { commitDiscrete(); t = Transform{}; }
            if (cCopy)  { clipboard.transform = t; }
            if (cPaste && clipboard.transform) { commitDiscrete(); t = *clipboard.transform; }

            const bool hasParent = (registry.GetParent(target) != kNullEntity);
            const float posW = BeginPropRow(hasParent ? "Local Pos" : "Position");
            const float pairW = std::max(52.0f, (posW - 6.0f) * 0.5f);
            trackContinuous(DrawAxisDragFloat("X", "##PosX", &t.x, 0.02f, -10000.0f, 10000.0f, kAxisXColor, pairW));
            ImGui::SameLine(0.0f, 6.0f);
            trackContinuous(DrawAxisDragFloat("Y", "##PosY", &t.y, 0.02f, -10000.0f, 10000.0f, kAxisYColor, pairW));

            if (hasParent) {
                const Transform wt = registry.GetWorldTransform(target);
                BeginPropRow("World Pos");
                if (fontMono) ImGui::PushFont(fontMono);
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(kTextSecondary, "%.2f, %.2f", wt.x, wt.y);
                if (fontMono) ImGui::PopFont();
            }

            BeginPropRow("Rotation");
            float deg = t.rotation * kRadToDeg;
            bool rotCh = ImGui::DragFloat("##RotDeg", &deg, 0.5f, -360.0f, 360.0f, "%.1f\xC2\xB0");
            if (rotCh) t.rotation = deg * kDegToRad;
            trackContinuous(rotCh);

            const float sclW = BeginPropRow("Scale");
            const float sclPairW = std::max(52.0f, (sclW - 6.0f) * 0.5f);
            const float oldSx = t.sx, oldSy = t.sy;
            bool sxCh = DrawAxisDragFloat("W", "##SclX", &t.sx, 0.01f, 0.01f, 50.0f, kAxisXColor, sclPairW, ImGuiSliderFlags_AlwaysClamp);
            if (sxCh && inspectorUniformScale && oldSx > 0.0001f) t.sy = std::clamp(oldSy * (t.sx / oldSx), 0.01f, 50.0f);
            trackContinuous(sxCh);
            ImGui::SameLine(0.0f, 6.0f);
            bool syCh = DrawAxisDragFloat("H", "##SclY", &t.sy, 0.01f, 0.01f, 50.0f, kAxisYColor, sclPairW, ImGuiSliderFlags_AlwaysClamp);
            if (syCh && inspectorUniformScale && oldSy > 0.0001f) t.sx = std::clamp(oldSx * (t.sy / oldSy), 0.01f, 50.0f);
            trackContinuous(syCh);

            BeginPropRow("Lock Ratio");
            ImGui::Checkbox("##UScl", &inspectorUniformScale);
            ImGui::Spacing();
        }
    }

    // --- 2. Appearance (Sprite) — Strict 2-Column Property Grid + Collapsed Advanced ---
    if (registry.sprites.Has(target)) {
        bool keep = true;
        if (BeginSolidComponentCard("Appearance", "CompSprite", Icon::Sprite, kSteelText, fontSemibold,
                                    &keep, cReset, cCopy, cPaste, true, clipboard.sprite.has_value())) {
            Sprite& s = registry.sprites.Get(target);
            if (cReset) { commitDiscrete(); s = Sprite{}; }
            if (cCopy)  { clipboard.sprite = s; }
            if (cPaste && clipboard.sprite) { commitDiscrete(); s = *clipboard.sprite; }

            int tw = 0, th = 0;
            const unsigned int texId = LookupTextureGLId(s.textureName, textureInfos, &tw, &th);
            const float texCtrlW = BeginPropRow("Texture");
            const float thumbSz = 36.0f;
            ImGui::BeginGroup();
            const ImVec2 tp = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddRectFilled(tp, ImVec2(tp.x + thumbSz, tp.y + thumbSz), IM_COL32(37, 41, 48, 255), 0.0f);
            if (texId != 0) {
                ImGui::Image(static_cast<ImTextureID>(static_cast<intptr_t>(texId)),
                             ImVec2(thumbSz, thumbSz), ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
            } else {
                ImGui::Dummy(ImVec2(thumbSz, thumbSz));
            }
            ImGui::GetWindowDrawList()->AddRect(tp, ImVec2(tp.x + thumbSz, tp.y + thumbSz), ImGui::GetColorU32(kInputBorder), 0.0f);
            ImGui::EndGroup();

            ImGui::SameLine(0.0f, 6.0f);
            ImGui::BeginGroup();
            ImGui::SetNextItemWidth(std::max(60.0f, texCtrlW - thumbSz - 6.0f));
            if (ImGui::BeginCombo("##TexCmb", s.textureName.c_str())) {
                for (const auto& tn : textureList) {
                    if (ImGui::Selectable(tn.c_str(), s.textureName == tn)) { commitDiscrete(); s.textureName = tn; }
                }
                ImGui::EndCombo();
            }
            if (tw > 0 && th > 0) ImGui::TextColored(kTextSecondary, "%d\xC3\x97%d px", tw, th);
            else ImGui::TextColored(kTextSecondary, "Built-in");
            ImGui::EndGroup();

            BeginPropRow("Shape");
            if (ImGui::BeginCombo("##SprShape", SpriteShapeName(s.shape))) {
                for (int i = 0; i <= static_cast<int>(SpriteShape::SoftGlow); ++i) {
                    const auto sh = static_cast<SpriteShape>(i);
                    if (ImGui::Selectable(SpriteShapeName(sh), s.shape == sh)) { commitDiscrete(); s.shape = sh; }
                }
                ImGui::EndCombo();
            }

            BeginPropRow("Color");
            trackColorEdit(ImGui::ColorEdit3("##SprCol", s.color));

            BeginPropRow("Opacity");
            float opacityPct = s.alpha * 100.0f;
            bool alphaCh = ImGui::SliderFloat("##SprAlpha", &opacityPct, 0.0f, 100.0f, "%.0f%%");
            if (alphaCh) s.alpha = std::clamp(opacityPct * 0.01f, 0.0f, 1.0f);
            trackContinuous(alphaCh);

            BeginPropRow("Layer");
            trackContinuous(ImGui::DragInt("##SprLayer", &s.layer, 0.1f, -100, 100));

            if (ImGui::TreeNode("Advanced##SpriteAdv")) {
                BeginPropRow("Flip", 78.0f);
                if (ImGui::Checkbox("X##FlpX", &s.flipX)) commitDiscrete();
                ImGui::SameLine(0.0f, 12.0f);
                if (ImGui::Checkbox("Y##FlpY", &s.flipY)) commitDiscrete();

                BeginPropRow("Sheet Grid", 78.0f);
                int sheet[2] = {s.gridCols, s.gridRows};
                bool sheetCh = ImGui::DragInt2("##SheetCR", sheet, 0.1f, 1, 64);
                if (sheetCh) { s.gridCols = std::max(1, sheet[0]); s.gridRows = std::max(1, sheet[1]); }
                trackContinuous(sheetCh);

                if (s.gridCols > 1 || s.gridRows > 1) {
                    const int maxFrame = std::max(0, s.gridCols * s.gridRows - 1);
                    BeginPropRow("Frame", 78.0f);
                    trackContinuous(ImGui::SliderInt("##SheetFrm", &s.frameIndex, 0, maxFrame));
                }
                ImGui::TreePop();
            }
            ImGui::Spacing();
        }
        if (!keep) { commitDiscrete(); registry.sprites.Remove(target); }
    }

    // --- 3. Physics 2D — Strict 2-Column Property Grid + Collapsed Advanced Physics ---
    if (registry.physics.Has(target)) {
        bool keep = true;
        if (BeginSolidComponentCard("Physics 2D", "CompPhysics", Icon::Physics, kSageTint, fontSemibold,
                                    &keep, cReset, cCopy, cPaste, true, clipboard.physics.has_value())) {
            Physics& p = registry.physics.Get(target);
            if (cReset) { commitDiscrete(); p = Physics{}; }
            if (cCopy)  { clipboard.physics = p; }
            if (cPaste && clipboard.physics) { commitDiscrete(); p = *clipboard.physics; }

            BeginPropRow("Body Type");
            if (ImGui::BeginCombo("##PhysBody", BodyTypeName(p.bodyType))) {
                for (int i = 0; i <= static_cast<int>(BodyType::Static); ++i) {
                    const auto bt = static_cast<BodyType>(i);
                    if (ImGui::Selectable(BodyTypeName(bt), p.bodyType == bt)) {
                        commitDiscrete();
                        p.bodyType = bt;
                        p.isStatic = (bt == BodyType::Static);
                    }
                }
                ImGui::EndCombo();
            }

            BeginPropRow("Collider");
            if (ImGui::BeginCombo("##PhysCol", ColliderShapeName(p.colliderShape))) {
                for (int i = 0; i <= static_cast<int>(ColliderShape::Circle); ++i) {
                    const auto cs = static_cast<ColliderShape>(i);
                    if (ImGui::Selectable(ColliderShapeName(cs), p.colliderShape == cs)) { commitDiscrete(); p.colliderShape = cs; }
                }
                ImGui::EndCombo();
            }

            BeginPropRow("Gravity");
            if (ImGui::Checkbox("##PhysGrav", &p.hasGravity)) commitDiscrete();

            BeginPropRow("Trigger");
            if (ImGui::Checkbox("##PhysTrig", &p.isTrigger)) commitDiscrete();

            BeginPropRow("Bounce");
            trackContinuous(ImGui::SliderFloat("##PhysBnc", &p.restitution, 0.0f, 1.2f, "%.2f"));

            BeginPropRow("Friction");
            trackContinuous(ImGui::SliderFloat("##PhysFrc", &p.friction, 0.0f, 1.0f, "%.2f"));

            if (ImGui::TreeNode("Advanced Physics##PhysAdv")) {
                BeginPropRow("Col. Offset", 78.0f);
                float colOff[2] = {p.colliderOffsetX, p.colliderOffsetY};
                if (ImGui::DragFloat2("##ColOff", colOff, 0.01f, -10.0f, 10.0f, "%.2f")) {
                    p.colliderOffsetX = colOff[0]; p.colliderOffsetY = colOff[1]; trackContinuous(true);
                } else trackContinuous(false);

                BeginPropRow("Col. Scale", 78.0f);
                float colSz[2] = {p.colliderSizeScaleX, p.colliderSizeScaleY};
                if (ImGui::DragFloat2("##ColScl", colSz, 0.02f, 0.1f, 5.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp)) {
                    p.colliderSizeScaleX = colSz[0]; p.colliderSizeScaleY = colSz[1]; trackContinuous(true);
                } else trackContinuous(false);

                BeginPropRow("Mass", 78.0f);
                trackContinuous(ImGui::DragFloat("##PhysMass", &p.mass, 0.05f, 0.05f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp));

                BeginPropRow("Grav. Scale", 78.0f);
                trackContinuous(ImGui::DragFloat("##PhysGSc", &p.gravityScale, 0.05f, -5.0f, 5.0f, "%.2f"));

                BeginPropRow("Linear Drag", 78.0f);
                trackContinuous(ImGui::DragFloat("##PhysDrg", &p.linearDrag, 0.01f, 0.0f, 5.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp));

                BeginPropRow("Freeze Rot.", 78.0f);
                if (ImGui::Checkbox("##PhysFrz", &p.freezeRotation)) commitDiscrete();
                ImGui::TreePop();
            }

            ImGui::PushStyleColor(ImGuiCol_ChildBg, kInputBg);
            ImGui::PushStyleColor(ImGuiCol_Border, kInputBorder);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 0.0f));
            if (ImGui::BeginChild("##PhysLive", ImVec2(0.0f, 26.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding,
                                  ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
                if (fontMono) ImGui::PushFont(fontMono);
                ImGui::SetCursorPosY(std::floor((26.0f - ImGui::GetTextLineHeight()) * 0.5f));
                ImGui::TextColored(kTextSecondary, "Vel (%.2f, %.2f)  \xC2\xB7", p.vx, p.vy);
                ImGui::SameLine(0.0f, 6.0f);
                ImGui::TextColored(p.grounded ? kSageTint : kTextSecondary,
                                   "Grounded: %s", p.grounded ? "Yes" : "No");
                if (fontMono) ImGui::PopFont();
            }
            ImGui::EndChild();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor(2);
            ImGui::Spacing();
        }
        if (!keep) { commitDiscrete(); registry.physics.Remove(target); }
    }

    // --- 4. Camera 2D ---
    if (registry.cameras.Has(target)) {
        bool keep = true;
        if (BeginSolidComponentCard("Camera 2D", "CompCam", Icon::Camera, ImVec4(0.55f, 0.70f, 0.84f, 1.0f), fontSemibold,
                                    &keep, cReset, cCopy, cPaste, true, clipboard.camera2D.has_value())) {
            Camera2D& c = registry.cameras.Get(target);
            if (cReset) { commitDiscrete(); c = Camera2D{}; }
            if (cCopy)  { clipboard.camera2D = c; }
            if (cPaste && clipboard.camera2D) { commitDiscrete(); c = *clipboard.camera2D; }

            BeginPropRow("Primary");
            if (ImGui::Checkbox("##CamPrim", &c.isPrimary)) commitDiscrete();

            BeginPropRow("Zoom");
            trackContinuous(ImGui::DragFloat("##CamZoom", &c.zoom, 0.01f, 0.08f, 8.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp));

            BeginPropRow("Clear Color");
            trackColorEdit(ImGui::ColorEdit3("##CamBg", c.bgColor));

            BeginPropRow("Follow Player");
            if (ImGui::Checkbox("##CamFol", &c.followPlayer)) commitDiscrete();

            ImGui::BeginDisabled(!c.followPlayer);
            BeginPropRow("Smooth");
            trackContinuous(ImGui::SliderFloat("##CamSm", &c.followSmooth, 1.0f, 20.0f, "%.1f"));
            ImGui::EndDisabled();
            ImGui::Spacing();
        }
        if (!keep) { commitDiscrete(); registry.cameras.Remove(target); }
    }

    // --- 5. Light 2D ---
    if (registry.lights.Has(target)) {
        bool keep = true;
        if (BeginSolidComponentCard("Light 2D", "CompLight", Icon::Light, kGoldBadge, fontSemibold,
                                    &keep, cReset, cCopy, cPaste, true, clipboard.light2D.has_value())) {
            Light2D& l = registry.lights.Get(target);
            if (cReset) { commitDiscrete(); l = Light2D{}; }
            if (cCopy)  { clipboard.light2D = l; }
            if (cPaste && clipboard.light2D) { commitDiscrete(); l = *clipboard.light2D; }

            BeginPropRow("Enabled");
            if (ImGui::Checkbox("##LgtEn", &l.enabled)) commitDiscrete();

            BeginPropRow("Cast Glow");
            if (ImGui::Checkbox("##LgtGlw", &l.castGlow)) commitDiscrete();

            BeginPropRow("Color");
            trackColorEdit(ImGui::ColorEdit3("##LgtCol", l.color));

            BeginPropRow("Intensity");
            trackContinuous(ImGui::SliderFloat("##LgtInt", &l.intensity, 0.0f, 4.0f, "%.2f"));

            BeginPropRow("Radius");
            trackContinuous(ImGui::DragFloat("##LgtRad", &l.radius, 0.05f, 0.1f, 20.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp));

            BeginPropRow("Falloff");
            trackContinuous(ImGui::SliderFloat("##LgtFal", &l.falloff, 0.4f, 5.0f, "%.2f"));
            ImGui::Spacing();
        }
        if (!keep) { commitDiscrete(); registry.lights.Remove(target); }
    }

    // --- 6. Audio ---
    if (registry.audioSources.Has(target)) {
        bool keep = true;
        if (BeginSolidComponentCard("Audio", "CompAudio", Icon::Audio, ImVec4(0.78f, 0.65f, 0.42f, 1.0f), fontSemibold,
                                    &keep, cReset, cCopy, cPaste, true, clipboard.audioSource.has_value())) {
            AudioSource& a = registry.audioSources.Get(target);
            if (cReset) { commitDiscrete(); a = AudioSource{}; }
            if (cCopy)  { clipboard.audioSource = a; }
            if (cPaste && clipboard.audioSource) { commitDiscrete(); a = *clipboard.audioSource; }

            BeginPropRow("Sound Clip");
            if (ImGui::BeginCombo("##AudClip", a.clipName.c_str())) {
                for (const auto& cn : audioClipList) {
                    if (ImGui::Selectable(cn.c_str(), a.clipName == cn)) { commitDiscrete(); a.clipName = cn; }
                }
                ImGui::EndCombo();
            }

            const float halfW = std::floor((ImGui::GetContentRegionAvail().x - 6.0f) * 0.5f);
            if (DrawSolidButton("Play Sound", "AudPlay", ImVec2(halfW, 26.0f), EmeraldStyle(), fontSemibold, Icon::Play, 10.0f)) {
                actions.playAudioClip = a.clipName;
            }
            ImGui::SameLine(0.0f, 6.0f);
            if (DrawSolidButton("Stop Sound", "AudStop", ImVec2(halfW, 26.0f), secSt, fontSemibold, Icon::Stop, 10.0f)) {
                actions.stopAllAudioRequested = true;
            }

            BeginPropRow("Volume");
            trackContinuous(ImGui::SliderFloat("##AudVol", &a.volume, 0.0f, 1.0f, "%.2f"));

            BeginPropRow("Pitch");
            trackContinuous(ImGui::SliderFloat("##AudPit", &a.pitch, 0.25f, 2.5f, "%.2f"));

            BeginPropRow("Loop");
            if (ImGui::Checkbox("##AudLoop", &a.loop)) commitDiscrete();

            BeginPropRow("Auto Play");
            if (ImGui::Checkbox("##AudAwake", &a.playOnAwake)) commitDiscrete();

            BeginPropRow("Spatial 2D");
            if (ImGui::Checkbox("##AudSpat", &a.spatial)) commitDiscrete();

            if (a.spatial) {
                BeginPropRow("Max Dist.");
                trackContinuous(ImGui::DragFloat("##AudDist", &a.maxDistance, 0.1f, 0.5f, 40.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp));
            }
            ImGui::Spacing();
        }
        if (!keep) { commitDiscrete(); registry.audioSources.Remove(target); }
    }

    // --- 7. Animation ---
    if (registry.animators.Has(target)) {
        bool keep = true;
        if (BeginSolidComponentCard("Animation", "CompAnim", Icon::Anim, ImVec4(0.68f, 0.58f, 0.74f, 1.0f), fontSemibold,
                                    &keep, cReset, cCopy, cPaste, false, false)) {
            Animator2D& an = registry.animators.Get(target);
            if (cReset) { commitDiscrete(); an = Animator2D{}; }

            BeginPropRow("Playing");
            if (ImGui::Checkbox("##AnPlay", &an.playing)) commitDiscrete();

            BeginPropRow("Loop");
            if (ImGui::Checkbox("##AnLoop", &an.loop)) commitDiscrete();

            BeginPropRow("Duration");
            trackContinuous(ImGui::DragFloat("##AnDur", &an.duration, 0.05f, 0.1f, 30.0f, "%.2f s", ImGuiSliderFlags_AlwaysClamp));

            BeginPropRow("Speed");
            trackContinuous(ImGui::DragFloat("##AnSpd", &an.speed, 0.05f, -4.0f, 4.0f, "%.2fx"));

            BeginPropRow("Sheet Anim");
            if (ImGui::Checkbox("##AnSheet", &an.animateSpriteSheet)) commitDiscrete();

            if (an.animateSpriteSheet) {
                BeginPropRow("Frames");
                int range[2] = {an.startFrame, an.endFrame};
                if (ImGui::DragInt2("##AnFrm", range, 0.1f, 0, 255)) {
                    an.startFrame = std::max(0, range[0]); an.endFrame = std::max(an.startFrame, range[1]); trackContinuous(true);
                } else trackContinuous(false);

                BeginPropRow("Sprite FPS");
                trackContinuous(ImGui::DragFloat("##AnFps", &an.spriteFps, 0.5f, 1.0f, 60.0f, "%.1f"));
            }

            BeginPropRow("Timeline");
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(kTextSecondary, "%zu keys  \xC2\xB7  %.2fs", an.keyframes.size(), an.currentTime);

            if (DrawSolidButton("Open Animation Timeline", "OpenAnimBtn", ImVec2(-1.0f, 28.0f), secSt, fontSemibold, Icon::Anim, 11.0f)) {
                OpenWindow("animation");
            }
            ImGui::Spacing();
        }
        if (!keep) { commitDiscrete(); registry.animators.Remove(target); }
    }

    // --- 8. Tilemap ---
    if (registry.tilemaps.Has(target)) {
        bool keep = true;
        if (BeginSolidComponentCard("Tilemap", "CompTile", Icon::Tilemap, ImVec4(0.47f, 0.69f, 0.62f, 1.0f), fontSemibold,
                                    &keep, cReset, cCopy, cPaste, false, false)) {
            Tilemap2D& tm = registry.tilemaps.Get(target);
            if (cReset) { commitDiscrete(); tm = Tilemap2D{}; }

            BeginPropRow("Cell Size");
            float cellSz[2] = {tm.cellWidth, tm.cellHeight};
            if (ImGui::DragFloat2("##TmCell", cellSz, 0.05f, 0.1f, 4.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp)) {
                tm.cellWidth = cellSz[0]; tm.cellHeight = cellSz[1]; trackContinuous(true);
            } else trackContinuous(false);

            BeginPropRow("Layer");
            trackContinuous(ImGui::DragInt("##TmL", &tm.layer, 0.1f, -100, 100));

            BeginPropRow("Tiles");
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(kTextSecondary, "%zu painted", tm.tiles.size());

            const float halfW = std::floor((ImGui::GetContentRegionAvail().x - 6.0f) * 0.5f);
            if (DrawSolidButton("Tile Painter", "OpenTmBtn", ImVec2(halfW, 28.0f), blueOn, fontSemibold, Icon::TilePaint, 12.0f)) {
                SetTool(EditorTool::TilePaint);
                OpenWindow("tilemap");
            }
            ImGui::SameLine(0.0f, 6.0f);
            if (DrawSolidButton("Clear All Tiles", "ClrTmBtn", ImVec2(halfW, 28.0f), DangerStyle(), fontSemibold, Icon::Trash, 11.0f)) {
                commitDiscrete();
                tm.tiles.clear();
            }
            ImGui::Spacing();
        }
        if (!keep) { commitDiscrete(); registry.tilemaps.Remove(target); }
    }

    // --- 9. Script ---
    if (registry.scripts.Has(target)) {
        bool keep = true;
        if (BeginSolidComponentCard("Script", "CompScript", Icon::Script, ImVec4(0.56f, 0.70f, 0.82f, 1.0f), fontSemibold,
                                    &keep, cReset, cCopy, cPaste, false, false)) {
            ScriptComponent& sc = registry.scripts.Get(target);
            if (cReset) { commitDiscrete(); sc = ScriptComponent{}; }

            BeginPropRow("Enabled");
            if (ImGui::Checkbox("##ScrEn", &sc.enabled)) commitDiscrete();

            BeginPropRow("Script Name");
            char snBuf[96];
            std::strncpy(snBuf, sc.scriptName.c_str(), sizeof(snBuf) - 1);
            snBuf[sizeof(snBuf) - 1] = '\0';
            if (ImGui::InputText("##ScrName", snBuf, sizeof(snBuf))) { sc.scriptName = snBuf; trackContinuous(true); }
            else trackContinuous(false);

            if (!sc.lastError.empty()) {
                ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.36f, 0.14f, 0.14f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Border, kBtnDangerBorder);
                if (ImGui::BeginChild("##ScrErrBox", ImVec2(0.0f, 34.0f), ImGuiChildFlags_Borders)) {
                    ImGui::TextWrapped("%s", sc.lastError.c_str());
                }
                ImGui::EndChild();
                ImGui::PopStyleColor(2);
            }

            BeginPropRow("varA");
            trackContinuous(ImGui::DragFloat("##ScrVarA", &sc.varA, 0.05f));

            BeginPropRow("varB");
            trackContinuous(ImGui::DragFloat("##ScrVarB", &sc.varB, 0.05f));

            if (DrawSolidButton("Open Script Editor", "OpenScrBtn", ImVec2(-1.0f, 28.0f), secSt, fontSemibold, Icon::Script, 12.0f)) {
                OpenWindow("script");
            }
            ImGui::Spacing();
        }
        if (!keep) { commitDiscrete(); registry.scripts.Remove(target); }
    }

    // --- 10. UI HUD ---
    if (registry.uiElements.Has(target)) {
        bool keep = true;
        if (BeginSolidComponentCard("UI HUD", "CompUI", Icon::UI, ImVec4(0.63f, 0.62f, 0.78f, 1.0f), fontSemibold,
                                    &keep, cReset, cCopy, cPaste, true, clipboard.uiElement.has_value())) {
            UIElement& ui = registry.uiElements.Get(target);
            if (cReset) { commitDiscrete(); ui = UIElement{}; }
            if (cCopy)  { clipboard.uiElement = ui; }
            if (cPaste && clipboard.uiElement) { commitDiscrete(); ui = *clipboard.uiElement; }

            BeginPropRow("Type");
            if (ImGui::BeginCombo("##UiType", UIKindName(ui.kind))) {
                for (int i = 0; i <= static_cast<int>(UIKind::ProgressBar); ++i) {
                    const auto k = static_cast<UIKind>(i);
                    if (ImGui::Selectable(UIKindName(k), ui.kind == k)) { commitDiscrete(); ui.kind = k; }
                }
                ImGui::EndCombo();
            }

            BeginPropRow("Anchor");
            if (ImGui::BeginCombo("##UiAnch", UIAnchorName(ui.anchor))) {
                for (int i = 0; i <= static_cast<int>(UIAnchor::BottomRight); ++i) {
                    const auto a = static_cast<UIAnchor>(i);
                    if (ImGui::Selectable(UIAnchorName(a), ui.anchor == a)) { commitDiscrete(); ui.anchor = a; }
                }
                ImGui::EndCombo();
            }

            BeginPropRow("Offset X/Y");
            float off[2] = {ui.offsetX, ui.offsetY};
            if (ImGui::DragFloat2("##UiOff", off, 1.0f, -1200.0f, 1200.0f, "%.0f")) {
                ui.offsetX = off[0]; ui.offsetY = off[1]; trackContinuous(true);
            } else trackContinuous(false);

            BeginPropRow("Size W/H");
            float dim[2] = {ui.width, ui.height};
            if (ImGui::DragFloat2("##UiSz", dim, 1.0f, 16.0f, 1000.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp)) {
                ui.width = dim[0]; ui.height = dim[1]; trackContinuous(true);
            } else trackContinuous(false);

            BeginPropRow("Label");
            char txtBuf[128];
            std::strncpy(txtBuf, ui.text.c_str(), sizeof(txtBuf) - 1);
            txtBuf[sizeof(txtBuf) - 1] = '\0';
            if (ImGui::InputText("##UiLbl", txtBuf, sizeof(txtBuf))) { ui.text = txtBuf; trackContinuous(true); }
            else trackContinuous(false);

            BeginPropRow("Text / Fill");
            trackColorEdit(ImGui::ColorEdit4("##UiCol", ui.color));

            BeginPropRow("Background");
            trackColorEdit(ImGui::ColorEdit4("##UiBg", ui.bgColor));

            if (ui.kind == UIKind::ProgressBar) {
                BeginPropRow("Progress");
                trackContinuous(ImGui::SliderFloat("##UiProg", &ui.value, 0.0f, 1.0f, "%.2f"));
            }

            BeginPropRow("Bind");
            if (ImGui::Checkbox("Score##UiSc", &ui.bindToScore)) { commitDiscrete(); if (ui.bindToScore) { ui.bindToCoins = false; ui.bindToTimer = false; } }
            ImGui::SameLine(0.0f, 8.0f);
            if (ImGui::Checkbox("Coins##UiCn", &ui.bindToCoins)) { commitDiscrete(); if (ui.bindToCoins) { ui.bindToScore = false; ui.bindToTimer = false; } }
            ImGui::SameLine(0.0f, 8.0f);
            if (ImGui::Checkbox("Timer##UiTm", &ui.bindToTimer)) { commitDiscrete(); if (ui.bindToTimer) { ui.bindToScore = false; ui.bindToCoins = false; } }
            ImGui::Spacing();
        }
        if (!keep) { commitDiscrete(); registry.uiElements.Remove(target); }
    }

    // --- 11. Particles ---
    if (registry.emitters.Has(target)) {
        bool keep = true;
        if (BeginSolidComponentCard("Particles", "CompEmit", Icon::Particle, ImVec4(0.79f, 0.66f, 0.42f, 1.0f), fontSemibold,
                                    &keep, cReset, cCopy, cPaste, true, clipboard.emitter.has_value())) {
            ParticleEmitter& em = registry.emitters.Get(target);
            if (cReset) { commitDiscrete(); em = ParticleEmitter{}; }
            if (cCopy)  { clipboard.emitter = em; }
            if (cPaste && clipboard.emitter) { commitDiscrete(); em = *clipboard.emitter; }

            BeginPropRow("Enabled");
            if (ImGui::Checkbox("##EmEn", &em.enabled)) commitDiscrete();

            BeginPropRow("Emit Shape");
            const char* shapes[3] = {"Point", "Circle", "Box"};
            int shIdx = std::clamp(em.emitShape, 0, 2);
            if (ImGui::Combo("##EmShp", &shIdx, shapes, 3)) { commitDiscrete(); em.emitShape = shIdx; }

            if (em.emitShape > 0) {
                BeginPropRow("Radius");
                trackContinuous(ImGui::DragFloat("##EmRad", &em.shapeRadius, 0.02f, 0.02f, 5.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp));
            }

            BeginPropRow("Rate (/s)");
            trackContinuous(ImGui::DragFloat("##EmRate", &em.rate, 0.5f, 0.0f, 500.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp));

            BeginPropRow("Speed");
            float speeds[2] = {em.speedMin, em.speedMax};
            if (ImGui::DragFloat2("##EmSpd", speeds, 0.05f, 0.0f, 30.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp)) {
                em.speedMin = speeds[0]; em.speedMax = std::max(speeds[0], speeds[1]); trackContinuous(true);
            } else trackContinuous(false);

            BeginPropRow("Angle (\xC2\xB0)");
            float angDeg[2] = {em.angleMin * kRadToDeg, em.angleMax * kRadToDeg};
            if (ImGui::DragFloat2("##EmAng", angDeg, 1.0f, -360.0f, 720.0f, "%.0f")) {
                em.angleMin = angDeg[0] * kDegToRad; em.angleMax = angDeg[1] * kDegToRad; trackContinuous(true);
            } else trackContinuous(false);

            BeginPropRow("Lifetime");
            float lifes[2] = {em.lifeMin, em.lifeMax};
            if (ImGui::DragFloat2("##EmLife", lifes, 0.02f, 0.05f, 10.0f, "%.2f s", ImGuiSliderFlags_AlwaysClamp)) {
                em.lifeMin = lifes[0]; em.lifeMax = std::max(lifes[0], lifes[1]); trackContinuous(true);
            } else trackContinuous(false);

            BeginPropRow("Size");
            float sizes[2] = {em.sizeStart, em.sizeEnd};
            if (ImGui::DragFloat2("##EmSz", sizes, 0.005f, 0.004f, 2.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp)) {
                em.sizeStart = sizes[0]; em.sizeEnd = sizes[1]; trackContinuous(true);
            } else trackContinuous(false);

            BeginPropRow("Gravity");
            trackContinuous(ImGui::DragFloat("##EmG", &em.gravity, 0.1f, -30.0f, 30.0f, "%.2f"));

            BeginPropRow("Color Start");
            trackColorEdit(ImGui::ColorEdit3("##EmColS", em.colorStart));

            BeginPropRow("Color End");
            trackColorEdit(ImGui::ColorEdit3("##EmColE", em.colorEnd));

            if (DrawSolidButton("Emit Test Burst", "EmitBurstBtn", ImVec2(-1.0f, 28.0f), blueOn, fontSemibold, Icon::Particle, 12.0f)) {
                actions.emitBurstEntity = target;
            }
            ImGui::Spacing();
        }
        if (!keep) { commitDiscrete(); registry.emitters.Remove(target); }
    }

    // --- 12. Gameplay ---
    if (registry.gameplay.Has(target)) {
        bool keep = true;
        if (BeginSolidComponentCard("Gameplay", "CompGame", Icon::Gameplay, ImVec4(0.74f, 0.71f, 0.62f, 1.0f), fontSemibold,
                                    &keep, cReset, cCopy, cPaste, false, false)) {
            Gameplay& g = registry.gameplay.Get(target);
            if (cReset) { commitDiscrete(); g = Gameplay{}; }

            BeginPropRow("Role");
            if (ImGui::BeginCombo("##GameRole", EntityRoleName(g.role))) {
                for (int i = 0; i <= static_cast<int>(EntityRole::BouncePad); ++i) {
                    const auto r = static_cast<EntityRole>(i);
                    if (ImGui::Selectable(EntityRoleName(r), g.role == r)) { commitDiscrete(); g.role = r; }
                }
                ImGui::EndCombo();
            }

            switch (g.role) {
                case EntityRole::Player:
                    BeginPropRow("Move Speed");
                    trackContinuous(ImGui::DragFloat("##GMvSpd", &g.moveSpeed, 0.1f, 0.1f, 20.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp));
                    BeginPropRow("Jump Force");
                    trackContinuous(ImGui::DragFloat("##GJmpF", &g.jumpForce, 0.1f, 0.1f, 25.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp));
                    break;
                case EntityRole::MovingPlatform: {
                    const char* axes[2] = {"Horizontal (X)", "Vertical (Y)"};
                    int ax = (g.patrolAxis == 1) ? 1 : 0;
                    BeginPropRow("Patrol Axis");
                    if (ImGui::Combo("##GPatAx", &ax, axes, 2)) { commitDiscrete(); g.patrolAxis = ax; }
                    BeginPropRow("Distance");
                    trackContinuous(ImGui::DragFloat("##GPatDst", &g.patrolDistance, 0.05f, 0.0f, 20.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp));
                    BeginPropRow("Speed");
                    trackContinuous(ImGui::DragFloat("##GPatSpd", &g.patrolSpeed, 0.05f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp));
                    break;
                }
                case EntityRole::BouncePad:
                    BeginPropRow("Bounce");
                    trackContinuous(ImGui::DragFloat("##GBncF", &g.bounceForce, 0.1f, 0.5f, 25.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp));
                    break;
                case EntityRole::Collectible: ImGui::TextColored(kTextSecondary, "Awards +100 score on contact."); break;
                case EntityRole::Hazard:      ImGui::TextColored(kTextSecondary, "Respawns Player at start."); break;
                case EntityRole::Goal:        ImGui::TextColored(kTextSecondary, "Completes the level on touch."); break;
                case EntityRole::None:        ImGui::TextColored(kTextSecondary, "Pick a gameplay role above."); break;
            }
            ImGui::Spacing();
        }
        if (!keep) { commitDiscrete(); registry.gameplay.Remove(target); }
    }

    // --- Full-width Solid "[+] Add Component" Popup with Plain Descriptions ---
    ImGui::Spacing();
    if (DrawSolidButton("Add Component", "AddCompBtn", ImVec2(-1.0f, 30.0f), primSt, fontSemibold, Icon::Plus, 12.0f)) {
        addCompSearch[0] = '\0';
        ImGui::OpenPopup("##AddCompPopup");
    }

    if (ImGui::BeginPopup("##AddCompPopup")) {
        DrawSearchInput("##AddCompFilter", "Search components...", addCompSearch, sizeof(addCompSearch), 260.0f, fontSemibold);
        ImGui::Separator();

        auto offerComp = [&](const char* title, const char* desc, bool alreadyHas, auto&& adder) {
            if (alreadyHas) return;
            if (!ContainsCaseInsensitive(title, addCompSearch) && !ContainsCaseInsensitive(desc, addCompSearch)) return;
            ImGui::PushID(title);
            const bool clicked = ImGui::Selectable("##CompRow", false, 0, ImVec2(260.0f, 36.0f));
            const ImVec2 rMin = ImGui::GetItemRectMin();
            ImDrawList* pdl = ImGui::GetWindowDrawList();
            if (fontSemibold) ImGui::PushFont(fontSemibold);
            pdl->AddText(ImVec2(rMin.x + 6.0f, rMin.y + 2.0f), ImGui::GetColorU32(kTextPrimary), title);
            if (fontSemibold) ImGui::PopFont();
            pdl->AddText(ImVec2(rMin.x + 6.0f, rMin.y + 18.0f), ImGui::GetColorU32(kTextSecondary), desc);
            if (clicked) {
                commitDiscrete();
                adder();
                Logger::Info(std::string("Added ") + title + " to '" + registry.Name(target) + "'", "Inspector");
                ImGui::CloseCurrentPopup();
            }
            ImGui::PopID();
        };

        offerComp("Appearance (Sprite)", "Draws a colored shape or texture.", registry.sprites.Has(target),
                  [&]() { registry.sprites.Add(target, Sprite{}); });
        offerComp("Physics 2D", "Adds gravity, bounce, and collisions.", registry.physics.Has(target),
                  [&]() { registry.physics.Add(target, Physics{}); });
        offerComp("Light 2D", "Illuminates nearby sprites with a 2D glow.", registry.lights.Has(target),
                  [&]() { registry.lights.Add(target, Light2D{}); });
        offerComp("Camera 2D", "Defines the Game view camera & follow.", registry.cameras.Has(target),
                  [&]() { registry.cameras.Add(target, Camera2D{}); });
        offerComp("Audio", "Plays sound effects or looping music.", registry.audioSources.Has(target),
                  [&]() { registry.audioSources.Add(target, AudioSource{}); });
        offerComp("Particles", "Emits glowing particle effects continuously.", registry.emitters.Has(target),
                  [&]() { registry.emitters.Add(target, ParticleEmitter{}); });
        offerComp("Animation", "Animates position, scale, or sprites over time.", registry.animators.Has(target),
                  [&]() { registry.animators.Add(target, Animator2D{}); });
        offerComp("Tilemap", "Grid-based paintable level tiles & collisions.", registry.tilemaps.Has(target),
                  [&]() { registry.tilemaps.Add(target, Tilemap2D{}); });
        offerComp("Script", "Attaches custom WaryScript logic on Play.", registry.scripts.Has(target),
                  [&]() { registry.scripts.Add(target, ScriptComponent{}); });
        offerComp("UI HUD", "Renders score, text, or bars on Game View.", registry.uiElements.Has(target),
                  [&]() { registry.uiElements.Add(target, UIElement{}); });
        offerComp("Gameplay", "Makes object a Player, Coin, Hazard, or Goal.", registry.gameplay.Has(target),
                  [&]() {
                      Gameplay g;
                      if (registry.transforms.Has(target)) {
                          const Transform& t = registry.transforms.Get(target);
                          g.originX = t.x; g.originY = t.y;
                      }
                      registry.gameplay.Add(target, g);
                  });

        ImGui::EndPopup();
    }

    // --- Separated Solid Red "Delete Object" Button ---
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::BeginDisabled(!isEditMode);
    if (DrawSolidButton("Delete Object", "DelObjBtn", ImVec2(-1.0f, 30.0f), DangerStyle(), fontSemibold, Icon::Trash, 12.0f)) {
        selected = target;
        actions.deleteRequested = true;
    }
    ImGui::EndDisabled();

    ImGui::End();
}

void EditorUI::DrawAssetsPanel(Registry& registry,
                               EntityID selected,
                               std::vector<std::vector<EntitySnapshot>>& undoStack,
                               std::vector<std::vector<EntitySnapshot>>& redoStack,
                               const SceneSettings& settings,
                               EditorMode mode,
                               const std::vector<std::string>& textureList,
                               const std::map<std::string, TextureInfo>& textureInfos,
                               const std::vector<std::string>& audioClipList,
                               const std::map<std::string, AudioClipInfo>& audioClipInfos,
                               EditorActions& actions) {
    if (!showAssets) return;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 8.0f));
    const bool open = ImGui::Begin("Assets", &showAssets, ImGuiWindowFlags_NoCollapse);
    ImGui::PopStyleVar();
    if (!open) {
        ImGui::End();
        return;
    }

    const Uint32 nowTicks = SDL_GetTicks();
    if (forceAssetRefresh || (nowTicks - lastAssetRefreshTicks > 2500U)) {
        cachedScenes = SceneSerializer::ListScenes("scenes");
        cachedPrefabs = SceneSerializer::ListPrefabs("prefabs");
        cachedScripts = ScriptEngine::ListScriptFiles("scripts");
        lastAssetRefreshTicks = nowTicks;
        forceAssetRefresh = false;
    }

    const SolidBtnStyle secSt = SecondaryStyle();
    const SolidBtnStyle blueOn = ActiveToggleBlueStyle();
    const float bh = 24.0f;

    // Single Clean Top Row: Dual-Coded Category Pills + Exact-Fit Search + Right-Aligned Refresh & Export
    struct CatSpec { const char* name; const char* id; Icon icon; float w; };
    const CatSpec cats[6] = {
        {"All",      "CatAll", Icon::All,    44.0f},
        {"Textures", "CatTex", Icon::Sprite, 80.0f},
        {"Audio",    "CatAud", Icon::Audio,  64.0f},
        {"Prefabs",  "CatPfb", Icon::Folder, 74.0f},
        {"Scenes",   "CatScn", Icon::Scene,  70.0f},
        {"Scripts",  "CatScr", Icon::Script, 70.0f},
    };
    for (int i = 0; i < 6; ++i) {
        if (i > 0) ImGui::SameLine(0.0f, 2.0f);
        if (DrawSolidButton(cats[i].name, cats[i].id, ImVec2(cats[i].w, bh),
                            assetsCategory == i ? blueOn : secSt, fontSemibold, cats[i].icon, 11.0f)) {
            assetsCategory = i;
        }
    }

    const float refW = 74.0f;
    const float expW = 68.0f;
    const float rightBtnsW = refW + 2.0f + expW;
    const float contentMaxX = ImGui::GetWindowContentRegionMax().x;
    const float rx = contentMaxX - rightBtnsW;
    const float pillsEndX = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x;
    const float exactSearchW = rx - pillsEndX - 12.0f;

    if (exactSearchW >= 72.0f) {
        ImGui::SameLine(0.0f, 6.0f);
        DrawSearchInput("##AssetSearch", (exactSearchW >= 138.0f) ? "Filter assets..." : "Filter...",
                        assetsSearch, sizeof(assetsSearch), std::min(185.0f, exactSearchW), fontSemibold);
    }

    const float curEndX = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x;
    if (rx >= curEndX + 4.0f) {
        ImGui::SameLine();
        ImGui::SetCursorPosX(rx);
    } else {
        ImGui::SameLine(0.0f, 4.0f);
    }
    if (DrawSolidButton("Refresh", "AstRef", ImVec2(refW, bh), secSt, fontSemibold, Icon::Refresh, 11.0f)) {
        actions.refreshAssetsRequested = true;
        forceAssetRefresh = true;
    }
    ImGui::SameLine(0.0f, 2.0f);
    if (DrawSolidButton("Export", "AstExp", ImVec2(expW, bh), secSt, fontSemibold, Icon::Export, 11.0f)) {
        openExportModal = true;
    }

    ImGui::Separator();

    const bool hasSelSprite = (selected != kNullEntity && registry.Exists(selected) && registry.sprites.Has(selected));
    const std::string activeTex = hasSelSprite ? registry.sprites.Get(selected).textureName : "";

    // Zero-Sliver Wrapping Grid of Sharp 112x82 Cards (Row 1 sits cleanly inside 1280x720 dock with zero Row 2 sliver!)
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 3.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 14.0f));
    if (ImGui::BeginChild("##AssetCardGrid", ImVec2(0.0f, 0.0f), ImGuiChildFlags_AlwaysUseWindowPadding)) {
        const float cardW = 112.0f;
        const float thumbSz = 36.0f;
        const float cardH = 82.0f;
        const float spX = 8.0f;
        const float availX = std::max(cardW, ImGui::GetContentRegionAvail().x);
        const int cols = std::max(1, static_cast<int>((availX + spX) / (cardW + spX)));
        int cardIdx = 0;

        auto drawAssetCard = [&](const char* uid, const std::string& title, const std::string& sub,
                                 Icon icon, const ImVec4& iconCol, bool highlight, const char* tooltip,
                                 unsigned int glTexId = 0) -> bool {
            if (cardIdx % cols != 0) ImGui::SameLine(0.0f, spX);
            ++cardIdx;

            ImGui::PushID(uid);
            const ImVec2 cMin = ImGui::GetCursorScreenPos();

            ImGui::PushStyleColor(ImGuiCol_ChildBg,
                                  highlight ? ImVec4(accentColor.x * 0.28f + kCardBg.x * 0.72f,
                                                     accentColor.y * 0.28f + kCardBg.y * 0.72f,
                                                     accentColor.z * 0.28f + kCardBg.z * 0.72f, 1.0f)
                                            : kCardBg);
            ImGui::PushStyleColor(ImGuiCol_Border, highlight ? accentBright : kCardBorder);
            ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f, 4.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 1.0f));

            if (ImGui::BeginChild("##Card", ImVec2(cardW, cardH), ImGuiChildFlags_Borders,
                                  ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
                const float imgOff = (ImGui::GetContentRegionAvail().x - thumbSz) * 0.5f;
                if (imgOff > 0.0f) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + imgOff);

                if (glTexId != 0) {
                    ImGui::Image(static_cast<ImTextureID>(static_cast<intptr_t>(glTexId)),
                                 ImVec2(thumbSz, thumbSz), ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f));
                } else {
                    const ImVec2 ip = ImGui::GetCursorScreenPos();
                    ImGui::Dummy(ImVec2(thumbSz, thumbSz));
                    EditorIcons::DrawIcon(ImGui::GetWindowDrawList(), icon,
                                          ImVec2(ip.x + thumbSz * 0.5f, ip.y + thumbSz * 0.5f),
                                          22.0f, ImGui::GetColorU32(iconCol));
                }

                std::string disp = title;
                if (disp.size() > 14) disp = disp.substr(0, 12) + "..";
                ImGui::SetWindowFontScale(0.88f);
                ImGui::TextUnformatted(disp.c_str());

                ImGui::SetWindowFontScale(0.76f);
                ImGui::TextDisabled("%s", sub.c_str());
                ImGui::SetWindowFontScale(1.0f);
            }
            ImGui::EndChild();
            ImGui::PopStyleVar(3);
            ImGui::PopStyleColor(2);

            bool clicked = false;
            if (ImGui::IsItemHovered()) {
                ImGui::GetWindowDrawList()->AddRect(cMin, ImVec2(cMin.x + cardW, cMin.y + cardH),
                                                    ImGui::GetColorU32(accentBright), 0.0f, 0, 1.5f);
                if (tooltip) ImGui::SetTooltip("%s", tooltip);
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) clicked = true;
            }
            ImGui::PopID();
            return clicked;
        };

        // 1. Textures
        if (assetsCategory == 0 || assetsCategory == 1) {
            for (size_t i = 0; i < textureList.size(); ++i) {
                const std::string& tn = textureList[i];
                if (!ContainsCaseInsensitive(tn, assetsSearch)) continue;
                int tw = 0, th = 0;
                const unsigned int glId = LookupTextureGLId(tn, textureInfos, &tw, &th);
                char sub[32], tip[160];
                std::snprintf(sub, sizeof(sub), "%dx%d", tw, th);
                std::snprintf(tip, sizeof(tip), "%s (%dx%d)\n%s", tn.c_str(), tw, th,
                              hasSelSprite ? "Click to apply to selected object" : "Select an object with Appearance to apply");
                std::string uid = "tex_" + std::to_string(i);
                if (drawAssetCard(uid.c_str(), tn, sub, Icon::Sprite, kTextPrimary,
                                  hasSelSprite && activeTex == tn, tip, glId) && hasSelSprite) {
                    if (mode == EditorMode::Edit) PushUndo(undoStack, redoStack, registry.Snapshot());
                    registry.sprites.Get(selected).textureName = tn;
                    Logger::Info("Applied texture '" + tn + "'", "Assets");
                }
            }
        }

        // 2. Audio Clips
        if (assetsCategory == 0 || assetsCategory == 2) {
            for (size_t i = 0; i < audioClipList.size(); ++i) {
                const std::string& cn = audioClipList[i];
                if (!ContainsCaseInsensitive(cn, assetsSearch)) continue;
                float dur = 0.0f;
                auto it = audioClipInfos.find(cn);
                if (it != audioClipInfos.end()) dur = it->second.durationSec;
                char sub[32], tip[160];
                std::snprintf(sub, sizeof(sub), "%.2fs  Play", dur);
                std::snprintf(tip, sizeof(tip), "Sound: %s (%.2fs)\nClick to preview", cn.c_str(), dur);
                std::string uid = "aud_" + std::to_string(i);
                if (drawAssetCard(uid.c_str(), cn, sub, Icon::Audio, ImVec4(0.78f, 0.65f, 0.42f, 1.0f), false, tip)) {
                    actions.playAudioClip = cn;
                }
            }
        }

        // 3. Prefabs
        if (assetsCategory == 0 || assetsCategory == 3) {
            for (size_t i = 0; i < cachedPrefabs.size(); ++i) {
                const std::string& pf = cachedPrefabs[i];
                const std::string bn = FileBasename(pf);
                if (!ContainsCaseInsensitive(bn, assetsSearch)) continue;
                std::string tip = "Prefab: " + pf + "\nClick to spawn";
                std::string uid = "pfb_" + std::to_string(i);
                if (drawAssetCard(uid.c_str(), bn, "Prefab", Icon::Prefab, kPrefabSteel, false, tip.c_str())) {
                    actions.instantiatePrefabPath = pf;
                }
            }
        }

        // 4. Scenes & Built-In Demos
        if (assetsCategory == 0 || assetsCategory == 4) {
            struct DemoCard { const char* name; DemoPreset preset; ImVec4 col; };
            const DemoCard demos[4] = {
                {"Platformer", DemoPreset::Platformer,       ImVec4(0.54f, 0.69f, 0.84f, 1.0f)},
                {"Sandbox",    DemoPreset::PhysicsSandbox,   ImVec4(0.50f, 0.71f, 0.75f, 1.0f)},
                {"Particles",  DemoPreset::ParticleShowcase, ImVec4(0.80f, 0.68f, 0.42f, 1.0f)},
                {"Dungeon 2D", DemoPreset::TilemapDungeon,   ImVec4(0.49f, 0.71f, 0.58f, 1.0f)},
            };
            for (int i = 0; i < 4; ++i) {
                if (!ContainsCaseInsensitive(demos[i].name, assetsSearch)) continue;
                std::string uid = "demo_" + std::to_string(i);
                std::string tip = std::string("Click to load ") + demos[i].name + " demo";
                if (drawAssetCard(uid.c_str(), demos[i].name, "Demo", Icon::Scene, demos[i].col, false, tip.c_str())) {
                    actions.loadPreset = demos[i].preset;
                }
            }
            for (size_t i = 0; i < cachedScenes.size(); ++i) {
                const std::string& sp = cachedScenes[i];
                const std::string bn = FileBasename(sp);
                if (!ContainsCaseInsensitive(bn, assetsSearch)) continue;
                std::string uid = "scn_" + std::to_string(i);
                std::string tip = "Scene: " + sp + "\nClick to load";
                if (drawAssetCard(uid.c_str(), bn, "Scene", Icon::Scene, ImVec4(0.66f, 0.71f, 0.78f, 1.0f),
                                  sp == settings.currentScenePath, tip.c_str())) {
                    actions.scenePathAction = sp;
                    actions.loadRequested = true;
                }
            }
        }

        // 5. Scripts
        if (assetsCategory == 0 || assetsCategory == 5) {
            for (size_t i = 0; i < cachedScripts.size(); ++i) {
                const std::string& scp = cachedScripts[i];
                const std::string bn = FileBasename(scp);
                if (!ContainsCaseInsensitive(bn, assetsSearch)) continue;
                std::string uid = "scr_" + std::to_string(i);
                std::string tip = "Script: " + scp + "\nClick to open in Script Editor";
                if (drawAssetCard(uid.c_str(), bn, "Script", Icon::Script, ImVec4(0.56f, 0.70f, 0.82f, 1.0f), false, tip.c_str())) {
                    std::string code;
                    if (ScriptEngine::LoadScriptFile(scp, code) && selected != kNullEntity && registry.Exists(selected)) {
                        if (mode == EditorMode::Edit) PushUndo(undoStack, redoStack, registry.Snapshot());
                        if (!registry.scripts.Has(selected)) registry.scripts.Add(selected, ScriptComponent{});
                        ScriptComponent& sc = registry.scripts.Get(selected);
                        sc.scriptName = bn;
                        sc.sourceCode = code;
                        scriptEditorEntity = kNullEntity;
                        OpenWindow("script");
                    }
                }
            }
        }

        if (cardIdx == 0) ImGui::TextDisabled("No matching assets found.");
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);

    ImGui::End();
}

void EditorUI::DrawConsolePanel(SceneSettings& settings, EditorActions& actions) {
    if (!showConsole) return;
    if (!ImGui::Begin("Console", &showConsole, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }

    const auto& entries = Logger::Entries();
    int infoCount = 0, warnCount = 0, errorCount = 0;
    for (const auto& e : entries) {
        if (e.level == LogLevel::Info) ++infoCount;
        else if (e.level == LogLevel::Warn) ++warnCount;
        else ++errorCount;
    }

    const SolidBtnStyle secSt = SecondaryStyle();
    const SolidBtnStyle blueOn = ActiveToggleBlueStyle();
    const float bh = 24.0f;

    // Dual-Coded Solid Filter Pills + Clear + Collapse + Embedded-Icon Search
    if (DrawSolidButton("All", "CFAll", ImVec2(48.0f, bh), consoleLevelFilter == 0 ? blueOn : secSt, fontSemibold, Icon::All, 11.0f))
        consoleLevelFilter = 0;
    ImGui::SameLine(0.0f, 2.0f);
    char b[32];
    std::snprintf(b, sizeof(b), "Info %d", infoCount);
    if (DrawSolidButton(b, "CFInf", ImVec2(62.0f, bh), consoleLevelFilter == 1 ? blueOn : secSt, fontSemibold))
        consoleLevelFilter = 1;
    ImGui::SameLine(0.0f, 2.0f);
    std::snprintf(b, sizeof(b), "Warn %d", warnCount);
    if (DrawSolidButton(b, "CFWrn", ImVec2(68.0f, bh), consoleLevelFilter == 2 ? AmberStyle() : secSt, fontSemibold))
        consoleLevelFilter = 2;
    ImGui::SameLine(0.0f, 2.0f);
    std::snprintf(b, sizeof(b), "Error %d", errorCount);
    if (DrawSolidButton(b, "CFErr", ImVec2(68.0f, bh), consoleLevelFilter == 3 ? DangerStyle() : secSt, fontSemibold))
        consoleLevelFilter = 3;

    ImGui::SameLine(0.0f, 10.0f);
    if (DrawSolidButton("Clear", "CFClr", ImVec2(66.0f, bh), secSt, fontSemibold, Icon::Clear, 11.0f)) {
        Logger::Clear();
        lastConsoleEntryCount = 0;
    }
    ImGui::SameLine(0.0f, 2.0f);
    if (DrawSolidButton("Collapse", "CFCol", ImVec2(70.0f, bh), consoleCollapse ? blueOn : secSt, fontSemibold)) {
        consoleCollapse = !consoleCollapse;
    }

    const float btnsEndX = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x;
    const float remW = ImGui::GetWindowContentRegionMax().x - btnsEndX - 8.0f;
    if (remW >= 78.0f) {
        ImGui::SameLine(0.0f, 8.0f);
        DrawSearchInput("##CSearch", (remW >= 130.0f) ? "Filter logs..." : "Filter...",
                        consoleSearch, sizeof(consoleSearch), std::min(190.0f, remW), fontSemibold);
    }
    (void)settings;

    ImGui::Separator();

    const float cmdBarH = 28.0f;
    const float logH = std::max(28.0f, ImGui::GetContentRegionAvail().y - cmdBarH - 5.0f);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kInputBg);
    ImGui::PushStyleColor(ImGuiCol_Border, kInputBorder);
    if (ImGui::BeginChild("##ConsoleLogs", ImVec2(0.0f, logH), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar)) {
        if (fontMono) ImGui::PushFont(fontMono);

        struct DisplayRow { LogEntry entry; int count = 1; };
        std::vector<DisplayRow> rows;
        rows.reserve(entries.size());

        for (const auto& e : entries) {
            if (consoleLevelFilter == 1 && e.level != LogLevel::Info) continue;
            if (consoleLevelFilter == 2 && e.level != LogLevel::Warn) continue;
            if (consoleLevelFilter == 3 && e.level != LogLevel::Error) continue;
            if (!ContainsCaseInsensitive(e.message, consoleSearch) && !ContainsCaseInsensitive(e.source, consoleSearch)) continue;

            if (consoleCollapse && !rows.empty() &&
                rows.back().entry.level == e.level &&
                rows.back().entry.source == e.source &&
                rows.back().entry.message == e.message) {
                rows.back().count += 1;
                rows.back().entry.timeSec = e.timeSec;
            } else {
                rows.push_back(DisplayRow{e, 1});
            }
        }

        for (const auto& r : rows) {
            const char* lvlTag = "INFO";
            ImVec4 lvlCol = kSteelText;
            ImVec4 msgCol = kTextPrimary;
            if (r.entry.level == LogLevel::Warn) {
                lvlTag = "WARN"; lvlCol = kWarnAmber; msgCol = ImVec4(0.88f, 0.83f, 0.72f, 1.0f);
            } else if (r.entry.level == LogLevel::Error) {
                lvlTag = "ERR "; lvlCol = kErrCrimson; msgCol = ImVec4(0.90f, 0.78f, 0.78f, 1.0f);
            }
            ImGui::TextColored(kTextSecondary, "[%06.2fs]", r.entry.timeSec);
            ImGui::SameLine(0.0f, 6.0f);
            ImGui::TextColored(ImVec4(0.72f, 0.77f, 0.85f, 1.0f), "[%s]", r.entry.source.c_str());
            ImGui::SameLine(0.0f, 6.0f);
            ImGui::TextColored(lvlCol, "[%s]", lvlTag);
            ImGui::SameLine(0.0f, 6.0f);
            ImGui::TextColored(msgCol, "%s", r.entry.message.c_str());
            if (r.count > 1) {
                ImGui::SameLine(0.0f, 8.0f);
                ImGui::TextColored(accentBright, "(x%d)", r.count);
            }
        }

        if (consoleAutoScroll && (entries.size() != lastConsoleEntryCount || ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4.0f)) {
            ImGui::SetScrollHereY(1.0f);
        }
        lastConsoleEntryCount = entries.size();
        if (fontMono) ImGui::PopFont();
    }
    ImGui::EndChild();
    ImGui::PopStyleColor(2);

    // Bottom Interactive Command Bar with dual-coded Solid "[Run] Run" button
    if (fontMono) ImGui::PushFont(fontMono);
    ImGui::TextColored(accentBright, ">");
    ImGui::SameLine(0.0f, 6.0f);
    ImGui::SetNextItemWidth(std::max(100.0f, ImGui::GetContentRegionAvail().x - 74.0f));
    bool submit = ImGui::InputTextWithHint("##ConsoleCmd",
                                           "help | demo dungeon | gravity -15 | raycast | play",
                                           consoleCmdBuf, sizeof(consoleCmdBuf),
                                           ImGuiInputTextFlags_EnterReturnsTrue);
    if (fontMono) ImGui::PopFont();
    ImGui::SameLine(0.0f, 6.0f);
    if (DrawSolidButton("Run", "CmdRun", ImVec2(66.0f, ImGui::GetFrameHeight()),
                        PrimaryStyle(accentColor, accentHover, accentDark), fontSemibold, Icon::Run, 11.0f) || submit) {
        if (consoleCmdBuf[0] != '\0') {
            actions.consoleCommand = consoleCmdBuf;
            consoleCmdBuf[0] = '\0';
        }
    }

    ImGui::End();
}

void EditorUI::DrawAnimationWindow(Registry& registry,
                                   EntityID selected,
                                   std::vector<std::vector<EntitySnapshot>>& undoStack,
                                   std::vector<std::vector<EntitySnapshot>>& redoStack,
                                   EditorMode mode,
                                   EditorActions& actions) {
    if (!showAnimation) return;
    if (!ImGui::Begin("Animation", &showAnimation, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }

    const SolidBtnStyle secSt = SecondaryStyle();
    const SolidBtnStyle primSt = PrimaryStyle(accentColor, accentHover, accentDark);

    EntityID animEnt = kNullEntity;
    if (selected != kNullEntity && registry.Exists(selected) && registry.animators.Has(selected)) {
        animEnt = selected;
        animTargetEntity = selected;
    } else if (animTargetEntity != kNullEntity && registry.Exists(animTargetEntity) && registry.animators.Has(animTargetEntity)) {
        animEnt = animTargetEntity;
    } else if (!registry.animators.Ids().empty()) {
        animEnt = registry.animators.Ids().front();
        animTargetEntity = animEnt;
    }

    auto addAnimatorTo = [&](EntityID targetId) {
        if (mode == EditorMode::Edit) PushUndo(undoStack, redoStack, registry.Snapshot());
        Animator2D newAnim;
        newAnim.duration = 2.0f;
        newAnim.playing = true;
        newAnim.loop = true;
        if (registry.transforms.Has(targetId)) {
            const Transform& t = registry.transforms.Get(targetId);
            newAnim.keyframes.push_back({0.0f, AnimProperty::PosY, t.y, true});
            newAnim.keyframes.push_back({1.0f, AnimProperty::PosY, t.y + 0.35f, true});
            newAnim.keyframes.push_back({2.0f, AnimProperty::PosY, t.y, true});
        }
        registry.animators.Add(targetId, newAnim);
        animTargetEntity = targetId;
        Logger::Info("Added Animation to '" + registry.Name(targetId) + "'", "Animation");
    };

    if (animEnt == kNullEntity) {
        if (selected == kNullEntity || !registry.Exists(selected)) {
            ImGui::TextDisabled("Select an object to create keyframe animations.");
        } else {
            ImGui::Text("'%s' does not have an Animation component yet.", registry.Name(selected).c_str());
            ImGui::Spacing();
            if (DrawSolidButton("Add Animation Component", "AddAnimEmpty", ImVec2(220.0f, 30.0f), primSt, fontSemibold)) {
                addAnimatorTo(selected);
            }
        }
        ImGui::End();
        return;
    }

    Animator2D& anim = registry.animators.Get(animEnt);
    anim.duration = std::max(0.1f, anim.duration);
    anim.currentTime = std::clamp(anim.currentTime, 0.0f, anim.duration);
    if (selectedKeyframeIndex >= static_cast<int>(anim.keyframes.size())) selectedKeyframeIndex = -1;

    const float bh = 25.0f;
    ImGui::SetNextItemWidth(130.0f);
    if (ImGui::BeginCombo("##AnimTarget", registry.Name(animEnt).c_str())) {
        for (EntityID cand : registry.animators.Ids()) {
            if (!registry.Exists(cand)) continue;
            if (ImGui::Selectable((registry.Name(cand) + "##ATgt" + std::to_string(cand)).c_str(), cand == animEnt)) {
                animTargetEntity = cand; animEnt = cand; selectedKeyframeIndex = -1;
            }
        }
        ImGui::EndCombo();
    }

    if (selected != kNullEntity && registry.Exists(selected) && !registry.animators.Has(selected)) {
        ImGui::SameLine(0.0f, 4.0f);
        if (DrawSolidButton("+ Selected", "AnimAddSel", ImVec2(82.0f, bh), secSt, fontSemibold)) {
            addAnimatorTo(selected);
        }
    }

    ImGui::SameLine(0.0f, 6.0f);
    if (DrawSolidButton(anim.playing ? "Pause" : "Play", "AnimPlay", ImVec2(68.0f, bh),
                        anim.playing ? AmberStyle() : EmeraldStyle(), fontSemibold,
                        anim.playing ? Icon::Pause : Icon::Play, 10.0f)) {
        anim.playing = !anim.playing;
    }
    ImGui::SameLine(0.0f, 4.0f);
    if (DrawSolidButton("Loop", "AnimLoop", ImVec2(64.0f, bh),
                        anim.loop ? ActiveToggleBlueStyle() : secSt, fontSemibold, Icon::Refresh, 10.0f)) {
        anim.loop = !anim.loop;
    }
    ImGui::SameLine(0.0f, 6.0f);
    ImGui::SetNextItemWidth(64.0f);
    ImGui::DragFloat("##ATDur", &anim.duration, 0.05f, 0.1f, 30.0f, "%.2fs", ImGuiSliderFlags_AlwaysClamp);

    ImGui::SameLine(0.0f, 6.0f);
    ImGui::SetNextItemWidth(82.0f);
    if (ImGui::BeginCombo("##AddKeyProp", AnimPropertyName(addKeyProp))) {
        for (int i = 0; i <= static_cast<int>(AnimProperty::Alpha); ++i) {
            const auto p = static_cast<AnimProperty>(i);
            if (ImGui::Selectable(AnimPropertyName(p), addKeyProp == p)) addKeyProp = p;
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine(0.0f, 4.0f);
    if (DrawSolidButton("Key", "AnimAddKey", ImVec2(58.0f, bh), primSt, fontSemibold, Icon::Plus, 10.0f)) {
        if (mode == EditorMode::Edit) PushUndo(undoStack, redoStack, registry.Snapshot());
        float sampleVal = 0.0f;
        if (registry.transforms.Has(animEnt)) {
            const Transform& t = registry.transforms.Get(animEnt);
            switch (addKeyProp) {
                case AnimProperty::PosX:     sampleVal = t.x; break;
                case AnimProperty::PosY:     sampleVal = t.y; break;
                case AnimProperty::Rotation: sampleVal = t.rotation; break;
                case AnimProperty::ScaleX:   sampleVal = t.sx; break;
                case AnimProperty::ScaleY:   sampleVal = t.sy; break;
                case AnimProperty::Alpha:
                    sampleVal = registry.sprites.Has(animEnt) ? registry.sprites.Get(animEnt).alpha : 1.0f;
                    break;
            }
        }
        bool updated = false;
        for (size_t i = 0; i < anim.keyframes.size(); ++i) {
            if (anim.keyframes[i].prop == addKeyProp && std::abs(anim.keyframes[i].time - anim.currentTime) < 0.03f) {
                anim.keyframes[i].value = sampleVal; selectedKeyframeIndex = static_cast<int>(i); updated = true; break;
            }
        }
        if (!updated) {
            anim.keyframes.push_back(AnimKeyframe{anim.currentTime, addKeyProp, sampleVal, true});
            selectedKeyframeIndex = static_cast<int>(anim.keyframes.size()) - 1;
        }
    }
    ImGui::SameLine(0.0f, 4.0f);
    ImGui::BeginDisabled(selectedKeyframeIndex < 0);
    if (DrawSolidButton("Del Key", "AnimDelKey", ImVec2(72.0f, bh), secSt, fontSemibold, Icon::Trash, 10.0f) &&
        selectedKeyframeIndex >= 0 && selectedKeyframeIndex < static_cast<int>(anim.keyframes.size())) {
        if (mode == EditorMode::Edit) PushUndo(undoStack, redoStack, registry.Snapshot());
        anim.keyframes.erase(anim.keyframes.begin() + selectedKeyframeIndex);
        selectedKeyframeIndex = -1;
    }
    ImGui::EndDisabled();

    ImGui::Separator();

    // Scrubbable Ruler + 6 Property Tracks
    if (ImGui::BeginChild("##TimelineCanvas", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 canvasMin = ImGui::GetCursorScreenPos();
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const float labelW = 88.0f;
        const float rulerH = 22.0f;
        const float rowH = 20.0f;
        const float trackW = std::max(120.0f, avail.x - labelW - 12.0f);
        const float totalH = rulerH + 6.0f * rowH;

        ImGui::InvisibleButton("##TimelineInteract", ImVec2(labelW + trackW, totalH));
        const bool canvasHovered = ImGui::IsItemHovered();
        const ImVec2 mouse = ImGui::GetMousePos();
        const float trackX0 = canvasMin.x + labelW;
        const float trackX1 = trackX0 + trackW;

        dl->AddRectFilled(canvasMin, ImVec2(trackX1, canvasMin.y + rulerH), ImGui::GetColorU32(kCardBg));
        dl->AddLine(ImVec2(canvasMin.x, canvasMin.y + rulerH), ImVec2(trackX1, canvasMin.y + rulerH), ImGui::GetColorU32(kHairline));
        dl->AddLine(ImVec2(trackX0, canvasMin.y), ImVec2(trackX0, canvasMin.y + totalH), ImGui::GetColorU32(kHairline));

        if (fontMono) ImGui::PushFont(fontMono);
        for (int i = 0; i <= 8; ++i) {
            const float frac = static_cast<float>(i) / 8.0f;
            const float tx = trackX0 + frac * trackW;
            dl->AddLine(ImVec2(tx, canvasMin.y + 10.0f), ImVec2(tx, canvasMin.y + totalH), IM_COL32(255, 255, 255, 28));
            if (i < 8) {
                char tb[16];
                std::snprintf(tb, sizeof(tb), "%.1fs", frac * anim.duration);
                dl->AddText(ImVec2(tx + 4.0f, canvasMin.y + 3.0f), IM_COL32(204, 211, 222, 245), tb);
            }
        }
        if (fontMono) ImGui::PopFont();

        for (int r = 0; r < 6; ++r) {
            const float ry = canvasMin.y + rulerH + static_cast<float>(r) * rowH;
            const ImU32 rowBg = (r % 2 == 0) ? IM_COL32(37, 41, 48, 255) : IM_COL32(44, 48, 57, 255);
            dl->AddRectFilled(ImVec2(canvasMin.x, ry), ImVec2(trackX1, ry + rowH), rowBg);
            dl->AddText(ImVec2(canvasMin.x + 8.0f, ry + 2.0f), IM_COL32(236, 240, 246, 245),
                        AnimPropertyName(static_cast<AnimProperty>(r)));
        }

        if (canvasHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            int hitKey = -1;
            for (int i = 0; i < static_cast<int>(anim.keyframes.size()); ++i) {
                const AnimKeyframe& kf = anim.keyframes[static_cast<size_t>(i)];
                const float kx = trackX0 + std::clamp(kf.time / anim.duration, 0.0f, 1.0f) * trackW;
                const float ky = canvasMin.y + rulerH + (static_cast<float>(static_cast<int>(kf.prop)) + 0.5f) * rowH;
                if (std::abs(mouse.x - kx) <= 8.0f && std::abs(mouse.y - ky) <= 8.0f) { hitKey = i; break; }
            }
            if (hitKey >= 0) {
                selectedKeyframeIndex = hitKey;
                draggingKeyframeIndex = hitKey;
                addKeyProp = anim.keyframes[static_cast<size_t>(hitKey)].prop;
                if (mode == EditorMode::Edit) preEditState = registry.Snapshot();
            } else if (mouse.x >= trackX0 && mouse.x <= trackX1) {
                scrubbingTimeline = true;
            }
        }

        if (draggingKeyframeIndex >= 0 && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            if (draggingKeyframeIndex < static_cast<int>(anim.keyframes.size())) {
                const float frac = std::clamp((mouse.x - trackX0) / trackW, 0.0f, 1.0f);
                anim.keyframes[static_cast<size_t>(draggingKeyframeIndex)].time = frac * anim.duration;
                anim.currentTime = frac * anim.duration;
                actions.scrubAnimation = true;
                actions.scrubAnimationTime = anim.currentTime;
            }
        } else if (draggingKeyframeIndex >= 0 && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
            if (mode == EditorMode::Edit && !preEditState.empty()) PushUndo(undoStack, redoStack, preEditState);
            draggingKeyframeIndex = -1;
        }

        if (scrubbingTimeline && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            const float frac = std::clamp((mouse.x - trackX0) / trackW, 0.0f, 1.0f);
            anim.currentTime = frac * anim.duration;
            actions.scrubAnimation = true;
            actions.scrubAnimationTime = anim.currentTime;
        } else if (scrubbingTimeline && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            scrubbingTimeline = false;
        }

        for (int i = 0; i < static_cast<int>(anim.keyframes.size()); ++i) {
            const AnimKeyframe& kf = anim.keyframes[static_cast<size_t>(i)];
            const float kx = trackX0 + std::clamp(kf.time / anim.duration, 0.0f, 1.0f) * trackW;
            const float ky = canvasMin.y + rulerH + (static_cast<float>(static_cast<int>(kf.prop)) + 0.5f) * rowH;
            const bool isSel = (i == selectedKeyframeIndex);
            const float d = isSel ? 6.5f : 5.2f;
            ImVec2 pts[4] = {ImVec2(kx, ky - d), ImVec2(kx + d, ky), ImVec2(kx, ky + d), ImVec2(kx - d, ky)};
            dl->AddConvexPolyFilled(pts, 4, isSel ? IM_COL32(138, 182, 224, 255) : IM_COL32(204, 174, 96, 255));
            dl->AddPolyline(pts, 4, IM_COL32(238, 242, 248, isSel ? 245 : 175), ImDrawFlags_Closed, 1.2f);
            if (canvasHovered && std::abs(mouse.x - kx) <= 8.0f && std::abs(mouse.y - ky) <= 8.0f) {
                ImGui::SetTooltip("%s\nt = %.2fs  |  val = %.3f", AnimPropertyName(kf.prop), kf.time, kf.value);
            }
        }

        const float headX = trackX0 + std::clamp(anim.currentTime / anim.duration, 0.0f, 1.0f) * trackW;
        dl->AddLine(ImVec2(headX, canvasMin.y), ImVec2(headX, canvasMin.y + totalH), IM_COL32(115, 162, 210, 235), 2.0f);
        dl->AddTriangleFilled(ImVec2(headX - 5.5f, canvasMin.y + 1.0f),
                              ImVec2(headX + 5.5f, canvasMin.y + 1.0f),
                              ImVec2(headX, canvasMin.y + 11.0f),
                              IM_COL32(115, 162, 210, 255));
    }
    ImGui::EndChild();

    ImGui::End();
}

void EditorUI::DrawTilemapWindow(Registry& registry,
                                 const Camera& cam,
                                 EntityID& selected,
                                 std::vector<std::vector<EntitySnapshot>>& undoStack,
                                 std::vector<std::vector<EntitySnapshot>>& redoStack,
                                 EditorMode mode,
                                 const std::vector<std::string>& textureList) {
    if (!showTilemap) return;
    if (!ImGui::Begin("Tilemap", &showTilemap, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }

    const SolidBtnStyle secSt = SecondaryStyle();
    const SolidBtnStyle primSt = PrimaryStyle(accentColor, accentHover, accentDark);
    const float bh = 25.0f;

    EntityID tmId = kNullEntity;
    if (selected != kNullEntity && registry.Exists(selected) && registry.tilemaps.Has(selected)) tmId = selected;
    else if (!registry.tilemaps.Ids().empty()) tmId = registry.tilemaps.Ids().front();

    const bool paintActive = (currentTool == EditorTool::TilePaint && !tileEraseMode);
    const bool eraseActive = (currentTool == EditorTool::TilePaint && tileEraseMode);

    if (DrawSolidButton("Paint", "TmPaint", ImVec2(72.0f, bh), paintActive ? primSt : secSt, fontSemibold, Icon::TilePaint, 11.0f)) {
        SetTool(EditorTool::TilePaint); tileEraseMode = false;
    }
    ImGui::SameLine(0.0f, 4.0f);
    if (DrawSolidButton("Erase", "TmErase", ImVec2(72.0f, bh), eraseActive ? AmberStyle() : secSt, fontSemibold, Icon::Clear, 11.0f)) {
        SetTool(EditorTool::TilePaint); tileEraseMode = true;
    }
    ImGui::SameLine(0.0f, 8.0f);

    if (tmId != kNullEntity) {
        if (DrawSolidButton("Clear All Tiles", "TmClr", ImVec2(124.0f, bh), DangerStyle(), fontSemibold, Icon::Trash, 11.0f) && mode == EditorMode::Edit) {
            PushUndo(undoStack, redoStack, registry.Snapshot());
            registry.tilemaps.Get(tmId).tiles.clear();
        }
        ImGui::SameLine(0.0f, 10.0f);
        ImGui::TextDisabled("Target: %s (%zu tiles)  |  LMB Paint, RMB Erase",
                            registry.Name(tmId).c_str(), registry.tilemaps.Get(tmId).tiles.size());
    } else {
        if (DrawSolidButton("+ Create Tilemap", "TmNew", ImVec2(140.0f, bh), primSt, fontSemibold) && mode == EditorMode::Edit) {
            SpawnEntityTemplate(EntityTemplate::Tilemap, registry, cam, undoStack, redoStack, selected);
        }
    }

    ImGui::Separator();

    if (ImGui::BeginTable("##TilePaletteSplit", 2, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Presets", ImGuiTableColumnFlags_WidthStretch, 0.58f);
        ImGui::TableSetupColumn("Brush", ImGuiTableColumnFlags_WidthStretch, 0.42f);
        ImGui::TableNextRow();

        ImGui::TableSetColumnIndex(0);
        constexpr int kPresetCount = static_cast<int>(sizeof(kTilePresets) / sizeof(kTilePresets[0]));
        const float swW = 104.0f;
        const float availX = std::max(swW, ImGui::GetContentRegionAvail().x);
        const int cols = std::max(1, static_cast<int>((availX + 6.0f) / (swW + 6.0f)));
        ImDrawList* dl = ImGui::GetWindowDrawList();

        for (int i = 0; i < kPresetCount; ++i) {
            if (i % cols != 0) ImGui::SameLine(0.0f, 6.0f);
            const auto& pr = kTilePresets[i];
            const bool isSel = (selectedTilePreset == i && !tileEraseMode);
            ImGui::PushID(i);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            SolidBtnStyle swSt = secSt;
            if (isSel) { swSt.bg = kCardBg; swSt.border = accentBright; }
            if (DrawSolidButton("", "SwBtn", ImVec2(swW, 38.0f), swSt, fontSemibold)) {
                selectedTilePreset = i;
                tileBrush.color[0] = pr.color[0]; tileBrush.color[1] = pr.color[1]; tileBrush.color[2] = pr.color[2];
                tileBrush.shape = pr.shape; tileBrush.solid = pr.solid;
                SetTool(EditorTool::TilePaint); tileEraseMode = false;
            }
            dl->AddRectFilled(ImVec2(p.x + 8.0f, p.y + 9.0f), ImVec2(p.x + 28.0f, p.y + 29.0f),
                              ImGui::GetColorU32(ImVec4(pr.color[0], pr.color[1], pr.color[2], 1.0f)), 0.0f);
            dl->AddRect(ImVec2(p.x + 8.0f, p.y + 9.0f), ImVec2(p.x + 28.0f, p.y + 29.0f),
                        IM_COL32(255, 255, 255, 34), 0.0f);
            dl->AddText(ImVec2(p.x + 34.0f, p.y + 11.0f), ImGui::GetColorU32(kTextPrimary), pr.name);
            ImGui::PopID();
        }

        ImGui::TableSetColumnIndex(1);
        ImGui::PushItemWidth(-80.0f);
        ImGui::ColorEdit3("Color", tileBrush.color);
        if (ImGui::BeginCombo("Shape", SpriteShapeName(tileBrush.shape))) {
            for (int i = 0; i <= static_cast<int>(SpriteShape::SoftGlow); ++i) {
                const auto sh = static_cast<SpriteShape>(i);
                if (ImGui::Selectable(SpriteShapeName(sh), tileBrush.shape == sh)) tileBrush.shape = sh;
            }
            ImGui::EndCombo();
        }
        if (ImGui::BeginCombo("Texture", tileBrush.textureName.c_str())) {
            for (const auto& tn : textureList) {
                if (ImGui::Selectable(tn.c_str(), tileBrush.textureName == tn)) tileBrush.textureName = tn;
            }
            ImGui::EndCombo();
        }
        ImGui::Checkbox("Solid Collider", &tileBrush.solid);
        ImGui::PopItemWidth();

        ImGui::EndTable();
    }

    ImGui::End();
}

void EditorUI::DrawScriptEditorWindow(Registry& registry,
                                      EntityID selected,
                                      std::vector<std::vector<EntitySnapshot>>& undoStack,
                                      std::vector<std::vector<EntitySnapshot>>& redoStack,
                                      EditorMode mode) {
    if (!showScriptEditor) return;
    if (!ImGui::Begin("Script Editor", &showScriptEditor, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }

    const SolidBtnStyle secSt = SecondaryStyle();
    const SolidBtnStyle primSt = PrimaryStyle(accentColor, accentHover, accentDark);

    EntityID scrEnt = kNullEntity;
    if (selected != kNullEntity && registry.Exists(selected) && registry.scripts.Has(selected)) {
        scrEnt = selected;
        scriptTargetEntity = selected;
    } else if (scriptTargetEntity != kNullEntity && registry.Exists(scriptTargetEntity) && registry.scripts.Has(scriptTargetEntity)) {
        scrEnt = scriptTargetEntity;
    } else if (!registry.scripts.Ids().empty()) {
        scrEnt = registry.scripts.Ids().front();
        scriptTargetEntity = scrEnt;
    }

    auto addScriptTo = [&](EntityID targetId) {
        if (mode == EditorMode::Edit) PushUndo(undoStack, redoStack, registry.Snapshot());
        ScriptComponent newSc;
        newSc.enabled = true;
        newSc.scriptName = "CustomBehaviour";
        newSc.sourceCode = "on_update:\nrotate(1.5 * dt)\n";
        registry.scripts.Add(targetId, newSc);
        scriptTargetEntity = targetId;
        scriptEditorEntity = kNullEntity;
    };

    if (scrEnt == kNullEntity) {
        if (selected == kNullEntity || !registry.Exists(selected)) {
            ImGui::TextDisabled("Select an object to attach or edit a WaryScript.");
        } else {
            ImGui::Text("'%s' has no Script component yet.", registry.Name(selected).c_str());
            ImGui::Spacing();
            if (DrawSolidButton("Add Script Component", "AddScrEmpty", ImVec2(200.0f, 30.0f), primSt, fontSemibold)) {
                addScriptTo(selected);
            }
        }
        ImGui::End();
        return;
    }

    ScriptComponent& sc = registry.scripts.Get(scrEnt);
    if (scriptEditorEntity != scrEnt || scriptEditorSyncedSource != sc.sourceCode) {
        scriptEditorEntity = scrEnt;
        scriptEditorSyncedSource = sc.sourceCode;
        std::strncpy(scriptCodeBuf.data(), sc.sourceCode.c_str(), scriptCodeBuf.size() - 1);
        scriptCodeBuf[scriptCodeBuf.size() - 1] = '\0';
        std::string err;
        scriptValidationOk = ScriptEngine::Validate(sc.sourceCode, err);
        scriptValidationMsg = scriptValidationOk ? "Valid" : err;
    }

    const float bh = 25.0f;
    // Row 1: Target Entity + Add to Selected + Script Name
    ImGui::SetNextItemWidth(124.0f);
    if (ImGui::BeginCombo("##ScrTarget", registry.Name(scrEnt).c_str())) {
        for (EntityID cand : registry.scripts.Ids()) {
            if (!registry.Exists(cand)) continue;
            if (ImGui::Selectable((registry.Name(cand) + "##STgt" + std::to_string(cand)).c_str(), cand == scrEnt)) {
                scriptTargetEntity = cand; scrEnt = cand; scriptEditorEntity = kNullEntity;
            }
        }
        ImGui::EndCombo();
    }

    if (selected != kNullEntity && registry.Exists(selected) && !registry.scripts.Has(selected)) {
        ImGui::SameLine(0.0f, 4.0f);
        if (DrawSolidButton("+ Sel", "ScrAddSel", ImVec2(50.0f, bh), secSt, fontSemibold)) addScriptTo(selected);
    }

    ImGui::SameLine(0.0f, 6.0f);
    char nameBuf[96];
    std::strncpy(nameBuf, sc.scriptName.c_str(), sizeof(nameBuf) - 1);
    nameBuf[sizeof(nameBuf) - 1] = '\0';
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::InputText("##ScrTitle", nameBuf, sizeof(nameBuf))) sc.scriptName = nameBuf;

    // Row 2: Solid Snippets + Validate + Save .ws + Status Badge
    if (DrawSolidButton("Snippets", "ScrSnip", ImVec2(76.0f, bh), secSt, fontSemibold)) {
        ImGui::OpenPopup("##ScriptSnippetsPopup");
    }
    if (ImGui::BeginPopup("##ScriptSnippetsPopup")) {
        for (const auto& pair : ScriptEngine::GetBuiltInSnippets()) {
            if (ImGui::MenuItem(pair.first.c_str())) {
                if (mode == EditorMode::Edit) PushUndo(undoStack, redoStack, registry.Snapshot());
                sc.sourceCode = pair.second;
                sc.scriptName = pair.first;
                scriptEditorEntity = kNullEntity;
                Logger::Info("Loaded snippet '" + pair.first + "'", "Script");
            }
        }
        ImGui::EndPopup();
    }

    ImGui::SameLine(0.0f, 5.0f);
    if (DrawSolidButton("Validate", "ScrVal", ImVec2(72.0f, bh), secSt, fontSemibold)) {
        std::string err;
        scriptValidationOk = ScriptEngine::Validate(sc.sourceCode, err);
        sc.lastError = scriptValidationOk ? "" : err;
        scriptValidationMsg = scriptValidationOk ? "Valid" : err;
        if (scriptValidationOk) Logger::Info("Script '" + sc.scriptName + "' validated OK", "Script");
        else Logger::Error("Script error: " + err, "Script");
    }

    ImGui::SameLine(0.0f, 4.0f);
    if (DrawSolidButton("Save .ws", "ScrSave", ImVec2(82.0f, bh), ActiveToggleBlueStyle(), fontSemibold, Icon::Save, 11.0f)) {
        std::string fn = sc.scriptName.empty() ? "script" : sc.scriptName;
        for (char& ch : fn) {
            if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '_' && ch != '-') ch = '_';
        }
        if (ToLowerCopy(fn).size() < 3 || ToLowerCopy(fn).substr(fn.size() - 3) != ".ws") fn += ".ws";
        ScriptEngine::SaveScriptFile("scripts/" + fn, sc.sourceCode);
        forceAssetRefresh = true;
    }

    ImGui::SameLine(0.0f, 8.0f);
    if (scriptValidationOk && sc.lastError.empty()) {
        ImGui::TextColored(kSageTint, "Valid");
    } else {
        const std::string& msg = !sc.lastError.empty() ? sc.lastError : scriptValidationMsg;
        ImGui::TextColored(kErrCrimson, "ERR: %s", msg.c_str());
    }

    ImGui::Separator();

    if (fontMono) ImGui::PushFont(fontMono);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, kInputBg);
    ImGui::PushStyleColor(ImGuiCol_Border, kInputBorder);
    const ImVec2 editorSz(ImGui::GetContentRegionAvail().x, std::max(60.0f, ImGui::GetContentRegionAvail().y));
    if (ImGui::InputTextMultiline("##ScriptCode", scriptCodeBuf.data(), scriptCodeBuf.size(), editorSz,
                                  ImGuiInputTextFlags_AllowTabInput)) {
        sc.sourceCode = scriptCodeBuf.data();
        scriptEditorSyncedSource = sc.sourceCode;
        std::string err;
        scriptValidationOk = ScriptEngine::Validate(sc.sourceCode, err);
        scriptValidationMsg = scriptValidationOk ? "Valid" : err;
    }
    ImGui::PopStyleColor(2);
    if (fontMono) ImGui::PopFont();

    ImGui::End();
}

void EditorUI::DrawProfilerPanel(const RenderStats& renderStats,
                                 const ProfilerMetrics& profiler,
                                 EditorMode mode) {
    if (!showProfiler) return;
    if (!ImGui::Begin("Profiler", &showProfiler, ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        return;
    }

    float sumMs = 0.0f, maxMs = 0.0f;
    for (int i = 0; i < frameTimeCount; ++i) {
        const float v = frameTimeHistory[static_cast<size_t>(i)];
        sumMs += v;
        if (v > maxMs) maxMs = v;
    }
    const float avgMs = (frameTimeCount > 0) ? (sumMs / static_cast<float>(frameTimeCount)) : 0.0f;

    const ImGuiTableFlags splitFlags = ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp;
    if (ImGui::BeginTable("##ProfSplit", 2, splitFlags, ImVec2(0.0f, 0.0f))) {
        ImGui::TableSetupColumn("Graph", ImGuiTableColumnFlags_WidthStretch, 0.42f);
        ImGui::TableSetupColumn("Cards", ImGuiTableColumnFlags_WidthStretch, 0.58f);
        ImGui::TableNextRow();

        ImGui::TableSetColumnIndex(0);
        if (fontMono) ImGui::PushFont(fontMono);
        char ov[96];
        std::snprintf(ov, sizeof(ov), "%.1f ms  (avg %.1f / max %.1f)", lastFrameMs, avgMs, maxMs);
        const float scaleMax = std::max(33.3f, maxMs * 1.25f);
        const ImVec2 plotSz(std::max(100.0f, ImGui::GetContentRegionAvail().x),
                            std::max(64.0f, ImGui::GetContentRegionAvail().y));

        ImGui::PushStyleColor(ImGuiCol_FrameBg, kInputBg);
        ImGui::PushStyleColor(ImGuiCol_Border, kInputBorder);
        ImGui::PushStyleColor(ImGuiCol_PlotLines, kPlotSteel);
        ImGui::PushStyleColor(ImGuiCol_PlotLinesHovered, ImVec4(0.600f, 0.765f, 0.910f, 1.00f));
        ImGui::PlotLines("##FrameGraph", frameTimeHistory.data(), kFrameHistorySize, frameTimeIndex,
                         ov, 0.0f, scaleMax, plotSz);
        ImGui::PopStyleColor(4);
        if (fontMono) ImGui::PopFont();

        ImGui::TableSetColumnIndex(1);
        if (ImGui::BeginTable("##ProfCards", 4, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_PadOuterX)) {
            auto drawCard = [&](const char* label, const char* value, const ImVec4& valCol) {
                ImGui::TableNextColumn();
                ImGui::PushStyleColor(ImGuiCol_ChildBg, kCardBg);
                ImGui::PushStyleColor(ImGuiCol_Border, kCardBorder);
                ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.0f);
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f, 4.0f));
                const float cardH = 44.0f;
                if (ImGui::BeginChild(label, ImVec2(0.0f, cardH), ImGuiChildFlags_Borders,
                                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
                    ImGui::SetWindowFontScale(0.78f);
                    ImGui::TextDisabled("%s", label);
                    ImGui::SetWindowFontScale(0.88f);
                    if (fontMono) ImGui::PushFont(fontMono);
                    ImGui::TextColored(valCol, "%s", value);
                    if (fontMono) ImGui::PopFont();
                    ImGui::SetWindowFontScale(1.0f);
                }
                ImGui::EndChild();
                ImGui::PopStyleVar(2);
                ImGui::PopStyleColor(2);
            };

            const float showFps = (profiler.fps > 0.0f) ? profiler.fps : fpsSmoothed;
            ImVec4 fpsCol = kFpsNeutralTxt;
            if (showFps > 0.0f && showFps < 30.0f) fpsCol = kWarnAmber;
            char vb[48];

            ImGui::TableNextRow();
            std::snprintf(vb, sizeof(vb), "%.0f (%s)", showFps,
                          mode == EditorMode::Play ? "PLAY" : (mode == EditorMode::Paused ? "PAUS" : "EDIT"));
            drawCard("FPS", vb, fpsCol);

            std::snprintf(vb, sizeof(vb), "%.1f/%.1f/%.1f", profiler.physicsMs, profiler.renderMs, profiler.scriptMs);
            drawCard("P / R / S ms", vb, kTextPrimary);

            std::snprintf(vb, sizeof(vb), "%d DC / %d B", renderStats.drawCalls, renderStats.textureBatches);
            drawCard("Draw / Batch", vb, kTextPrimary);

            std::snprintf(vb, sizeof(vb), "%zu / %d", profiler.entityCount, renderStats.tileQuads);
            drawCard("Obj / Tiles", vb, kTextPrimary);

            ImGui::TableNextRow();
            std::snprintf(vb, sizeof(vb), "%zu", profiler.particleCount);
            drawCard("Particles", vb, kTextPrimary);

            std::snprintf(vb, sizeof(vb), "%d", renderStats.lightCount);
            drawCard("Lights 2D", vb, kGoldBadge);

            std::snprintf(vb, sizeof(vb), "%d / %d", profiler.activeAudioVoices, profiler.loadedAudioClips);
            drawCard("Audio V/C", vb, kTextPrimary);

            std::snprintf(vb, sizeof(vb), "%d active", profiler.scriptCount);
            drawCard("Scripts", vb, kPrefabSteel);

            ImGui::EndTable();
        }
        ImGui::EndTable();
    }

    ImGui::End();
}

void EditorUI::ApplyAccentColors(ThemeAccent accent) {
    appliedAccent = accent;
    GetThemeAccentPalette(accent, accentColor, accentHover, accentDark, accentBorder, accentBright);

    ImVec4* c = ImGui::GetStyle().Colors;
    c[ImGuiCol_CheckMark]                 = accentBorder;
    c[ImGuiCol_SliderGrabActive]          = accentBorder;
    c[ImGuiCol_HeaderActive]              = ImVec4(accentColor.x, accentColor.y, accentColor.z, 0.65f);
    c[ImGuiCol_SeparatorActive]           = accentBright;
    c[ImGuiCol_Tab]                       = ImVec4(0.169f, 0.184f, 0.216f, 1.00f); // #2B2F37
    c[ImGuiCol_TabHovered]                = ImVec4(0.271f, 0.294f, 0.345f, 1.00f); // #454B58
    c[ImGuiCol_TabActive]                 = kCardBg;                               // #3C414B
    c[ImGuiCol_TabUnfocused]              = ImVec4(0.157f, 0.173f, 0.204f, 1.00f); // #282C34
    c[ImGuiCol_TabUnfocusedActive]        = kBarBg;                                // #383C46
    c[ImGuiCol_TabSelectedOverline]       = accentBright;                          // #6495C4 default Steel Blue
    c[ImGuiCol_TabDimmedSelectedOverline] = ImVec4(accentBright.x, accentBright.y, accentBright.z, 0.60f);
    c[ImGuiCol_DockingPreview]            = ImVec4(accentColor.x, accentColor.y, accentColor.z, 0.60f);
    c[ImGuiCol_PlotLines]                 = kPlotSteel;
    c[ImGuiCol_PlotLinesHovered]          = ImVec4(0.600f, 0.765f, 0.910f, 1.00f);
    c[ImGuiCol_TextSelectedBg]            = ImVec4(accentColor.x, accentColor.y, accentColor.z, 0.45f);
    c[ImGuiCol_NavHighlight]              = accentBorder;
}

void EditorUI::SetupUIStyle(ThemeAccent accent) {
    ImGuiStyle& style = ImGui::GetStyle();
    ImVec4* c = style.Colors;

    // Razor-sharp 0px architectural geometry (Unity Pro / Blender 4.x / Photoshop Studio Gray)
    style.WindowRounding    = 0.0f;
    style.ChildRounding     = 0.0f;
    style.FrameRounding     = 0.0f;
    style.PopupRounding     = 0.0f;
    style.ScrollbarRounding = 0.0f;
    style.GrabRounding      = 0.0f;
    style.TabRounding       = 0.0f;

    style.WindowPadding     = ImVec2(12.0f, 10.0f);
    style.FramePadding      = ImVec2(10.0f, 5.0f);
    style.ItemSpacing       = ImVec2(8.0f, 7.0f);
    style.ScrollbarSize     = 11.0f;
    style.WindowBorderSize  = 1.0f;
    style.ChildBorderSize   = 1.0f;
    style.FrameBorderSize   = 1.0f; // Crisp 1px architectural border on every square button & input
    style.TabBorderSize     = 1.0f;
    style.TabBarBorderSize  = 1.0f;
    style.DisabledAlpha     = 0.52f;

    c[ImGuiCol_Text]                   = kTextPrimary;                              // #F2F4F8
    c[ImGuiCol_TextDisabled]           = kTextSecondary;                            // #B5BCC9
    c[ImGuiCol_WindowBg]               = kPanelBg;                                  // #2F333B
    c[ImGuiCol_ChildBg]                = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    c[ImGuiCol_PopupBg]                = kCardBg;                                   // #3C414B
    c[ImGuiCol_Border]                 = kHairline;                                 // #525866
    c[ImGuiCol_BorderShadow]           = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    c[ImGuiCol_FrameBg]                = kInputBg;                                  // #252930
    c[ImGuiCol_FrameBgHovered]         = ImVec4(0.173f, 0.188f, 0.224f, 1.00f);     // #2C3039
    c[ImGuiCol_FrameBgActive]          = ImVec4(0.125f, 0.141f, 0.169f, 1.00f);     // #20242B
    c[ImGuiCol_TitleBg]                = ImVec4(0.196f, 0.212f, 0.247f, 1.00f);     // #32363F
    c[ImGuiCol_TitleBgActive]          = kBarBg;                                    // #383C46
    c[ImGuiCol_TitleBgCollapsed]       = ImVec4(0.196f, 0.212f, 0.247f, 1.00f);
    c[ImGuiCol_MenuBarBg]              = kPanelBg;                                  // #2F333B
    c[ImGuiCol_ScrollbarBg]            = kInputBg;                                  // #252930
    c[ImGuiCol_ScrollbarGrab]          = ImVec4(0.353f, 0.380f, 0.439f, 1.00f);     // #5A6170
    c[ImGuiCol_ScrollbarGrabHovered]   = ImVec4(0.435f, 0.467f, 0.541f, 1.00f);     // #6F778A
    c[ImGuiCol_ScrollbarGrabActive]    = ImVec4(0.494f, 0.529f, 0.612f, 1.00f);     // #7E879C
    c[ImGuiCol_SliderGrab]             = ImVec4(0.560f, 0.600f, 0.680f, 1.00f);
    c[ImGuiCol_Button]                 = kBtnSecBg;                                 // #474D5A
    c[ImGuiCol_ButtonHovered]          = kBtnSecHover;                              // #555C6B
    c[ImGuiCol_ButtonActive]           = kBtnSecActive;                             // #3E434F
    c[ImGuiCol_Header]                 = kCardBg;                                   // #3C414B
    c[ImGuiCol_HeaderHovered]          = ImVec4(0.227f, 0.247f, 0.290f, 1.00f);     // #3A3F4A
    c[ImGuiCol_Separator]              = kHairline;                                 // #525866
    c[ImGuiCol_SeparatorHovered]       = kCardBorder;                               // #5B6272
    c[ImGuiCol_ResizeGrip]             = ImVec4(0.55f, 0.59f, 0.68f, 0.35f);
    c[ImGuiCol_ResizeGripHovered]      = ImVec4(0.68f, 0.73f, 0.84f, 0.65f);
    c[ImGuiCol_ResizeGripActive]       = ImVec4(0.80f, 0.85f, 0.94f, 0.85f);
    c[ImGuiCol_TableHeaderBg]          = kCardBg;
    c[ImGuiCol_TableBorderStrong]      = kHairline;
    c[ImGuiCol_TableBorderLight]       = ImVec4(0.322f, 0.345f, 0.400f, 0.55f);
    c[ImGuiCol_TableRowBg]             = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    c[ImGuiCol_TableRowBgAlt]          = ImVec4(1.00f, 1.00f, 1.00f, 0.035f);
    c[ImGuiCol_PlotHistogram]          = ImVec4(0.740f, 0.620f, 0.400f, 1.00f);
    c[ImGuiCol_PlotHistogramHovered]   = ImVec4(0.820f, 0.695f, 0.460f, 1.00f);
    c[ImGuiCol_DragDropTarget]         = kGoldBadge;
    c[ImGuiCol_NavWindowingHighlight]  = ImVec4(1.00f, 1.00f, 1.00f, 0.75f);
    c[ImGuiCol_NavWindowingDimBg]      = ImVec4(0.10f, 0.11f, 0.14f, 0.40f);
    c[ImGuiCol_ModalWindowDimBg]       = ImVec4(0.08f, 0.09f, 0.12f, 0.58f);

    ApplyAccentColors(accent);
}
