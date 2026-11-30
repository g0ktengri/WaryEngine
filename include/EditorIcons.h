#ifndef EDITOR_ICONS_H
#define EDITOR_ICONS_H

#include "imgui.h"
#include <cmath>

namespace EditorIcons {

enum class Icon {
    None,
    Play,
    Pause,
    Step,
    Stop,
    Select,
    Move,
    Rotate,
    Scale,
    Rect,
    TilePaint,
    EyeOpen,
    EyeClosed,
    LockClosed,
    LockOpen,
    Prefab,
    Light,
    Camera,
    Audio,
    AudioMuted,
    Anim,
    Script,
    Particle,
    Tilemap,
    Physics,
    Sprite,
    UI,
    Gameplay,
    Transform,
    Folder,
    Scene,
    Gear,
    Plus,
    Trash,
    Undo,
    Redo,
    World,
    Local,
    Snap,
    Grid,
    Collider,
    Search,
    Layout,
    Export,
    ChevronRight,
    ChevronDown,
    Save,
    Tools,
    Refresh,
    Focus,
    Duplicate,
    Pin,
    Reset,
    Close,
    Split,
    All,
    Clear,
    Run,
    Stats,
    Maximize
};

inline void DrawIcon(ImDrawList* dl, Icon icon, ImVec2 center, float size, ImU32 color) {
    if (!dl || icon == Icon::None || size <= 1.0f) {
        return;
    }
    const float r = std::floor(size * 0.5f);
    const float cx = std::floor(center.x) + 0.5f;
    const float cy = std::floor(center.y) + 0.5f;
    const float t = (size >= 15.0f) ? 1.5f : 1.35f;

    auto snap = [](float v) -> float { return std::floor(v) + 0.5f; };
    auto sp = [&](float dx, float dy) -> ImVec2 { return ImVec2(snap(cx + dx), snap(cy + dy)); };

    switch (icon) {
        case Icon::None:
            break;

        case Icon::Play: {
            ImVec2 a(cx - r * 0.45f, cy - r * 0.72f);
            ImVec2 b(cx + r * 0.72f, cy);
            ImVec2 c(cx - r * 0.45f, cy + r * 0.72f);
            dl->AddTriangleFilled(a, b, c, color);
            break;
        }
        case Icon::Pause: {
            float w = std::max(2.0f, std::floor(r * 0.36f));
            float h = std::floor(r * 0.70f);
            dl->AddRectFilled(ImVec2(std::floor(cx - r * 0.60f), std::floor(cy - h)),
                              ImVec2(std::floor(cx - r * 0.60f) + w, std::floor(cy + h + 1.0f)), color, 0.0f);
            dl->AddRectFilled(ImVec2(std::floor(cx + r * 0.60f) - w + 1.0f, std::floor(cy - h)),
                              ImVec2(std::floor(cx + r * 0.60f) + 1.0f, std::floor(cy + h + 1.0f)), color, 0.0f);
            break;
        }
        case Icon::Step: {
            ImVec2 a(cx - r * 0.66f, cy - r * 0.64f);
            ImVec2 b(cx + r * 0.24f, cy);
            ImVec2 c(cx - r * 0.66f, cy + r * 0.64f);
            dl->AddTriangleFilled(a, b, c, color);
            dl->AddRectFilled(ImVec2(std::floor(cx + r * 0.36f), std::floor(cy - r * 0.64f)),
                              ImVec2(std::floor(cx + r * 0.68f) + 1.0f, std::floor(cy + r * 0.64f) + 1.0f), color, 0.0f);
            break;
        }
        case Icon::Stop: {
            float h = std::floor(r * 0.58f);
            dl->AddRectFilled(ImVec2(std::floor(cx - h), std::floor(cy - h)),
                              ImVec2(std::floor(cx + h) + 1.0f, std::floor(cy + h) + 1.0f), color, 0.0f);
            break;
        }
        case Icon::Select: {
            ImVec2 pts[4] = {
                ImVec2(cx - r * 0.44f, cy - r * 0.72f),
                ImVec2(cx - r * 0.44f, cy + r * 0.58f),
                ImVec2(cx - r * 0.04f, cy + r * 0.22f),
                ImVec2(cx + r * 0.56f, cy + r * 0.18f)
            };
            dl->AddConvexPolyFilled(pts, 4, color);
            dl->AddLine(ImVec2(cx - r * 0.04f, cy + r * 0.18f), ImVec2(cx + r * 0.30f, cy + r * 0.74f), color, t * 1.1f);
            break;
        }
        case Icon::Move: {
            float arm = std::floor(r * 0.74f);
            float ah = std::max(2.2f, r * 0.30f);
            dl->AddLine(ImVec2(cx - arm, cy), ImVec2(cx + arm, cy), color, t);
            dl->AddLine(ImVec2(cx, cy - arm), ImVec2(cx, cy + arm), color, t);
            dl->AddTriangleFilled(ImVec2(cx + arm + 1.2f, cy), ImVec2(cx + arm - ah, cy - ah * 0.85f), ImVec2(cx + arm - ah, cy + ah * 0.85f), color);
            dl->AddTriangleFilled(ImVec2(cx - arm - 1.2f, cy), ImVec2(cx - arm + ah, cy - ah * 0.85f), ImVec2(cx - arm + ah, cy + ah * 0.85f), color);
            dl->AddTriangleFilled(ImVec2(cx, cy - arm - 1.2f), ImVec2(cx - ah * 0.85f, cy - arm + ah), ImVec2(cx + ah * 0.85f, cy - arm + ah), color);
            dl->AddTriangleFilled(ImVec2(cx, cy + arm + 1.2f), ImVec2(cx - ah * 0.85f, cy + arm - ah), ImVec2(cx + ah * 0.85f, cy + arm - ah), color);
            break;
        }
        case Icon::Rotate: {
            float rad = r * 0.64f;
            dl->PathArcTo(ImVec2(cx, cy), rad, -0.55f, 4.35f, 18);
            dl->PathStroke(color, ImDrawFlags_None, t);
            float ax = cx + std::cos(-0.55f) * rad;
            float ay = cy + std::sin(-0.55f) * rad;
            dl->AddTriangleFilled(
                ImVec2(ax + r * 0.16f, ay - r * 0.18f),
                ImVec2(ax - r * 0.32f, ay - r * 0.22f),
                ImVec2(ax + r * 0.10f, ay + r * 0.28f),
                color);
            break;
        }
        case Icon::Scale: {
            float h = std::floor(r * 0.66f);
            dl->AddRect(ImVec2(cx - h, cy - h), ImVec2(cx + h, cy + h), color, 0.0f, 0, t * 0.9f);
            dl->AddRectFilled(ImVec2(cx + h - r * 0.42f, cy - h), ImVec2(cx + h + 0.5f, cy - h + r * 0.42f), color, 0.0f);
            dl->AddLine(ImVec2(cx - h * 0.48f, cy + h * 0.48f), ImVec2(cx + h * 0.58f, cy - h * 0.58f), color, t);
            break;
        }
        case Icon::Rect: {
            float h = std::floor(r * 0.58f);
            float csz = std::max(1.5f, std::floor(r * 0.26f));
            dl->AddRect(ImVec2(cx - h, cy - h), ImVec2(cx + h, cy + h), color, 0.0f, 0, t * 0.9f);
            dl->AddRectFilled(ImVec2(cx - h - csz, cy - h - csz), ImVec2(cx - h + csz, cy - h + csz), color, 0.0f);
            dl->AddRectFilled(ImVec2(cx + h - csz, cy - h - csz), ImVec2(cx + h + csz, cy - h + csz), color, 0.0f);
            dl->AddRectFilled(ImVec2(cx - h - csz, cy + h - csz), ImVec2(cx - h + csz, cy + h + csz), color, 0.0f);
            dl->AddRectFilled(ImVec2(cx + h - csz, cy + h - csz), ImVec2(cx + h + csz, cy + h + csz), color, 0.0f);
            break;
        }
        case Icon::TilePaint: {
            dl->AddLine(ImVec2(cx + r * 0.65f, cy - r * 0.65f), ImVec2(cx - r * 0.05f, cy + r * 0.05f), color, t * 1.35f);
            ImVec2 tip[4] = {
                ImVec2(cx - r * 0.02f, cy - r * 0.10f),
                ImVec2(cx + r * 0.14f, cy + r * 0.06f),
                ImVec2(cx - r * 0.36f, cy + r * 0.56f),
                ImVec2(cx - r * 0.68f, cy + r * 0.66f)
            };
            dl->AddConvexPolyFilled(tip, 4, color);
            break;
        }
        case Icon::EyeOpen: {
            float rx = r * 0.80f;
            float ry = r * 0.46f;
            dl->AddBezierCubic(ImVec2(cx - rx, cy), ImVec2(cx - rx * 0.45f, cy - ry * 1.35f),
                               ImVec2(cx + rx * 0.45f, cy - ry * 1.35f), ImVec2(cx + rx, cy), color, t * 0.95f);
            dl->AddBezierCubic(ImVec2(cx - rx, cy), ImVec2(cx - rx * 0.45f, cy + ry * 1.35f),
                               ImVec2(cx + rx * 0.45f, cy + ry * 1.35f), ImVec2(cx + rx, cy), color, t * 0.95f);
            dl->AddCircleFilled(ImVec2(cx, cy), r * 0.28f, color, 12);
            break;
        }
        case Icon::EyeClosed: {
            float rx = r * 0.74f;
            dl->AddBezierCubic(ImVec2(cx - rx, cy), ImVec2(cx - rx * 0.4f, cy + r * 0.42f),
                               ImVec2(cx + rx * 0.4f, cy + r * 0.42f), ImVec2(cx + rx, cy), color, t * 0.95f);
            dl->AddLine(ImVec2(cx - r * 0.62f, cy + r * 0.56f), ImVec2(cx + r * 0.62f, cy - r * 0.56f), color, t);
            break;
        }
        case Icon::LockClosed: {
            dl->AddRectFilled(sp(-r * 0.56f, -r * 0.05f), sp(r * 0.56f, r * 0.70f), color, 0.0f);
            dl->PathArcTo(ImVec2(cx, cy - r * 0.08f), r * 0.34f, 3.14159f, 6.28318f, 12);
            dl->PathStroke(color, ImDrawFlags_None, t);
            break;
        }
        case Icon::LockOpen: {
            dl->AddRect(sp(-r * 0.54f, -r * 0.05f), sp(r * 0.54f, r * 0.68f), color, 0.0f, 0, t * 0.95f);
            dl->PathArcTo(ImVec2(cx + r * 0.14f, cy - r * 0.18f), r * 0.32f, 3.3f, 6.1f, 12);
            dl->PathStroke(color, ImDrawFlags_None, t * 0.95f);
            break;
        }
        case Icon::Prefab: {
            ImVec2 top(cx, cy - r * 0.76f);
            ImVec2 right(cx + r * 0.68f, cy - r * 0.28f);
            ImVec2 botR(cx + r * 0.68f, cy + r * 0.34f);
            ImVec2 bot(cx, cy + r * 0.76f);
            ImVec2 botL(cx - r * 0.68f, cy + r * 0.34f);
            ImVec2 left(cx - r * 0.68f, cy - r * 0.28f);
            ImVec2 poly[6] = {top, right, botR, bot, botL, left};
            dl->AddPolyline(poly, 6, color, ImDrawFlags_Closed, t * 0.95f);
            dl->AddLine(left, ImVec2(cx, cy), color, t * 0.85f);
            dl->AddLine(right, ImVec2(cx, cy), color, t * 0.85f);
            dl->AddLine(ImVec2(cx, cy), bot, color, t * 0.85f);
            break;
        }
        case Icon::Light: {
            dl->AddCircleFilled(ImVec2(cx, cy), r * 0.34f, color, 14);
            for (int i = 0; i < 8; ++i) {
                float ang = static_cast<float>(i) * 0.78539816f;
                float c = std::cos(ang);
                float s = std::sin(ang);
                dl->AddLine(ImVec2(cx + c * r * 0.52f, cy + s * r * 0.52f),
                            ImVec2(cx + c * r * 0.84f, cy + s * r * 0.84f), color, t * 0.9f);
            }
            break;
        }
        case Icon::Camera: {
            dl->AddRectFilled(sp(-r * 0.74f, -r * 0.44f), sp(r * 0.24f, r * 0.44f), color, 0.0f);
            ImVec2 lens[4] = {
                ImVec2(cx + r * 0.24f, cy - r * 0.18f),
                ImVec2(cx + r * 0.78f, cy - r * 0.46f),
                ImVec2(cx + r * 0.78f, cy + r * 0.46f),
                ImVec2(cx + r * 0.24f, cy + r * 0.18f)
            };
            dl->AddConvexPolyFilled(lens, 4, color);
            break;
        }
        case Icon::Audio: {
            ImVec2 cone[4] = {
                ImVec2(cx - r * 0.74f, cy - r * 0.26f),
                ImVec2(cx - r * 0.30f, cy - r * 0.26f),
                ImVec2(cx + r * 0.12f, cy - r * 0.62f),
                ImVec2(cx + r * 0.12f, cy + r * 0.62f)
            };
            dl->AddConvexPolyFilled(cone, 4, color);
            dl->AddRectFilled(sp(-r * 0.74f, -r * 0.26f), sp(-r * 0.26f, r * 0.26f), color, 0.0f);
            dl->AddTriangleFilled(ImVec2(cx - r * 0.30f, cy + r * 0.26f),
                                  ImVec2(cx + r * 0.12f, cy + r * 0.62f),
                                  ImVec2(cx + r * 0.12f, cy - r * 0.26f), color);
            dl->PathArcTo(ImVec2(cx + r * 0.16f, cy), r * 0.35f, -0.85f, 0.85f, 10);
            dl->PathStroke(color, ImDrawFlags_None, t * 0.9f);
            dl->PathArcTo(ImVec2(cx + r * 0.16f, cy), r * 0.62f, -0.85f, 0.85f, 10);
            dl->PathStroke(color, ImDrawFlags_None, t * 0.9f);
            break;
        }
        case Icon::AudioMuted: {
            dl->AddRectFilled(sp(-r * 0.74f, -r * 0.26f), sp(-r * 0.28f, r * 0.26f), color, 0.0f);
            dl->AddTriangleFilled(ImVec2(cx - r * 0.34f, cy),
                                  ImVec2(cx + r * 0.10f, cy - r * 0.56f),
                                  ImVec2(cx + r * 0.10f, cy + r * 0.56f), color);
            dl->AddLine(ImVec2(cx + r * 0.28f, cy - r * 0.34f), ImVec2(cx + r * 0.76f, cy + r * 0.34f), color, t);
            dl->AddLine(ImVec2(cx + r * 0.76f, cy - r * 0.34f), ImVec2(cx + r * 0.28f, cy + r * 0.34f), color, t);
            break;
        }
        case Icon::Anim: {
            ImVec2 d[4] = {
                ImVec2(cx, cy - r * 0.64f),
                ImVec2(cx + r * 0.64f, cy),
                ImVec2(cx, cy + r * 0.64f),
                ImVec2(cx - r * 0.64f, cy)
            };
            dl->AddConvexPolyFilled(d, 4, color);
            break;
        }
        case Icon::Script: {
            dl->AddLine(ImVec2(cx - r * 0.34f, cy - r * 0.46f), ImVec2(cx - r * 0.76f, cy), color, t);
            dl->AddLine(ImVec2(cx - r * 0.76f, cy), ImVec2(cx - r * 0.34f, cy + r * 0.46f), color, t);
            dl->AddLine(ImVec2(cx + r * 0.34f, cy - r * 0.46f), ImVec2(cx + r * 0.76f, cy), color, t);
            dl->AddLine(ImVec2(cx + r * 0.76f, cy), ImVec2(cx + r * 0.34f, cy + r * 0.46f), color, t);
            dl->AddLine(ImVec2(cx + r * 0.14f, cy - r * 0.58f), ImVec2(cx - r * 0.14f, cy + r * 0.58f), color, t * 0.9f);
            break;
        }
        case Icon::Particle: {
            ImVec2 v1[4] = {ImVec2(cx, cy - r * 0.78f), ImVec2(cx + r * 0.20f, cy), ImVec2(cx, cy + r * 0.78f), ImVec2(cx - r * 0.20f, cy)};
            ImVec2 v2[4] = {ImVec2(cx - r * 0.78f, cy), ImVec2(cx, cy - r * 0.20f), ImVec2(cx + r * 0.78f, cy), ImVec2(cx, cy + r * 0.20f)};
            dl->AddConvexPolyFilled(v1, 4, color);
            dl->AddConvexPolyFilled(v2, 4, color);
            dl->AddCircleFilled(ImVec2(cx + r * 0.56f, cy - r * 0.56f), r * 0.15f, color, 8);
            dl->AddCircleFilled(ImVec2(cx - r * 0.56f, cy + r * 0.56f), r * 0.12f, color, 8);
            break;
        }
        case Icon::Tilemap:
        case Icon::Grid: {
            float h = std::floor(r * 0.70f);
            float step = (h * 2.0f) / 3.0f;
            dl->AddRect(ImVec2(cx - h, cy - h), ImVec2(cx + h, cy + h), color, 0.0f, 0, t * 0.9f);
            dl->AddLine(ImVec2(snap(cx - h + step), cy - h), ImVec2(snap(cx - h + step), cy + h), color, t * 0.8f);
            dl->AddLine(ImVec2(snap(cx + h - step), cy - h), ImVec2(snap(cx + h - step), cy + h), color, t * 0.8f);
            dl->AddLine(ImVec2(cx - h, snap(cy - h + step)), ImVec2(cx + h, snap(cy - h + step)), color, t * 0.8f);
            dl->AddLine(ImVec2(cx - h, snap(cy + h - step)), ImVec2(cx + h, snap(cy + h - step)), color, t * 0.8f);
            break;
        }
        case Icon::Physics:
        case Icon::Collider: {
            float h = std::floor(r * 0.66f);
            dl->AddRect(ImVec2(cx - h, cy - h), ImVec2(cx + h, cy + h), color, 0.0f, 0, t);
            dl->AddCircle(ImVec2(cx, cy), r * 0.34f, color, 14, t * 0.9f);
            break;
        }
        case Icon::Sprite: {
            float h = std::floor(r * 0.68f);
            dl->AddRect(ImVec2(cx - h, cy - h), ImVec2(cx + h, cy + h), color, 0.0f, 0, t * 0.9f);
            dl->AddTriangleFilled(ImVec2(cx - h * 0.72f, cy + h * 0.68f),
                                  ImVec2(cx - h * 0.10f, cy - h * 0.05f),
                                  ImVec2(cx + h * 0.58f, cy + h * 0.68f), color);
            dl->AddCircleFilled(ImVec2(cx + h * 0.36f, cy - h * 0.30f), r * 0.16f, color, 10);
            break;
        }
        case Icon::UI: {
            float h = std::floor(r * 0.68f);
            float hh = std::floor(r * 0.56f);
            dl->AddRect(ImVec2(cx - h, cy - hh), ImVec2(cx + h, cy + hh), color, 0.0f, 0, t * 0.9f);
            dl->AddRectFilled(ImVec2(cx - h + 2.0f, cy - hh + 2.0f), ImVec2(cx + h - 2.0f, cy - hh * 0.2f), color, 0.0f);
            break;
        }
        case Icon::Gameplay: {
            ImVec2 star[10];
            for (int i = 0; i < 10; ++i) {
                float rad = (i % 2 == 0) ? r * 0.76f : r * 0.34f;
                float ang = -1.5707963f + static_cast<float>(i) * 0.6283185f;
                star[i] = ImVec2(cx + std::cos(ang) * rad, cy + std::sin(ang) * rad);
            }
            dl->AddPolyline(star, 10, color, ImDrawFlags_Closed, t * 0.95f);
            break;
        }
        case Icon::Transform: {
            float arm = std::floor(r * 0.66f);
            dl->AddLine(ImVec2(cx - arm * 0.5f, cy + arm * 0.5f), ImVec2(cx + arm * 0.75f, cy + arm * 0.5f), color, t);
            dl->AddLine(ImVec2(cx - arm * 0.5f, cy + arm * 0.5f), ImVec2(cx - arm * 0.5f, cy - arm * 0.75f), color, t);
            dl->AddCircleFilled(ImVec2(cx - arm * 0.5f, cy + arm * 0.5f), r * 0.18f, color, 8);
            break;
        }
        case Icon::Folder: {
            dl->AddRectFilled(sp(-r * 0.74f, -r * 0.58f), sp(-r * 0.08f, -r * 0.24f), color, 0.0f);
            dl->AddRectFilled(sp(-r * 0.74f, -r * 0.32f), sp(r * 0.74f, r * 0.60f), color, 0.0f);
            break;
        }
        case Icon::Scene: {
            ImVec2 d1[4] = {ImVec2(cx, cy - r * 0.70f), ImVec2(cx + r * 0.74f, cy - r * 0.18f), ImVec2(cx, cy + r * 0.28f), ImVec2(cx - r * 0.74f, cy - r * 0.18f)};
            dl->AddPolyline(d1, 4, color, ImDrawFlags_Closed, t * 0.95f);
            dl->AddLine(ImVec2(cx - r * 0.68f, cy + r * 0.22f), ImVec2(cx, cy + r * 0.68f), color, t * 0.95f);
            dl->AddLine(ImVec2(cx, cy + r * 0.68f), ImVec2(cx + r * 0.68f, cy + r * 0.22f), color, t * 0.95f);
            break;
        }
        case Icon::Gear: {
            dl->AddCircle(ImVec2(cx, cy), r * 0.44f, color, 16, t * 1.15f);
            dl->AddCircleFilled(ImVec2(cx, cy), r * 0.16f, color, 10);
            for (int i = 0; i < 8; ++i) {
                float ang = static_cast<float>(i) * 0.78539816f;
                float c = std::cos(ang);
                float s = std::sin(ang);
                dl->AddLine(ImVec2(cx + c * r * 0.52f, cy + s * r * 0.52f),
                            ImVec2(cx + c * r * 0.80f, cy + s * r * 0.80f), color, t * 1.2f);
            }
            break;
        }
        case Icon::Plus: {
            float arm = std::floor(r * 0.66f);
            dl->AddLine(ImVec2(cx - arm, cy), ImVec2(cx + arm, cy), color, t * 1.15f);
            dl->AddLine(ImVec2(cx, cy - arm), ImVec2(cx, cy + arm), color, t * 1.15f);
            break;
        }
        case Icon::Trash: {
            dl->AddLine(sp(-r * 0.64f, -r * 0.46f), sp(r * 0.64f, -r * 0.46f), color, t);
            dl->AddLine(sp(-r * 0.26f, -r * 0.70f), sp(r * 0.26f, -r * 0.70f), color, t);
            dl->AddRect(sp(-r * 0.48f, -r * 0.42f), sp(r * 0.48f, r * 0.68f), color, 0.0f, 0, t * 0.95f);
            dl->AddLine(sp(-r * 0.16f, -r * 0.16f), sp(-r * 0.16f, r * 0.46f), color, t * 0.85f);
            dl->AddLine(sp(r * 0.16f, -r * 0.16f), sp(r * 0.16f, r * 0.46f), color, t * 0.85f);
            break;
        }
        case Icon::Undo: {
            dl->PathArcTo(ImVec2(cx + r * 0.08f, cy + r * 0.16f), r * 0.54f, -2.5f, 0.5f, 12);
            dl->PathStroke(color, ImDrawFlags_None, t);
            dl->AddTriangleFilled(ImVec2(cx - r * 0.66f, cy - r * 0.10f),
                                  ImVec2(cx - r * 0.18f, cy - r * 0.46f),
                                  ImVec2(cx - r * 0.24f, cy + r * 0.12f), color);
            break;
        }
        case Icon::Redo: {
            dl->PathArcTo(ImVec2(cx - r * 0.08f, cy + r * 0.16f), r * 0.54f, -0.64f, 2.5f, 12);
            dl->PathStroke(color, ImDrawFlags_None, t);
            dl->AddTriangleFilled(ImVec2(cx + r * 0.66f, cy - r * 0.10f),
                                  ImVec2(cx + r * 0.18f, cy - r * 0.46f),
                                  ImVec2(cx + r * 0.24f, cy + r * 0.12f), color);
            break;
        }
        case Icon::World: {
            float rad = r * 0.68f;
            dl->AddCircle(ImVec2(cx, cy), rad, color, 16, t * 0.9f);
            dl->AddLine(ImVec2(cx - rad, cy), ImVec2(cx + rad, cy), color, t * 0.8f);
            dl->AddLine(ImVec2(cx, cy - rad), ImVec2(cx, cy + rad), color, t * 0.8f);
            break;
        }
        case Icon::Local: {
            float h = r * 0.56f;
            ImVec2 pts[4] = {ImVec2(cx, cy - h), ImVec2(cx + h, cy), ImVec2(cx, cy + h), ImVec2(cx - h, cy)};
            dl->AddPolyline(pts, 4, color, ImDrawFlags_Closed, t * 0.95f);
            dl->AddCircleFilled(ImVec2(cx, cy), r * 0.16f, color, 8);
            break;
        }
        case Icon::Snap: {
            // Crisp U-magnet with sharp pole caps
            float leg = std::floor(r * 0.50f);
            dl->PathArcTo(ImVec2(cx, cy + r * 0.10f), leg, 0.0f, 3.14159f, 12);
            dl->PathStroke(color, ImDrawFlags_None, t * 1.15f);
            dl->AddLine(ImVec2(cx - leg, cy + r * 0.10f), ImVec2(cx - leg, cy - r * 0.62f), color, t * 1.15f);
            dl->AddLine(ImVec2(cx + leg, cy + r * 0.10f), ImVec2(cx + leg, cy - r * 0.62f), color, t * 1.15f);
            dl->AddLine(ImVec2(cx - leg - 1.5f, cy - r * 0.34f), ImVec2(cx - leg + 1.5f, cy - r * 0.34f), color, t);
            dl->AddLine(ImVec2(cx + leg - 1.5f, cy - r * 0.34f), ImVec2(cx + leg + 1.5f, cy - r * 0.34f), color, t);
            break;
        }
        case Icon::Search: {
            ImVec2 c2(cx - r * 0.16f, cy - r * 0.16f);
            dl->AddCircle(c2, r * 0.46f, color, 14, t);
            dl->AddLine(ImVec2(cx + r * 0.18f, cy + r * 0.18f), ImVec2(cx + r * 0.72f, cy + r * 0.72f), color, t * 1.2f);
            break;
        }
        case Icon::Layout: {
            float h = std::floor(r * 0.68f);
            dl->AddRect(ImVec2(cx - h, cy - h), ImVec2(cx + h, cy + h), color, 0.0f, 0, t * 0.9f);
            dl->AddLine(ImVec2(snap(cx - h * 0.25f), cy - h), ImVec2(snap(cx - h * 0.25f), cy + h), color, t * 0.85f);
            dl->AddLine(ImVec2(snap(cx - h * 0.25f), snap(cy + h * 0.18f)), ImVec2(cx + h, snap(cy + h * 0.18f)), color, t * 0.85f);
            break;
        }
        case Icon::Export: {
            // Clean open box with up-right export arrow
            float h = std::floor(r * 0.66f);
            dl->AddLine(ImVec2(cx - h, cy - h), ImVec2(cx - h, cy + h), color, t);
            dl->AddLine(ImVec2(cx - h, cy + h), ImVec2(cx + h, cy + h), color, t);
            dl->AddLine(ImVec2(cx + h, cy + h), ImVec2(cx + h, cy + 1.0f), color, t);
            dl->AddLine(ImVec2(cx - h, cy - h), ImVec2(cx - 1.0f, cy - h), color, t);
            dl->AddLine(ImVec2(cx - 1.0f, cy + 1.0f), ImVec2(cx + h, cy - h), color, t);
            dl->AddLine(ImVec2(cx + h, cy - h), ImVec2(cx + h * 0.22f, cy - h), color, t);
            dl->AddLine(ImVec2(cx + h, cy - h), ImVec2(cx + h, cy - h * 0.22f), color, t);
            break;
        }
        case Icon::ChevronRight: {
            dl->AddLine(ImVec2(cx - r * 0.26f, cy - r * 0.48f), ImVec2(cx + r * 0.34f, cy), color, t);
            dl->AddLine(ImVec2(cx + r * 0.34f, cy), ImVec2(cx - r * 0.26f, cy + r * 0.48f), color, t);
            break;
        }
        case Icon::ChevronDown: {
            dl->AddLine(ImVec2(cx - r * 0.48f, cy - r * 0.26f), ImVec2(cx, cy + r * 0.34f), color, t);
            dl->AddLine(ImVec2(cx, cy + r * 0.34f), ImVec2(cx + r * 0.48f, cy - r * 0.26f), color, t);
            break;
        }
        case Icon::Save: {
            // Crisp floppy disk silhouette with chamfered corner, label slot & bottom shutter
            float h = std::floor(r * 0.70f);
            float cut = std::max(2.0f, std::floor(h * 0.42f));
            ImVec2 poly[5] = {
                ImVec2(cx - h, cy - h),
                ImVec2(cx + h - cut, cy - h),
                ImVec2(cx + h, cy - h + cut),
                ImVec2(cx + h, cy + h),
                ImVec2(cx - h, cy + h)
            };
            dl->AddPolyline(poly, 5, color, ImDrawFlags_Closed, t * 0.95f);
            dl->AddRect(ImVec2(cx - h * 0.50f, cy - h), ImVec2(cx + h * 0.34f, cy - h * 0.22f), color, 0.0f, 0, t * 0.85f);
            dl->AddRect(ImVec2(cx - h * 0.52f, cy + h * 0.14f), ImVec2(cx + h * 0.52f, cy + h), color, 0.0f, 0, t * 0.85f);
            break;
        }
        case Icon::Tools: {
            // Clean 3 horizontal control sliders with sharp square knobs
            float h = std::floor(r * 0.72f);
            float y0 = snap(cy - r * 0.50f);
            float y1 = snap(cy);
            float y2 = snap(cy + r * 0.50f);
            dl->AddLine(ImVec2(cx - h, y0), ImVec2(cx + h, y0), color, t * 0.85f);
            dl->AddLine(ImVec2(cx - h, y1), ImVec2(cx + h, y1), color, t * 0.85f);
            dl->AddLine(ImVec2(cx - h, y2), ImVec2(cx + h, y2), color, t * 0.85f);
            float kw = std::max(2.0f, std::floor(r * 0.34f));
            dl->AddRectFilled(ImVec2(cx - h * 0.45f - kw * 0.5f, y0 - kw * 0.7f), ImVec2(cx - h * 0.45f + kw * 0.5f, y0 + kw * 0.7f), color, 0.0f);
            dl->AddRectFilled(ImVec2(cx + h * 0.35f - kw * 0.5f, y1 - kw * 0.7f), ImVec2(cx + h * 0.35f + kw * 0.5f, y1 + kw * 0.7f), color, 0.0f);
            dl->AddRectFilled(ImVec2(cx - h * 0.15f - kw * 0.5f, y2 - kw * 0.7f), ImVec2(cx - h * 0.15f + kw * 0.5f, y2 + kw * 0.7f), color, 0.0f);
            break;
        }
        case Icon::Refresh: {
            // Clean circular refresh arc with crisp top-right arrowhead
            float rad = r * 0.64f;
            dl->PathArcTo(ImVec2(cx, cy), rad, 0.35f, 5.45f, 18);
            dl->PathStroke(color, ImDrawFlags_None, t);
            float ax = cx + std::cos(5.45f) * rad;
            float ay = cy + std::sin(5.45f) * rad;
            dl->AddTriangleFilled(
                ImVec2(ax + r * 0.22f, ay + r * 0.26f),
                ImVec2(ax + r * 0.26f, ay - r * 0.30f),
                ImVec2(ax - r * 0.26f, ay + r * 0.12f),
                color);
            break;
        }
        case Icon::Focus: {
            // Crisp crosshair target circle + 4 cardinal ticks
            float rad = r * 0.48f;
            float out = std::floor(r * 0.82f);
            dl->AddCircle(ImVec2(cx, cy), rad, color, 16, t * 0.95f);
            dl->AddCircleFilled(ImVec2(cx, cy), std::max(1.2f, r * 0.16f), color, 8);
            dl->AddLine(ImVec2(cx - out, cy), ImVec2(cx - rad * 0.65f, cy), color, t * 0.95f);
            dl->AddLine(ImVec2(cx + rad * 0.65f, cy), ImVec2(cx + out, cy), color, t * 0.95f);
            dl->AddLine(ImVec2(cx, cy - out), ImVec2(cx, cy - rad * 0.65f), color, t * 0.95f);
            dl->AddLine(ImVec2(cx, cy + rad * 0.65f), ImVec2(cx, cy + out), color, t * 0.95f);
            break;
        }
        case Icon::Duplicate: {
            // Two overlapping crisp 0px squares
            float h = std::floor(r * 0.66f);
            float off = std::max(2.0f, std::floor(r * 0.38f));
            dl->AddRect(ImVec2(cx - h, cy - h), ImVec2(cx + h - off, cy + h - off), color, 0.0f, 0, t * 0.9f);
            dl->AddRect(ImVec2(cx - h + off, cy - h + off), ImVec2(cx + h, cy + h), color, 0.0f, 0, t * 0.95f);
            break;
        }
        case Icon::Pin: {
            // Clean architectural upright pushpin
            float h = std::floor(r * 0.72f);
            dl->AddLine(ImVec2(cx - h * 0.55f, cy - h), ImVec2(cx + h * 0.55f, cy - h), color, t * 1.1f);
            dl->AddLine(ImVec2(cx - h * 0.35f, cy - h), ImVec2(cx - h * 0.55f, cy + h * 0.12f), color, t * 0.95f);
            dl->AddLine(ImVec2(cx + h * 0.35f, cy - h), ImVec2(cx + h * 0.55f, cy + h * 0.12f), color, t * 0.95f);
            dl->AddLine(ImVec2(cx - h * 0.72f, cy + h * 0.14f), ImVec2(cx + h * 0.72f, cy + h * 0.14f), color, t * 1.1f);
            dl->AddLine(ImVec2(cx, cy + h * 0.14f), ImVec2(cx, cy + h * 0.95f), color, t * 1.1f);
            break;
        }
        case Icon::Reset: {
            // Counter-clockwise arc + crisp top-left arrowhead
            float rad = r * 0.64f;
            dl->PathArcTo(ImVec2(cx, cy), rad, -2.25f, 2.75f, 18);
            dl->PathStroke(color, ImDrawFlags_None, t);
            float ax = cx + std::cos(-2.25f) * rad;
            float ay = cy + std::sin(-2.25f) * rad;
            dl->AddTriangleFilled(
                ImVec2(ax - r * 0.22f, ay + r * 0.28f),
                ImVec2(ax - r * 0.22f, ay - r * 0.28f),
                ImVec2(ax + r * 0.30f, ay + r * 0.10f),
                color);
            break;
        }
        case Icon::Close: {
            // Razor-crisp symmetric X
            float h = std::floor(r * 0.58f);
            dl->AddLine(ImVec2(cx - h, cy - h), ImVec2(cx + h, cy + h), color, t * 1.05f);
            dl->AddLine(ImVec2(cx + h, cy - h), ImVec2(cx - h, cy + h), color, t * 1.05f);
            break;
        }
        case Icon::Split: {
            // Split two-column viewport rectangle with sharp center bar
            float h = std::floor(r * 0.70f);
            float hh = std::floor(r * 0.58f);
            dl->AddRect(ImVec2(cx - h, cy - hh), ImVec2(cx + h, cy + hh), color, 0.0f, 0, t * 0.95f);
            dl->AddLine(ImVec2(cx, cy - hh), ImVec2(cx, cy + hh), color, t * 0.95f);
            break;
        }
        case Icon::All: {
            // Clean 2x2 grid squares
            float h = std::floor(r * 0.68f);
            float g = 1.5f;
            dl->AddRectFilled(ImVec2(cx - h, cy - h), ImVec2(cx - g, cy - g), color, 0.0f);
            dl->AddRectFilled(ImVec2(cx + g, cy - h), ImVec2(cx + h, cy - g), color, 0.0f);
            dl->AddRectFilled(ImVec2(cx - h, cy + g), ImVec2(cx - g, cy + h), color, 0.0f);
            dl->AddRectFilled(ImVec2(cx + g, cy + g), ImVec2(cx + h, cy + h), color, 0.0f);
            break;
        }
        case Icon::Clear: {
            // Clean circle with diagonal clear slash
            float rad = r * 0.66f;
            dl->AddCircle(ImVec2(cx, cy), rad, color, 16, t * 0.95f);
            float d = rad * 0.68f;
            dl->AddLine(ImVec2(cx - d, cy + d), ImVec2(cx + d, cy - d), color, t * 1.05f);
            break;
        }
        case Icon::Run: {
            // Crisp terminal execute chevron >_
            float h = std::floor(r * 0.60f);
            dl->AddLine(ImVec2(cx - h, cy - h * 0.85f), ImVec2(cx, cy), color, t * 1.15f);
            dl->AddLine(ImVec2(cx, cy), ImVec2(cx - h, cy + h * 0.85f), color, t * 1.15f);
            dl->AddLine(ImVec2(cx + 1.0f, cy + h * 0.72f), ImVec2(cx + h + 1.0f, cy + h * 0.72f), color, t * 1.15f);
            break;
        }
        case Icon::Stats: {
            // Crisp 3-bar vertical metrics icon
            float h = std::floor(r * 0.68f);
            float bw = std::max(2.0f, std::floor(r * 0.34f));
            dl->AddRectFilled(ImVec2(cx - h, cy + h * 0.05f), ImVec2(cx - h + bw, cy + h), color, 0.0f);
            dl->AddRectFilled(ImVec2(cx - bw * 0.5f, cy - h * 0.70f), ImVec2(cx + bw * 0.5f, cy + h), color, 0.0f);
            dl->AddRectFilled(ImVec2(cx + h - bw, cy - h * 0.25f), ImVec2(cx + h, cy + h), color, 0.0f);
            break;
        }
        case Icon::Maximize: {
            // Clean 4-corner expand brackets
            float h = std::floor(r * 0.66f);
            float arm = std::max(2.0f, std::floor(h * 0.55f));
            dl->AddLine(ImVec2(cx - h, cy - h), ImVec2(cx - h + arm, cy - h), color, t);
            dl->AddLine(ImVec2(cx - h, cy - h), ImVec2(cx - h, cy - h + arm), color, t);
            dl->AddLine(ImVec2(cx + h, cy - h), ImVec2(cx + h - arm, cy - h), color, t);
            dl->AddLine(ImVec2(cx + h, cy - h), ImVec2(cx + h, cy - h + arm), color, t);
            dl->AddLine(ImVec2(cx - h, cy + h), ImVec2(cx - h + arm, cy + h), color, t);
            dl->AddLine(ImVec2(cx - h, cy + h), ImVec2(cx - h, cy + h - arm), color, t);
            dl->AddLine(ImVec2(cx + h, cy + h), ImVec2(cx + h - arm, cy + h), color, t);
            dl->AddLine(ImVec2(cx + h, cy + h), ImVec2(cx + h, cy + h - arm), color, t);
            break;
        }
    }
}

inline bool IconButton(const char* id, Icon icon, ImVec2 btnSize, float iconSize,
                       ImU32 iconColor, bool active, const ImVec4& activeBg, const ImVec4& activeHover) {
    if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button, activeBg);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, activeHover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, activeBg);
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.278f, 0.302f, 0.353f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.333f, 0.361f, 0.420f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.243f, 0.263f, 0.310f, 1.00f));
    }

    ImVec2 pMin = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::Button(id, btnSize);
    ImGui::PopStyleColor(3);

    ImVec2 center(std::floor(pMin.x + btnSize.x * 0.5f), std::floor(pMin.y + btnSize.y * 0.5f));
    DrawIcon(ImGui::GetWindowDrawList(), icon, center, iconSize, iconColor);
    return clicked;
}

} // namespace EditorIcons

#endif
