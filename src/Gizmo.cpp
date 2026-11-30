#include "Gizmo.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
    constexpr float kPi = 3.14159265358979323846f;
    constexpr float kRadToDeg = 180.0f / kPi;
    constexpr float kDegToRad = kPi / 180.0f;

    // Move handle geometry
    constexpr float kArrowLength = 64.0f;
    constexpr float kArrowHitHalfWidth = 9.0f;
    constexpr float kCenterHalfSize = 7.0f;
    constexpr float kCenterHitHalfSize = 13.0f;

    // Rotate handle geometry
    constexpr float kRotateRingPadding = 16.0f;
    constexpr float kRotateRingMinRadius = 28.0f;
    constexpr float kRotateRingHitHalfWidth = 10.0f;
    constexpr float kRotateDotHitRadius = 12.0f;

    // Scale handle geometry & limits
    constexpr float kScaleHandleCornerHalf = 5.0f;
    constexpr float kScaleHandleEdgeHalf = 4.5f;
    constexpr float kScaleHandleActiveHalf = 6.0f;
    constexpr float kScaleHandleHitHalfSize = 12.0f;
    constexpr float kScaleMin = 0.01f;
    constexpr float kScaleMax = 10.0f;

    // Rect tool geometry (handles 20..28)
    constexpr float kRectCornerRadius = 5.0f;
    constexpr float kRectCornerActiveRadius = 6.2f;
    constexpr float kRectCornerHitRadius = 11.0f;
    constexpr float kRectEdgeHitHalfWidth = 8.0f;
    constexpr float kRectPivotHitRadius = 10.0f;

    // Velocity overlay scale (world units per unit velocity)
    constexpr float kVelocityDisplayScale = 0.15f;

    // Architectural sharp studio badge surface (#1E2025 solid, #40444D 1px border, 0px corners)
    constexpr ImU32 kPillBgCol      = IM_COL32(30, 32, 37, 245);
    constexpr ImU32 kPillBorderCol  = IM_COL32(64, 68, 77, 255);
    constexpr ImU32 kPillShadowCol  = IM_COL32(0, 0, 0, 120);
    constexpr ImU32 kPillTextCol    = IM_COL32(236, 240, 246, 255);
    constexpr float kPillRounding   = 0.0f;

    inline bool IsViewportDegenerate(const ViewportRect& viewport, const Camera& cam) {
        return (viewport.width <= 1.0f || viewport.height <= 1.0f || cam.zoom <= 0.0001f);
    }

    inline float CleanZero(float v, float eps = 1e-4f) {
        return (std::fabs(v) < eps) ? 0.0f : v;
    }

    inline float SnapValue(float value, float step) {
        return std::round(value / step) * step;
    }

    // Rotates a local offset (lx, ly) around the origin by angleRad (CCW in Y-up world space).
    inline void RotateLocal(float lx, float ly, float c, float s, float& outX, float& outY) {
        outX = c * lx - s * ly;
        outY = s * lx + c * ly;
    }

    // Maps a world-space CCW angle (radians) to a point on a screen-space circle (Y-down).
    inline ImVec2 RingPoint(const ImVec2& center, float radius, float worldAngleRad) {
        return ImVec2(center.x + std::cos(worldAngleRad) * radius,
                      center.y - std::sin(worldAngleRad) * radius);
    }

    // Draws a filled triangular arrowhead pointing along unit direction (dirX, dirY)
    // in screen coordinates (Y-down), using clockwise winding for crisp ImGui AA.
    void DrawArrowHead(ImDrawList* drawList, const ImVec2& tip, float dirX, float dirY,
                       float headLen, float headHalfW, ImU32 color) {
        float baseX = tip.x - dirX * headLen;
        float baseY = tip.y - dirY * headLen;
        float perpX = -dirY;
        float perpY = dirX;
        ImVec2 left(baseX + perpX * headHalfW, baseY + perpY * headHalfW);
        ImVec2 right(baseX - perpX * headHalfW, baseY - perpY * headHalfW);
        drawList->AddTriangleFilled(tip, left, right, color);
    }

    // Liang-Barsky clip of segment [a, b] against a padded screen rectangle.
    // Returns false if completely outside; otherwise outputs [t0, t1] in [0, 1].
    bool ClipSegmentToRect(const ImVec2& a, const ImVec2& b,
                           float minX, float minY, float maxX, float maxY,
                           float& outT0, float& outT1) {
        float dx = b.x - a.x;
        float dy = b.y - a.y;
        float t0 = 0.0f;
        float t1 = 1.0f;

        auto clipEdge = [&](float p, float q) -> bool {
            if (std::fabs(p) < 1e-6f) {
                return q >= 0.0f;
            }
            float r = q / p;
            if (p < 0.0f) {
                if (r > t1) return false;
                if (r > t0) t0 = r;
            } else {
                if (r < t0) return false;
                if (r < t1) t1 = r;
            }
            return true;
        };

        if (!clipEdge(-dx, a.x - minX)) return false;
        if (!clipEdge( dx, maxX - a.x)) return false;
        if (!clipEdge(-dy, a.y - minY)) return false;
        if (!clipEdge( dy, maxY - a.y)) return false;

        outT0 = t0;
        outT1 = t1;
        return t0 <= t1;
    }

    // Viewport-clipped dashed line that stays O(visible perimeter) even under extreme zoom.
    void DrawDashedLine(ImDrawList* drawList, const ImVec2& a, const ImVec2& b,
                        ImU32 color, float thickness, float dashLen, float gapLen,
                        const ViewportRect& viewport) {
        float dx = b.x - a.x;
        float dy = b.y - a.y;
        float totalLen = std::sqrt(dx * dx + dy * dy);
        if (totalLen < 0.5f || dashLen <= 0.1f) return;

        float pad = dashLen + gapLen + 8.0f;
        float t0 = 0.0f, t1 = 1.0f;
        if (!ClipSegmentToRect(a, b,
                               viewport.x - pad, viewport.y - pad,
                               viewport.x + viewport.width + pad, viewport.y + viewport.height + pad,
                               t0, t1)) {
            return;
        }

        float ux = dx / totalLen;
        float uy = dy / totalLen;
        float startDist = t0 * totalLen;
        float endDist = t1 * totalLen;
        float step = dashLen + gapLen;

        // Safety cap against pathological inputs
        float visibleLen = endDist - startDist;
        if (visibleLen / step > 400.0f) {
            float scale = (visibleLen / 400.0f) / step;
            dashLen *= scale;
            gapLen *= scale;
            step = dashLen + gapLen;
        }

        // Preserve dash phase continuity relative to point a
        float phase = std::fmod(startDist, step);
        float d = startDist - phase;
        while (d < endDist) {
            float segStart = std::max(d, startDist);
            float segEnd = std::min(d + dashLen, endDist);
            if (segEnd > segStart + 0.25f) {
                drawList->AddLine(ImVec2(a.x + ux * segStart, a.y + uy * segStart),
                                  ImVec2(a.x + ux * segEnd,   a.y + uy * segEnd),
                                  color, thickness);
            }
            d += step;
        }
    }

    // Sharp studio readout badge (#1E2025 solid, #40444D 1px border, 0px corners), clamped to viewport.
    void DrawReadoutPill(ImDrawList* drawList, const ImVec2& desiredPos, const char* text,
                         const ViewportRect& viewport, ImU32 borderCol = kPillBorderCol,
                         ImU32 textCol = kPillTextCol, ImU32 bgCol = kPillBgCol) {
        ImVec2 textSize = ImGui::CalcTextSize(text);
        const float padX = 8.0f;
        const float padY = 4.0f;
        const float pillW = textSize.x + padX * 2.0f;
        const float pillH = textSize.y + padY * 2.0f;
        const float margin = 6.0f;

        float minX = viewport.x + margin;
        float maxX = std::max(minX, viewport.x + viewport.width - pillW - margin);
        float minY = viewport.y + margin;
        float maxY = std::max(minY, viewport.y + viewport.height - pillH - margin);

        ImVec2 pMin(std::clamp(desiredPos.x, minX, maxX),
                    std::clamp(desiredPos.y, minY, maxY));
        ImVec2 pMax(pMin.x + pillW, pMin.y + pillH);

        drawList->AddRectFilled(ImVec2(pMin.x, pMin.y + 2.0f),
                                ImVec2(pMax.x, pMax.y + 2.0f),
                                kPillShadowCol, kPillRounding);
        drawList->AddRectFilled(pMin, pMax, bgCol, kPillRounding);
        drawList->AddRect(pMin, pMax, borderCol, kPillRounding, 0, 1.0f);
        drawList->AddText(ImVec2(pMin.x + padX, pMin.y + padY), textCol, text);
    }

    // Keeps Draw() and Update() agreeing on where the rotate ring is.
    float ComputeRotateRingRadius(const Transform& transform, const Camera& cam, const ViewportRect& viewport,
                                  ImVec2& outCenter) {
        outCenter = WorldToScreen(transform.x, transform.y, cam, viewport);
        float hx = std::fabs(transform.sx) * 0.5f;
        float hy = std::fabs(transform.sy) * 0.5f;
        ImVec2 corner = WorldToScreen(transform.x + hx, transform.y + hy, cam, viewport);
        float dx = corner.x - outCenter.x;
        float dy = corner.y - outCenter.y;
        return std::max(kRotateRingMinRadius, std::sqrt(dx * dx + dy * dy) + kRotateRingPadding);
    }

    // Keeps Draw() and Update() agreeing on where Move handles are (world or local rotated space).
    void ComputeMoveHandlePositions(const Transform& transform, const Camera& cam, const ViewportRect& viewport,
                                    bool localSpace, ImVec2& outCenter, ImVec2& outXTip, ImVec2& outYTip,
                                    ImVec2& outXDir, ImVec2& outYDir) {
        outCenter = WorldToScreen(transform.x, transform.y, cam, viewport);
        float angle = localSpace ? transform.rotation : 0.0f;
        float c = std::cos(angle);
        float s = std::sin(angle);
        // World +X = (c, s) -> Screen (c, -s); World +Y = (-s, c) -> Screen (-s, -c)
        outXDir = ImVec2(c, -s);
        outYDir = ImVec2(-s, -c);
        outXTip = ImVec2(outCenter.x + outXDir.x * kArrowLength, outCenter.y + outXDir.y * kArrowLength);
        outYTip = ImVec2(outCenter.x + outYDir.x * kArrowLength, outCenter.y + outYDir.y * kArrowLength);
    }

    // Shortest distance from point p to line segment [a, b].
    float DistancePointToSegment(const ImVec2& p, const ImVec2& a, const ImVec2& b) {
        float abx = b.x - a.x;
        float aby = b.y - a.y;
        float apx = p.x - a.x;
        float apy = p.y - a.y;
        float lenSq = abx * abx + aby * aby;
        float t = (lenSq > 0.0001f) ? (apx * abx + apy * aby) / lenSq : 0.0f;
        t = std::clamp(t, 0.0f, 1.0f);
        float dx = p.x - (a.x + t * abx);
        float dy = p.y - (a.y + t * aby);
        return std::sqrt(dx * dx + dy * dy);
    }

    // Keeps Draw() and Update() agreeing on where Scale's and Rect's 8 rotated handles are.
    // Order: 0=TL, 1=TR, 2=BL, 3=BR, 4=TopMid, 5=BottomMid, 6=LeftMid, 7=RightMid
    void ComputeBoxHandlePositions(const Transform& transform, const Camera& cam, const ViewportRect& viewport,
                                   ImVec2 outHandles[8]) {
        float hx = std::fabs(transform.sx) * 0.5f;
        float hy = std::fabs(transform.sy) * 0.5f;
        const float localOffsets[8][2] = {
            { -hx,  hy }, // 0: TL
            {  hx,  hy }, // 1: TR
            { -hx, -hy }, // 2: BL
            {  hx, -hy }, // 3: BR
            { 0.0f,  hy }, // 4: TopMid
            { 0.0f, -hy }, // 5: BottomMid
            { -hx, 0.0f }, // 6: LeftMid
            {  hx, 0.0f }  // 7: RightMid
        };

        float c = std::cos(transform.rotation);
        float s = std::sin(transform.rotation);
        for (int i = 0; i < 8; ++i) {
            float rx, ry;
            RotateLocal(localOffsets[i][0], localOffsets[i][1], c, s, rx, ry);
            outHandles[i] = WorldToScreen(transform.x + rx, transform.y + ry, cam, viewport);
        }
    }

    int HitTestMoveHandles(const ImVec2& mousePos, const ImVec2& center, const ImVec2& xTip, const ImVec2& yTip) {
        bool hitCenter = (mousePos.x >= center.x - kCenterHitHalfSize && mousePos.x <= center.x + kCenterHitHalfSize &&
                          mousePos.y >= center.y - kCenterHitHalfSize && mousePos.y <= center.y + kCenterHitHalfSize);
        if (hitCenter) return 2;

        float distX = DistancePointToSegment(mousePos, center, xTip);
        float distY = DistancePointToSegment(mousePos, center, yTip);
        bool hitX = distX <= kArrowHitHalfWidth;
        bool hitY = distY <= kArrowHitHalfWidth;
        if (hitX && hitY) return (distX <= distY) ? 0 : 1;
        if (hitX) return 0;
        if (hitY) return 1;
        return -1;
    }

    int HitTestRotateHandle(const ImVec2& mousePos, const ImVec2& center, float ringRadius, float rotation) {
        float mdx = mousePos.x - center.x;
        float mdy = mousePos.y - center.y;
        float distFromCenter = std::sqrt(mdx * mdx + mdy * mdy);
        if (std::fabs(distFromCenter - ringRadius) <= kRotateRingHitHalfWidth) {
            return 3;
        }
        ImVec2 dotPos = RingPoint(center, ringRadius, rotation);
        float ddx = mousePos.x - dotPos.x;
        float ddy = mousePos.y - dotPos.y;
        if (ddx * ddx + ddy * ddy <= kRotateDotHitRadius * kRotateDotHitRadius) {
            return 3;
        }
        return -1;
    }

    int HitTestScaleHandles(const ImVec2& mousePos, const ImVec2 handles[8]) {
        int bestHandle = -1;
        float bestDistSq = 1e30f;
        for (int i = 0; i < 8; ++i) {
            if (mousePos.x >= handles[i].x - kScaleHandleHitHalfSize &&
                mousePos.x <= handles[i].x + kScaleHandleHitHalfSize &&
                mousePos.y >= handles[i].y - kScaleHandleHitHalfSize &&
                mousePos.y <= handles[i].y + kScaleHandleHitHalfSize) {
                float dx = mousePos.x - handles[i].x;
                float dy = mousePos.y - handles[i].y;
                float distSq = dx * dx + dy * dy;
                if (distSq < bestDistSq) {
                    bestDistSq = distSq;
                    bestHandle = 10 + i;
                }
            }
        }
        return bestHandle;
    }

    // Rect tool hit-testing: corners (20..23) > edges (24..27) > interior/pivot move (28).
    int HitTestRectHandles(const ImVec2& mousePos, const ImVec2 handles[8], const ImVec2& center,
                           const Transform& transform, const Camera& cam, const ViewportRect& viewport) {
        // 1. Corners (circles)
        int bestCorner = -1;
        float bestCornerDistSq = kRectCornerHitRadius * kRectCornerHitRadius;
        for (int i = 0; i < 4; ++i) {
            float dx = mousePos.x - handles[i].x;
            float dy = mousePos.y - handles[i].y;
            float d2 = dx * dx + dy * dy;
            if (d2 <= bestCornerDistSq) {
                bestCornerDistSq = d2;
                bestCorner = 20 + i;
            }
        }
        if (bestCorner != -1) return bestCorner;

        // 2. Edges (Top: TL-TR=24, Bottom: BL-BR=25, Left: TL-BL=26, Right: TR-BR=27)
        const int edgeEndpoints[4][2] = {
            { 0, 1 }, // 24: Top
            { 2, 3 }, // 25: Bottom
            { 0, 2 }, // 26: Left
            { 1, 3 }  // 27: Right
        };
        int bestEdge = -1;
        float bestEdgeDist = kRectEdgeHitHalfWidth;
        for (int e = 0; e < 4; ++e) {
            float dist = DistancePointToSegment(mousePos,
                                                handles[edgeEndpoints[e][0]],
                                                handles[edgeEndpoints[e][1]]);
            if (dist <= bestEdgeDist) {
                bestEdgeDist = dist;
                bestEdge = 24 + e;
            }
        }
        if (bestEdge != -1) return bestEdge;

        // 3. Center pivot dot or anywhere inside the oriented rect (free move)
        float pdx = mousePos.x - center.x;
        float pdy = mousePos.y - center.y;
        if (pdx * pdx + pdy * pdy <= kRectPivotHitRadius * kRectPivotHitRadius) {
            return 28;
        }
        float wx, wy;
        ScreenToWorld(mousePos.x, mousePos.y, cam, viewport, wx, wy);
        if (CheckPointInsideRotated(transform, wx, wy)) {
            return 28;
        }
        return -1;
    }
} // namespace

ImVec2 WorldToScreen(float worldX, float worldY, const Camera& cam, const ViewportRect& viewport) {
    if (IsViewportDegenerate(viewport, cam)) {
        return ImVec2(viewport.x + viewport.width * 0.5f, viewport.y + viewport.height * 0.5f);
    }
    float aspect = viewport.width / viewport.height;
    float ndcX = (worldX - cam.x) * cam.zoom / aspect;
    float ndcY = (worldY - cam.y) * cam.zoom;
    float screenX = (ndcX + 1.0f) * 0.5f * viewport.width + viewport.x;
    float screenY = viewport.y + (1.0f - ndcY) * 0.5f * viewport.height;
    return ImVec2(screenX, screenY);
}

void ScreenToWorld(float screenX, float screenY, const Camera& cam, const ViewportRect& viewport,
                   float& outWorldX, float& outWorldY) {
    if (IsViewportDegenerate(viewport, cam)) {
        outWorldX = cam.x;
        outWorldY = cam.y;
        return;
    }
    float aspect = viewport.width / viewport.height;
    float localX = screenX - viewport.x;
    float localY = screenY - viewport.y;
    float ndcX = (localX / viewport.width) * 2.0f - 1.0f;
    float ndcY = 1.0f - (localY / viewport.height) * 2.0f;
    outWorldX = ndcX * aspect / cam.zoom + cam.x;
    outWorldY = ndcY / cam.zoom + cam.y;
}

bool CheckPointInsideRotated(const Transform& t, float worldX, float worldY) {
    float dx = worldX - t.x;
    float dy = worldY - t.y;
    // Rotate world delta by -t.rotation into local entity space.
    float c = std::cos(-t.rotation);
    float s = std::sin(-t.rotation);
    float lx = c * dx - s * dy;
    float ly = s * dx + c * dy;
    float hx = std::fabs(t.sx) * 0.5f;
    float hy = std::fabs(t.sy) * 0.5f;
    return (std::fabs(lx) <= hx) && (std::fabs(ly) <= hy);
}

void DrawSelectionOutline(ImDrawList* drawList, const Transform& t, const Camera& cam,
                          const ViewportRect& viewport, ImU32 color) {
    if (!drawList || IsViewportDegenerate(viewport, cam)) return;

    float hx = std::fabs(t.sx) * 0.5f;
    float hy = std::fabs(t.sy) * 0.5f;
    float c = std::cos(t.rotation);
    float s = std::sin(t.rotation);

    const float localCorners[4][2] = {
        { -hx,  hy }, // 0: TL
        {  hx,  hy }, // 1: TR
        {  hx, -hy }, // 2: BR
        { -hx, -hy }  // 3: BL
    };
    ImVec2 corners[4];
    for (int i = 0; i < 4; ++i) {
        float rx, ry;
        RotateLocal(localCorners[i][0], localCorners[i][1], c, s, rx, ry);
        corners[i] = WorldToScreen(t.x + rx, t.y + ry, cam, viewport);
    }

    drawList->PushClipRect(ImVec2(viewport.x, viewport.y),
                           ImVec2(viewport.x + viewport.width, viewport.y + viewport.height), true);

    // Subtle dark backing for readability on bright sprites, then crisp oriented quad
    drawList->AddQuad(corners[0], corners[1], corners[2], corners[3], IM_COL32(8, 10, 14, 130), 3.0f);
    drawList->AddQuad(corners[0], corners[1], corners[2], corners[3], color, 1.5f);

    // Subtle oriented L-shaped corner brackets slightly offset outside each corner
    ImU32 bracketCol = (color & ~IM_COL32_A_MASK) | (255u << IM_COL32_A_SHIFT);
    const float bracketOffset = 3.0f;
    for (int i = 0; i < 4; ++i) {
        const ImVec2& curr = corners[i];
        const ImVec2& next = corners[(i + 1) & 3];
        const ImVec2& prev = corners[(i + 3) & 3];

        float dxA = next.x - curr.x, dyA = next.y - curr.y;
        float lenA = std::sqrt(dxA * dxA + dyA * dyA);
        float dxB = prev.x - curr.x, dyB = prev.y - curr.y;
        float lenB = std::sqrt(dxB * dxB + dyB * dyB);
        if (lenA < 2.0f || lenB < 2.0f) continue;

        float uxA = dxA / lenA, uyA = dyA / lenA;
        float uxB = dxB / lenB, uyB = dyB / lenB;
        float armA = std::min(10.0f, lenA * 0.28f);
        float armB = std::min(10.0f, lenB * 0.28f);

        ImVec2 outCorner(curr.x - (uxA + uxB) * bracketOffset,
                         curr.y - (uyA + uyB) * bracketOffset);
        ImVec2 pts[3] = {
            ImVec2(outCorner.x + uxB * armB, outCorner.y + uyB * armB),
            outCorner,
            ImVec2(outCorner.x + uxA * armA, outCorner.y + uyA * armA)
        };
        drawList->AddPolyline(pts, 3, IM_COL32(8, 10, 14, 160), ImDrawFlags_None, 3.6f);
        drawList->AddPolyline(pts, 3, bracketCol, ImDrawFlags_None, 2.0f);
    }

    drawList->PopClipRect();
}

void DrawColliderBox(ImDrawList* drawList, const Transform& t, const Camera& cam,
                     const ViewportRect& viewport, bool isStatic, bool isTrigger) {
    if (!drawList || IsViewportDegenerate(viewport, cam)) return;

    float hx = std::fabs(t.sx) * 0.5f;
    float hy = std::fabs(t.sy) * 0.5f;
    ImVec2 pA = WorldToScreen(t.x - hx, t.y + hy, cam, viewport);
    ImVec2 pB = WorldToScreen(t.x + hx, t.y - hy, cam, viewport);
    ImVec2 rMin(std::min(pA.x, pB.x), std::min(pA.y, pB.y));
    ImVec2 rMax(std::max(pA.x, pB.x), std::max(pA.y, pB.y));

    ImU32 borderCol = IM_COL32(96, 168, 124, 220);  // muted sage: dynamic
    ImU32 fillCol   = IM_COL32(96, 168, 124, 28);
    if (isTrigger) {
        borderCol = IM_COL32(194, 156, 86, 225);    // muted bronze/sand: trigger
        fillCol   = IM_COL32(194, 156, 86, 32);
    } else if (isStatic) {
        borderCol = IM_COL32(104, 152, 186, 220);   // muted steel-slate: static
        fillCol   = IM_COL32(104, 152, 186, 28);
    }

    drawList->PushClipRect(ImVec2(viewport.x, viewport.y),
                           ImVec2(viewport.x + viewport.width, viewport.y + viewport.height), true);

    drawList->AddRectFilled(rMin, rMax, fillCol);
    if (isTrigger) {
        ImU32 crossCol = IM_COL32(194, 156, 86, 58);
        drawList->AddLine(rMin, rMax, crossCol, 1.0f);
        drawList->AddLine(ImVec2(rMax.x, rMin.y), ImVec2(rMin.x, rMax.y), crossCol, 1.0f);
    }
    drawList->AddRect(rMin, rMax, borderCol, 0.0f, 0, 1.5f);

    drawList->PopClipRect();
}

void DrawCircleCollider(ImDrawList* drawList, float centerX, float centerY, float radius,
                        const Camera& cam, const ViewportRect& viewport,
                        bool isStatic, bool isTrigger) {
    if (!drawList || IsViewportDegenerate(viewport, cam) || radius <= 0.0001f) return;

    ImVec2 center = WorldToScreen(centerX, centerY, cam, viewport);
    ImVec2 edge = WorldToScreen(centerX + radius, centerY, cam, viewport);
    float screenR = std::fabs(edge.x - center.x);
    if (screenR < 0.5f) return;

    ImU32 borderCol = IM_COL32(96, 168, 124, 220);  // muted sage: dynamic
    ImU32 fillCol   = IM_COL32(96, 168, 124, 28);
    if (isTrigger) {
        borderCol = IM_COL32(194, 156, 86, 225);    // muted bronze/sand: trigger
        fillCol   = IM_COL32(194, 156, 86, 32);
    } else if (isStatic) {
        borderCol = IM_COL32(104, 152, 186, 220);   // muted steel-slate: static
        fillCol   = IM_COL32(104, 152, 186, 28);
    }

    drawList->PushClipRect(ImVec2(viewport.x, viewport.y),
                           ImVec2(viewport.x + viewport.width, viewport.y + viewport.height), true);

    drawList->AddCircleFilled(center, screenR, fillCol, 48);
    if (isTrigger && screenR >= 4.0f) {
        float d = screenR * 0.70710678f;
        ImU32 crossCol = IM_COL32(194, 156, 86, 58);
        drawList->AddLine(ImVec2(center.x - d, center.y - d), ImVec2(center.x + d, center.y + d), crossCol, 1.0f);
        drawList->AddLine(ImVec2(center.x + d, center.y - d), ImVec2(center.x - d, center.y + d), crossCol, 1.0f);
    }
    drawList->AddCircle(center, screenR, borderCol, 48, 1.5f);
    if (screenR >= 12.0f) {
        drawList->AddCircleFilled(center, 1.8f, borderCol, 12);
    }

    drawList->PopClipRect();
}

void DrawVelocityVector(ImDrawList* drawList, const Transform& t, float vx, float vy,
                        const Camera& cam, const ViewportRect& viewport) {
    if (!drawList || IsViewportDegenerate(viewport, cam)) return;

    float speed = std::sqrt(vx * vx + vy * vy);
    if (speed <= 0.05f) return;

    ImVec2 start = WorldToScreen(t.x, t.y, cam, viewport);
    ImVec2 end = WorldToScreen(t.x + vx * kVelocityDisplayScale,
                               t.y + vy * kVelocityDisplayScale, cam, viewport);

    float dx = end.x - start.x;
    float dy = end.y - start.y;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.001f) return;

    float dirX = dx / len;
    float dirY = dy / len;

    // Keep short arrows readable and extreme velocities bounded inside the view.
    float displayLen = std::clamp(len, 12.0f, 240.0f);
    ImVec2 tip(start.x + dirX * displayLen, start.y + dirY * displayLen);

    float headLen = std::min(11.0f, displayLen * 0.42f);
    float headHalfW = headLen * 0.48f;
    ImVec2 shaftEnd(tip.x - dirX * (headLen - 1.5f), tip.y - dirY * (headLen - 1.5f));

    const ImU32 shadowCol = IM_COL32(10, 12, 16, 165);
    const ImU32 shaftCol  = IM_COL32(130, 178, 214, 220);
    const ImU32 headCol   = IM_COL32(170, 206, 232, 238);

    drawList->PushClipRect(ImVec2(viewport.x, viewport.y),
                           ImVec2(viewport.x + viewport.width, viewport.y + viewport.height), true);

    // Shadow pass
    drawList->AddLine(start, shaftEnd, shadowCol, 4.4f);
    DrawArrowHead(drawList, ImVec2(tip.x + dirX * 1.2f, tip.y + dirY * 1.2f),
                  dirX, dirY, headLen + 2.2f, headHalfW + 1.5f, shadowCol);

    // Crisp foreground pass
    drawList->AddLine(start, shaftEnd, shaftCol, 2.2f);
    DrawArrowHead(drawList, tip, dirX, dirY, headLen, headHalfW, headCol);
    drawList->AddCircleFilled(start, 3.0f, shadowCol, 12);
    drawList->AddCircleFilled(start, 2.0f, shaftCol, 12);

    drawList->PopClipRect();
}

void DrawCameraFrustum(ImDrawList* drawList, float camX, float camY, float camZoom, float aspect,
                       const Camera& viewCam, const ViewportRect& viewport, bool isPrimary) {
    if (!drawList || IsViewportDegenerate(viewport, viewCam) ||
        camZoom <= 0.0001f || aspect <= 0.0001f) {
        return;
    }

    float halfW = aspect / camZoom;
    float halfH = 1.0f / camZoom;
    ImVec2 pTL = WorldToScreen(camX - halfW, camY + halfH, viewCam, viewport);
    ImVec2 pBR = WorldToScreen(camX + halfW, camY - halfH, viewCam, viewport);
    ImVec2 rMin(std::min(pTL.x, pBR.x), std::min(pTL.y, pBR.y));
    ImVec2 rMax(std::max(pTL.x, pBR.x), std::max(pTL.y, pBR.y));
    ImVec2 rTR(rMax.x, rMin.y);
    ImVec2 rBL(rMin.x, rMax.y);
    ImVec2 center = WorldToScreen(camX, camY, viewCam, viewport);

    ImU32 frameCol  = isPrimary ? IM_COL32(188, 204, 222, 95) : IM_COL32(162, 174, 190, 60);
    ImU32 cornerCol = isPrimary ? IM_COL32(132, 176, 214, 215) : IM_COL32(168, 180, 196, 145);
    ImU32 shadowCol = IM_COL32(8, 10, 14, 120);

    drawList->PushClipRect(ImVec2(viewport.x, viewport.y),
                           ImVec2(viewport.x + viewport.width, viewport.y + viewport.height), true);

    // Lightweight continuous viewfinder border
    drawList->AddRect(rMin, rMax, frameCol, 0.0f, 0, 1.0f);

    // Crisp L-shaped corner viewfinder brackets
    float frameW = rMax.x - rMin.x;
    float frameH = rMax.y - rMin.y;
    float armX = std::min(14.0f, frameW * 0.20f);
    float armY = std::min(14.0f, frameH * 0.20f);
    if (armX >= 3.0f && armY >= 3.0f) {
        auto drawCorner = [&](const ImVec2& cPt, float sx, float sy) {
            ImVec2 pts[3] = {
                ImVec2(cPt.x + sx * armX, cPt.y),
                cPt,
                ImVec2(cPt.x, cPt.y + sy * armY)
            };
            drawList->AddPolyline(pts, 3, shadowCol, ImDrawFlags_None, 3.2f);
            drawList->AddPolyline(pts, 3, cornerCol, ImDrawFlags_None, 1.8f);
        };
        drawCorner(rMin,  1.0f,  1.0f);
        drawCorner(rTR,  -1.0f,  1.0f);
        drawCorner(rMax, -1.0f, -1.0f);
        drawCorner(rBL,   1.0f, -1.0f);
    }

    // Subtle compact center camera glyph (sharp 0px body + lens cone)
    ImVec2 bodyMin(center.x - 6.0f, center.y - 4.0f);
    ImVec2 bodyMax(center.x + 2.5f, center.y + 4.0f);
    drawList->AddRectFilled(ImVec2(bodyMin.x - 1.0f, bodyMin.y - 1.0f),
                            ImVec2(bodyMax.x + 1.0f, bodyMax.y + 1.0f), shadowCol, 0.0f);
    drawList->AddRectFilled(bodyMin, bodyMax, kPillBgCol, 0.0f);
    drawList->AddRect(bodyMin, bodyMax, cornerCol, 0.0f, 0, 1.2f);
    ImVec2 lensApex(center.x + 2.5f, center.y);
    ImVec2 lensBot(center.x + 7.5f, center.y + 3.5f);
    ImVec2 lensTop(center.x + 7.5f, center.y - 3.5f);
    drawList->AddTriangleFilled(lensApex, lensTop, lensBot, cornerCol);

    // Sharp 0px solid #1E2025 "Camera" badge only when top-left corner sits inside viewport
    bool topLeftVisible = (rMin.x >= viewport.x - 2.0f &&
                           rMin.x <= viewport.x + viewport.width - 30.0f &&
                           rMin.y >= viewport.y - 2.0f &&
                           rMin.y <= viewport.y + viewport.height - 20.0f);
    if (topLeftVisible) {
        const char* label = "Camera";
        ImVec2 textSize = ImGui::CalcTextSize(label);
        const float padX = 7.0f;
        const float padY = 2.5f;
        ImVec2 pMin(rMin.x + 6.0f, rMin.y + 6.0f);
        ImVec2 pMax(pMin.x + textSize.x + padX * 2.0f, pMin.y + textSize.y + padY * 2.0f);
        ImU32 badgeBg     = kPillBgCol;
        ImU32 badgeBorder = kPillBorderCol;
        ImU32 badgeText   = isPrimary ? IM_COL32(232, 238, 246, 255) : IM_COL32(194, 202, 214, 230);
        drawList->AddRectFilled(ImVec2(pMin.x, pMin.y + 1.5f),
                                ImVec2(pMax.x, pMax.y + 1.5f),
                                IM_COL32(0, 0, 0, 100), 0.0f);
        drawList->AddRectFilled(pMin, pMax, badgeBg, 0.0f);
        drawList->AddRect(pMin, pMax, badgeBorder, 0.0f, 0, 1.0f);
        drawList->AddText(ImVec2(pMin.x + padX, pMin.y + padY), badgeText, label);
    }

    drawList->PopClipRect();
}

void DrawLightGizmo(ImDrawList* drawList, float x, float y, float radius, const float color[3],
                    const Camera& cam, const ViewportRect& viewport, bool selected) {
    if (!drawList || IsViewportDegenerate(viewport, cam)) return;

    float lr = color ? std::clamp(color[0], 0.0f, 1.0f) : 1.0f;
    float lg = color ? std::clamp(color[1], 0.0f, 1.0f) : 0.85f;
    float lb = color ? std::clamp(color[2], 0.0f, 1.0f) : 0.55f;
    int r = (int)std::round(lr * 255.0f);
    int g = (int)std::round(lg * 255.0f);
    int b = (int)std::round(lb * 255.0f);

    ImVec2 center = WorldToScreen(x, y, cam, viewport);

    drawList->PushClipRect(ImVec2(viewport.x, viewport.y),
                           ImVec2(viewport.x + viewport.width, viewport.y + viewport.height), true);

    // Draw a single clean radius ring ONLY when selected (never clutter unselected lights)
    if (selected && radius > 0.001f) {
        ImVec2 edge = WorldToScreen(x + radius, y, cam, viewport);
        float screenR = std::fabs(edge.x - center.x);
        if (screenR >= 4.0f) {
            drawList->AddCircleFilled(center, screenR, IM_COL32(r, g, b, 14), 64);
            drawList->AddCircle(center, screenR, IM_COL32(10, 12, 18, 95), 64, 2.5f);
            drawList->AddCircle(center, screenR, IM_COL32(r, g, b, 185), 64, 1.3f);
        }
    }

    // Compact warm diamond-sun marker (~6.5px unselected, ~7.8px selected) with dark backing
    float backR = selected ? 7.8f : 6.6f;
    float diamondR = selected ? 4.8f : 4.0f;
    float coreR = selected ? 1.9f : 1.5f;

    drawList->AddCircleFilled(center, backR, IM_COL32(14, 17, 24, 215), 20);
    drawList->AddCircle(center, backR - 0.4f,
                        IM_COL32(r, g, b, selected ? 235 : 165), 20, selected ? 1.4f : 1.1f);

    // Clockwise 4-point warm diamond in screen (Y-down) space
    ImVec2 dTop(center.x, center.y - diamondR);
    ImVec2 dRight(center.x + diamondR, center.y);
    ImVec2 dBottom(center.x, center.y + diamondR);
    ImVec2 dLeft(center.x - diamondR, center.y);
    drawList->AddQuadFilled(dTop, dRight, dBottom, dLeft, IM_COL32(r, g, b, 245));
    drawList->AddCircleFilled(center, coreR, IM_COL32(255, 252, 238, 245), 12);

    drawList->PopClipRect();
}

void DrawTilemapOverlay(ImDrawList* drawList, float originX, float originY, float cellW, float cellH,
                        int hoverGx, int hoverGy, bool showHoverCell,
                        const Camera& cam, const ViewportRect& viewport) {
    if (!drawList || IsViewportDegenerate(viewport, cam) ||
        cellW <= 0.0001f || cellH <= 0.0001f) {
        return;
    }

    float minWX, minWY, maxWX, maxWY;
    ScreenToWorld(viewport.x, viewport.y + viewport.height, cam, viewport, minWX, minWY);
    ScreenToWorld(viewport.x + viewport.width, viewport.y, cam, viewport, maxWX, maxWY);
    if (minWX > maxWX) std::swap(minWX, maxWX);
    if (minWY > maxWY) std::swap(minWY, maxWY);

    ImVec2 p0 = WorldToScreen(originX, originY, cam, viewport);
    ImVec2 p1 = WorldToScreen(originX + cellW, originY + cellH, cam, viewport);
    float pxW = std::fabs(p1.x - p0.x);
    float pxH = std::fabs(p1.y - p0.y);

    int gxStart = (int)std::floor((minWX - originX) / cellW);
    int gxEnd   = (int)std::ceil((maxWX - originX) / cellW);
    int gyStart = (int)std::floor((minWY - originY) / cellH);
    int gyEnd   = (int)std::ceil((maxWY - originY) / cellH);

    drawList->PushClipRect(ImVec2(viewport.x, viewport.y),
                           ImVec2(viewport.x + viewport.width, viewport.y + viewport.height), true);

    // Subtle tile grid lines (fade smoothly when zoomed out, capped to avoid dense moire)
    float minCellPx = std::min(pxW, pxH);
    if (minCellPx >= 5.0f) {
        float fade = std::clamp((minCellPx - 5.0f) / 10.0f, 0.0f, 1.0f);
        int minorAlpha  = (int)std::round(44.0f * fade);
        int majorAlpha  = (int)std::round(78.0f * fade);
        int originAlpha = (int)std::round(115.0f * fade);

        int stepX = std::max(1, (gxEnd - gxStart) / 140);
        int stepY = std::max(1, (gyEnd - gyStart) / 140);
        // Align start to step multiple so lines don't shimmer when panning
        gxStart = (int)(std::floor((float)gxStart / (float)stepX)) * stepX;
        gyStart = (int)(std::floor((float)gyStart / (float)stepY)) * stepY;

        for (int gx = gxStart; gx <= gxEnd; gx += stepX) {
            float wx = originX + gx * cellW;
            ImVec2 top = WorldToScreen(wx, maxWY, cam, viewport);
            ImU32 col = (gx == 0) ? IM_COL32(150, 182, 212, originAlpha)
                                  : ((gx % 4 == 0) ? IM_COL32(132, 162, 192, majorAlpha)
                                                   : IM_COL32(118, 146, 176, minorAlpha));
            drawList->AddLine(ImVec2(top.x, viewport.y),
                              ImVec2(top.x, viewport.y + viewport.height), col, 1.0f);
        }

        for (int gy = gyStart; gy <= gyEnd; gy += stepY) {
            float wy = originY + gy * cellH;
            ImVec2 left = WorldToScreen(minWX, wy, cam, viewport);
            ImU32 col = (gy == 0) ? IM_COL32(150, 182, 212, originAlpha)
                                  : ((gy % 4 == 0) ? IM_COL32(132, 162, 192, majorAlpha)
                                                   : IM_COL32(118, 146, 176, minorAlpha));
            drawList->AddLine(ImVec2(viewport.x, left.y),
                              ImVec2(viewport.x + viewport.width, left.y), col, 1.0f);
        }
    }

    // Calm steel-blue hover brush cell: [origin + g*cell, origin + (g+1)*cell]
    if (showHoverCell) {
        float x0 = originX + hoverGx * cellW;
        float y0 = originY + hoverGy * cellH;
        ImVec2 sA = WorldToScreen(x0, y0 + cellH, cam, viewport);
        ImVec2 sB = WorldToScreen(x0 + cellW, y0, cam, viewport);
        ImVec2 cMin(std::min(sA.x, sB.x), std::min(sA.y, sB.y));
        ImVec2 cMax(std::max(sA.x, sB.x), std::max(sA.y, sB.y));

        drawList->AddRectFilled(cMin, cMax, IM_COL32(106, 158, 206, 46));
        drawList->AddRect(ImVec2(cMin.x - 1.0f, cMin.y - 1.0f),
                          ImVec2(cMax.x + 1.0f, cMax.y + 1.0f),
                          IM_COL32(10, 14, 20, 160), 0.0f, 0, 3.0f);
        drawList->AddRect(cMin, cMax, IM_COL32(106, 158, 206, 230), 0.0f, 0, 2.0f);

        // Subtle muted sand inner corner accents
        float cw = cMax.x - cMin.x;
        float ch = cMax.y - cMin.y;
        float tick = std::min(7.0f, std::min(cw, ch) * 0.28f);
        if (tick >= 3.0f) {
            ImU32 tickCol = IM_COL32(212, 184, 118, 225);
            drawList->AddLine(cMin, ImVec2(cMin.x + tick, cMin.y), tickCol, 2.0f);
            drawList->AddLine(cMin, ImVec2(cMin.x, cMin.y + tick), tickCol, 2.0f);
            drawList->AddLine(ImVec2(cMax.x, cMin.y), ImVec2(cMax.x - tick, cMin.y), tickCol, 2.0f);
            drawList->AddLine(ImVec2(cMax.x, cMin.y), ImVec2(cMax.x, cMin.y + tick), tickCol, 2.0f);
            drawList->AddLine(cMax, ImVec2(cMax.x - tick, cMax.y), tickCol, 2.0f);
            drawList->AddLine(cMax, ImVec2(cMax.x, cMax.y - tick), tickCol, 2.0f);
            drawList->AddLine(ImVec2(cMin.x, cMax.y), ImVec2(cMin.x + tick, cMax.y), tickCol, 2.0f);
            drawList->AddLine(ImVec2(cMin.x, cMax.y), ImVec2(cMin.x, cMax.y - tick), tickCol, 2.0f);
        }
    }

    drawList->PopClipRect();
}

void DrawParentLink(ImDrawList* drawList, float parentX, float parentY, float childX, float childY,
                    const Camera& cam, const ViewportRect& viewport) {
    if (!drawList || IsViewportDegenerate(viewport, cam)) return;

    ImVec2 pParent = WorldToScreen(parentX, parentY, cam, viewport);
    ImVec2 pChild  = WorldToScreen(childX, childY, cam, viewport);
    float dx = pChild.x - pParent.x;
    float dy = pChild.y - pParent.y;
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 2.0f) return;

    float ux = dx / len;
    float uy = dy / len;

    const ImU32 shadowCol = IM_COL32(8, 10, 14, 145);
    const ImU32 linkCol   = IM_COL32(148, 178, 208, 195);
    const ImU32 nodeCol   = IM_COL32(186, 208, 230, 225);

    drawList->PushClipRect(ImVec2(viewport.x, viewport.y),
                           ImVec2(viewport.x + viewport.width, viewport.y + viewport.height), true);

    // Subtle dotted connector line from parent to child
    DrawDashedLine(drawList, pParent, pChild, shadowCol, 3.0f, 3.0f, 5.0f, viewport);
    DrawDashedLine(drawList, pParent, pChild, linkCol,   1.5f, 3.0f, 5.0f, viewport);

    // Midpoint directional chevron pointing parent -> child
    if (len >= 26.0f) {
        ImVec2 mid((pParent.x + pChild.x) * 0.5f + ux * 3.0f,
                   (pParent.y + pChild.y) * 0.5f + uy * 3.0f);
        DrawArrowHead(drawList, ImVec2(mid.x + ux * 1.0f, mid.y + uy * 1.0f),
                      ux, uy, 8.5f, 4.5f, shadowCol);
        DrawArrowHead(drawList, mid, ux, uy, 7.0f, 3.5f, nodeCol);
    }

    // Parent ring and child node dot
    drawList->AddCircle(pParent, 4.2f, shadowCol, 16, 2.8f);
    drawList->AddCircle(pParent, 4.2f, linkCol,   16, 1.5f);
    drawList->AddCircleFilled(pChild, 3.8f, shadowCol, 14);
    drawList->AddCircleFilled(pChild, 2.6f, nodeCol,   14);

    drawList->PopClipRect();
}

void Gizmo::Draw(ImDrawList* drawList, const Transform& transform, const Camera& cam, const ViewportRect& viewport,
                 bool localSpace) {
    if (!drawList || IsViewportDegenerate(viewport, cam)) return;

    if (mode == GizmoMode::Select) {
        DrawSelectionOutline(drawList, transform, cam, viewport);
        return;
    }

    if (mode != GizmoMode::Move && mode != GizmoMode::Rotate &&
        mode != GizmoMode::Scale && mode != GizmoMode::Rect) {
        return;
    }

    const int highlighted = dragging ? activeHandle : hoveredHandle;
    const ImU32 kShadowCol = IM_COL32(10, 12, 16, 170);

    drawList->PushClipRect(ImVec2(viewport.x, viewport.y),
                           ImVec2(viewport.x + viewport.width, viewport.y + viewport.height), true);

    if (mode == GizmoMode::Rect) {
        ImVec2 handles[8];
        ComputeBoxHandlePositions(transform, cam, viewport, handles);
        ImVec2 center = WorldToScreen(transform.x, transform.y, cam, viewport);
        bool bodyActive = (highlighted == 28);

        // Subtle calm steel-blue tint inside rect (brighter when moving/hovering body)
        // Winding order in screen space: handles[0]=TL, [1]=TR, [3]=BR, [2]=BL (clockwise)
        drawList->AddQuadFilled(handles[0], handles[1], handles[3], handles[2],
                                bodyActive ? IM_COL32(106, 158, 206, 24) : IM_COL32(106, 158, 206, 10));

        // Calm steel-blue oriented bounding rectangle
        drawList->AddQuad(handles[0], handles[1], handles[3], handles[2], kShadowCol, 3.4f);
        drawList->AddQuad(handles[0], handles[1], handles[3], handles[2],
                          bodyActive ? IM_COL32(148, 190, 228, 245) : IM_COL32(106, 158, 206, 235), 1.8f);

        // 4 oriented edge mid-bars (Top=24, Bottom=25, Left=26, Right=27)
        const int edgeEndpoints[4][2] = {
            { 0, 1 }, // Top
            { 2, 3 }, // Bottom
            { 0, 2 }, // Left
            { 1, 3 }  // Right
        };
        for (int e = 0; e < 4; ++e) {
            bool edgeActive = (highlighted == 24 + e);
            const ImVec2& a = handles[edgeEndpoints[e][0]];
            const ImVec2& b = handles[edgeEndpoints[e][1]];
            const ImVec2& mid = handles[4 + e];

            if (edgeActive) {
                drawList->AddLine(a, b, IM_COL32(212, 184, 118, 215), 2.4f);
            }

            float ex = b.x - a.x;
            float ey = b.y - a.y;
            float edgeLen = std::sqrt(ex * ex + ey * ey);
            if (edgeLen >= 6.0f) {
                float tx = ex / edgeLen;
                float ty = ey / edgeLen;
                float barHalf = std::clamp(edgeLen * 0.20f, 3.5f, 11.0f);
                ImVec2 b0(mid.x - tx * barHalf, mid.y - ty * barHalf);
                ImVec2 b1(mid.x + tx * barHalf, mid.y + ty * barHalf);
                ImU32 barCol = edgeActive ? IM_COL32(212, 184, 118, 255) : IM_COL32(198, 216, 234, 245);
                drawList->AddLine(b0, b1, IM_COL32(12, 15, 22, 235), edgeActive ? 6.2f : 5.2f);
                drawList->AddLine(b0, b1, barCol, edgeActive ? 3.4f : 2.6f);
            }
        }

        // 4 corner circles (TL=20, TR=21, BL=22, BR=23)
        for (int i = 0; i < 4; ++i) {
            bool isActive = (highlighted == 20 + i);
            float r = isActive ? kRectCornerActiveRadius : kRectCornerRadius;
            if (isActive) {
                drawList->AddCircle(handles[i], r + 3.0f, IM_COL32(212, 184, 118, 145), 20, 1.6f);
            }
            ImU32 fillCol = isActive ? IM_COL32(212, 184, 118, 255) : IM_COL32(106, 158, 206, 255);
            ImU32 rimCol  = isActive ? IM_COL32(238, 224, 186, 255) : IM_COL32(204, 222, 240, 240);
            drawList->AddCircleFilled(handles[i], r + 1.5f, IM_COL32(12, 15, 22, 235), 20);
            drawList->AddCircleFilled(handles[i], r, fillCol, 20);
            drawList->AddCircle(handles[i], r, rimCol, 20, 1.2f);
        }

        // Subtle anchor indicator on the opposite anchored corner/edge during a Rect resize drag
        if (dragging && activeHandle >= 20 && activeHandle <= 27) {
            static const int kOppositeIdx[8] = { 3, 2, 1, 0, 5, 4, 7, 6 };
            const ImVec2& anchorPt = handles[kOppositeIdx[activeHandle - 20]];
            drawList->AddCircle(anchorPt, 8.5f, IM_COL32(12, 15, 22, 180), 20, 2.8f);
            drawList->AddCircle(anchorPt, 8.5f, IM_COL32(226, 232, 240, 215), 20, 1.3f);
        }

        // Center pivot dot (ring + core)
        float pivotRingR = bodyActive ? 7.2f : 6.0f;
        ImU32 pivotCol = bodyActive ? IM_COL32(212, 184, 118, 255) : IM_COL32(206, 220, 236, 225);
        drawList->AddCircle(center, pivotRingR, kShadowCol, 20, 3.0f);
        drawList->AddCircle(center, pivotRingR, pivotCol, 20, 1.5f);
        drawList->AddCircleFilled(center, 3.4f, kShadowCol, 14);
        drawList->AddCircleFilled(center, 2.2f, pivotCol, 14);

        // Live drag readout badge
        if (dragging) {
            char buf[64];
            if (activeHandle == 28) {
                std::snprintf(buf, sizeof(buf), "(%.2f, %.2f)",
                              CleanZero(transform.x), CleanZero(transform.y));
            } else {
                std::snprintf(buf, sizeof(buf), "(%.2f x %.2f)",
                              CleanZero(transform.sx), CleanZero(transform.sy));
            }
            DrawReadoutPill(drawList, ImVec2(center.x + 18.0f, center.y - 44.0f), buf, viewport);
        }

        drawList->PopClipRect();
        return;
    }

    if (mode == GizmoMode::Rotate) {
        ImVec2 center;
        float ringRadius = ComputeRotateRingRadius(transform, cam, viewport, center);
        bool active = (highlighted == 3);

        // Translucent muted brass swept sector while actively rotating
        if (dragging) {
            float sweep = transform.rotation - dragStartRotation;
            float visualSweep = std::clamp(sweep, -2.0f * kPi, 2.0f * kPi);
            if (std::fabs(visualSweep) > 0.001f) {
                int steps = std::max(6, (int)std::ceil(std::fabs(visualSweep) / (kPi / 36.0f)));
                const ImU32 sectorFill = IM_COL32(196, 170, 102, 48);
                const ImU32 arcStroke  = IM_COL32(218, 194, 128, 225);

                ImVec2 prevPt = RingPoint(center, ringRadius, dragStartRotation);
                for (int i = 1; i <= steps; ++i) {
                    float a = dragStartRotation + visualSweep * ((float)i / (float)steps);
                    ImVec2 curPt = RingPoint(center, ringRadius, a);
                    // Maintain clockwise winding in screen (Y-down) space
                    if (visualSweep > 0.0f) {
                        drawList->AddTriangleFilled(center, curPt, prevPt, sectorFill);
                    } else {
                        drawList->AddTriangleFilled(center, prevPt, curPt, sectorFill);
                    }
                    drawList->AddLine(prevPt, curPt, arcStroke, 2.8f);
                    prevPt = curPt;
                }
            }

            // Subtle start-angle reference line
            ImVec2 startPt = RingPoint(center, ringRadius, dragStartRotation);
            drawList->AddLine(center, startPt, IM_COL32(226, 230, 236, 110), 1.25f);
        }

        // Main muted warm brass/sand rotation ring with dark shadow backing
        float ringThickness = active ? 3.0f : 2.0f;
        ImU32 ringCol = active ? IM_COL32(222, 196, 130, 255) : IM_COL32(196, 170, 102, 230);
        drawList->AddCircle(center, ringRadius, kShadowCol, 64, ringThickness + 2.5f);
        drawList->AddCircle(center, ringRadius, ringCol, 64, ringThickness);

        // 8 subtle 45-degree perimeter tick marks
        for (int k = 0; k < 8; ++k) {
            float angle = k * (kPi * 0.25f);
            bool cardinal = (k % 2 == 0);
            float innerR = ringRadius - (cardinal ? 7.0f : 4.5f);
            float outerR = ringRadius + (cardinal ? 2.5f : 1.5f);
            ImVec2 pIn = RingPoint(center, innerR, angle);
            ImVec2 pOut = RingPoint(center, outerR, angle);
            ImU32 tickCol = cardinal ? IM_COL32(218, 198, 146, active ? 205 : 160)
                                     : IM_COL32(204, 184, 134, active ? 150 : 108);
            drawList->AddLine(pIn, pOut, IM_COL32(10, 12, 16, 130), cardinal ? 3.0f : 2.2f);
            drawList->AddLine(pIn, pOut, tickCol, cardinal ? 1.5f : 1.0f);
        }

        // Radial handle line showing current transform.rotation + draggable dot on the ring
        ImVec2 handlePos = RingPoint(center, ringRadius, transform.rotation);
        float radialThickness = active ? 2.5f : 1.8f;
        ImU32 radialCol = active ? IM_COL32(228, 204, 142, 255) : IM_COL32(202, 178, 114, 220);
        drawList->AddLine(center, handlePos, kShadowCol, radialThickness + 2.2f);
        drawList->AddLine(center, handlePos, radialCol, radialThickness);

        // Center pivot dot
        drawList->AddCircleFilled(center, 4.0f, kShadowCol, 16);
        drawList->AddCircleFilled(center, 2.5f, IM_COL32(226, 230, 236, 235), 16);

        // Draggable handle dot on the ring (warm brass normally, brighter sand on hover/drag)
        float dotRadius = active ? 6.5f : 5.5f;
        ImU32 dotFill = active ? IM_COL32(228, 202, 136, 255) : IM_COL32(196, 170, 102, 255);
        ImU32 dotRim  = active ? IM_COL32(246, 236, 206, 255) : IM_COL32(236, 224, 190, 235);
        drawList->AddCircleFilled(handlePos, dotRadius + 1.8f, IM_COL32(12, 14, 18, 225), 20);
        drawList->AddCircleFilled(handlePos, dotRadius, dotFill, 20);
        drawList->AddCircle(handlePos, dotRadius, dotRim, 20, 1.3f);

        // Floating angle readout badge near the cursor while dragging
        if (dragging) {
            ImVec2 cursorPos(lastMouseScreenX, lastMouseScreenY);
            if (ImGui::GetCurrentContext() != nullptr) {
                ImVec2 mp = ImGui::GetMousePos();
                if (mp.x > -1e5f && mp.y > -1e5f) {
                    cursorPos = mp;
                }
            }
            char buf[48];
            float deg = CleanZero(transform.rotation * kRadToDeg, 0.05f);
            std::snprintf(buf, sizeof(buf), "%.1f deg", deg);
            DrawReadoutPill(drawList, ImVec2(cursorPos.x + 16.0f, cursorPos.y - 30.0f), buf, viewport);
        }

        drawList->PopClipRect();
        return;
    }

    if (mode == GizmoMode::Scale) {
        ImVec2 handles[8];
        ComputeBoxHandlePositions(transform, cam, viewport, handles);
        ImVec2 center = WorldToScreen(transform.x, transform.y, cam, viewport);

        // Calm steel-blue wireframe outline connecting the 4 rotated corners: TL -> TR -> BR -> BL
        drawList->AddQuad(handles[0], handles[1], handles[3], handles[2], kShadowCol, 3.2f);
        drawList->AddQuad(handles[0], handles[1], handles[3], handles[2], IM_COL32(106, 158, 206, 235), 1.6f);

        // 8 sharp 0px square handles with crisp dark 1px border (highlighted when hovered/active)
        for (int i = 0; i < 8; ++i) {
            bool isCorner = (i < 4);
            bool isActive = (highlighted == 10 + i);
            float hs = isActive ? kScaleHandleActiveHalf
                                : (isCorner ? kScaleHandleCornerHalf : kScaleHandleEdgeHalf);

            ImVec2 pMin(handles[i].x - hs, handles[i].y - hs);
            ImVec2 pMax(handles[i].x + hs, handles[i].y + hs);

            if (isActive) {
                drawList->AddRect(ImVec2(pMin.x - 2.0f, pMin.y - 2.0f),
                                  ImVec2(pMax.x + 2.0f, pMax.y + 2.0f),
                                  IM_COL32(212, 184, 118, 150), 0.0f, 0, 1.5f);
            }

            ImU32 fillCol = isActive
                ? IM_COL32(212, 184, 118, 255)
                : (isCorner ? IM_COL32(106, 158, 206, 255) : IM_COL32(204, 218, 234, 245));
            drawList->AddRectFilled(pMin, pMax, fillCol, 0.0f);
            drawList->AddRect(pMin, pMax, IM_COL32(14, 16, 22, 245), 0.0f, 0, 1.2f);
        }

        // Live drag readout badge near top-right of gizmo center
        if (dragging) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "(%.2f x %.2f)",
                          CleanZero(transform.sx), CleanZero(transform.sy));
            DrawReadoutPill(drawList, ImVec2(center.x + 18.0f, center.y - 44.0f), buf, viewport);
        }

        drawList->PopClipRect();
        return;
    }

    // --- Move mode (supports both World and Local space) ---
    ImVec2 center, xTip, yTip, xDir, yDir;
    ComputeMoveHandlePositions(transform, cam, viewport, localSpace, center, xTip, yTip, xDir, yDir);

    bool xActive = (highlighted == 0);
    bool yActive = (highlighted == 1);
    bool cActive = (highlighted == 2);
    bool xDimmed = (dragging && activeHandle == 1);
    bool yDimmed = (dragging && activeHandle == 0);

    float xThick = xActive ? 3.2f : 2.4f;
    float yThick = yActive ? 3.2f : 2.4f;
    float xHeadLen = xActive ? 15.0f : 13.0f;
    float xHeadHalfW = xActive ? 6.5f : 5.5f;
    float yHeadLen = yActive ? 15.0f : 13.0f;
    float yHeadHalfW = yActive ? 6.5f : 5.5f;

    ImVec2 xShaftEnd(xTip.x - xDir.x * (xHeadLen - 1.5f), xTip.y - xDir.y * (xHeadLen - 1.5f));
    ImVec2 yShaftEnd(yTip.x - yDir.x * (yHeadLen - 1.5f), yTip.y - yDir.y * (yHeadLen - 1.5f));

    // Muted studio red-clay X and muted studio sage Y
    ImU32 xCol = xActive ? IM_COL32(224, 118, 118, 255)
                         : (xDimmed ? IM_COL32(182, 82, 82, 115) : IM_COL32(198, 86, 86, 255));
    ImU32 yCol = yActive ? IM_COL32(128, 204, 150, 255)
                         : (yDimmed ? IM_COL32(86, 158, 108, 115) : IM_COL32(94, 174, 118, 255));

    // Subtle dark shadows under both arrows for crisp readability over bright sprites
    ImU32 xShadow = xDimmed ? IM_COL32(10, 12, 16, 85) : kShadowCol;
    ImU32 yShadow = yDimmed ? IM_COL32(10, 12, 16, 85) : kShadowCol;

    drawList->AddLine(ImVec2(center.x + 1.0f, center.y + 1.0f),
                      ImVec2(xShaftEnd.x + 1.0f, xShaftEnd.y + 1.0f),
                      xShadow, xThick + 2.6f);
    DrawArrowHead(drawList, ImVec2(xTip.x + xDir.x * 1.2f + 1.0f, xTip.y + xDir.y * 1.2f + 1.0f),
                  xDir.x, xDir.y, xHeadLen + 2.2f, xHeadHalfW + 1.5f, xShadow);

    drawList->AddLine(ImVec2(center.x + 1.0f, center.y + 1.0f),
                      ImVec2(yShaftEnd.x + 1.0f, yShaftEnd.y + 1.0f),
                      yShadow, yThick + 2.6f);
    DrawArrowHead(drawList, ImVec2(yTip.x + yDir.x * 1.2f + 1.0f, yTip.y + yDir.y * 1.2f + 1.0f),
                  yDir.x, yDir.y, yHeadLen + 2.2f, yHeadHalfW + 1.5f, yShadow);

    // Muted red-clay X and sage Y arrows with filled triangular arrowheads
    drawList->AddLine(center, xShaftEnd, xCol, xThick);
    DrawArrowHead(drawList, xTip, xDir.x, xDir.y, xHeadLen, xHeadHalfW, xCol);

    drawList->AddLine(center, yShaftEnd, yCol, yThick);
    DrawArrowHead(drawList, yTip, yDir.x, yDir.y, yHeadLen, yHeadHalfW, yCol);

    // Sharp 0px center free-move square (clean off-white; muted sand on hover/active)
    float cs = cActive ? (kCenterHalfSize + 1.0f) : kCenterHalfSize;
    ImVec2 cMin(center.x - cs, center.y - cs);
    ImVec2 cMax(center.x + cs, center.y + cs);

    drawList->AddRectFilled(ImVec2(cMin.x - 1.0f, cMin.y - 1.0f),
                            ImVec2(cMax.x + 1.0f, cMax.y + 1.0f),
                            IM_COL32(10, 12, 16, 185), 0.0f);
    ImU32 cFill   = cActive ? IM_COL32(212, 184, 118, 255) : IM_COL32(226, 230, 236, 255);
    ImU32 cBorder = cActive ? IM_COL32(238, 222, 178, 255) : IM_COL32(244, 246, 250, 255);
    drawList->AddRectFilled(cMin, cMax, cFill, 0.0f);
    drawList->AddRect(cMin, cMax, cBorder, 0.0f, 0, 1.4f);

    // Live drag readout pill near top-right of gizmo center
    if (dragging) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "(%.2f, %.2f)",
                      CleanZero(transform.x), CleanZero(transform.y));
        DrawReadoutPill(drawList, ImVec2(center.x + 18.0f, center.y - 44.0f), buf, viewport);
    }

    drawList->PopClipRect();
}

bool Gizmo::Update(Transform& transform, const Camera& cam, const ViewportRect& viewport,
                   bool mouseDown, bool mouseClicked, bool mouseReleased,
                   float mouseScreenX, float mouseScreenY,
                   bool snapEnabled, float snapSize, float rotateSnapDeg,
                   bool uniformScale, bool localSpace) {
    lastMouseScreenX = mouseScreenX;
    lastMouseScreenY = mouseScreenY;

    if (mode != lastMode) {
        dragging = false;
        dragMoved = false;
        activeHandle = -1;
        hoveredHandle = -1;
        lastMode = mode;
    }

    if (mode == GizmoMode::Select || IsViewportDegenerate(viewport, cam) ||
        (mode != GizmoMode::Move && mode != GizmoMode::Rotate &&
         mode != GizmoMode::Scale && mode != GizmoMode::Rect)) {
        dragging = false;
        dragMoved = false;
        activeHandle = -1;
        hoveredHandle = -1;
        return false;
    }

    // Hit-testing stays inside the scene viewport, mirroring the clip rect in Draw().
    bool insideViewport = (mouseScreenX >= viewport.x && mouseScreenX <= viewport.x + viewport.width &&
                           mouseScreenY >= viewport.y && mouseScreenY <= viewport.y + viewport.height);
    ImVec2 mousePos(mouseScreenX, mouseScreenY);

    if (mode == GizmoMode::Rect) {
        ImVec2 handles[8];
        ComputeBoxHandlePositions(transform, cam, viewport, handles);
        ImVec2 center = WorldToScreen(transform.x, transform.y, cam, viewport);

        if (!dragging) {
            hoveredHandle = insideViewport
                ? HitTestRectHandles(mousePos, handles, center, transform, cam, viewport)
                : -1;
        }

        if (mouseClicked && !dragging && insideViewport && hoveredHandle != -1) {
            dragging = true;
            dragMoved = false;
            activeHandle = hoveredHandle;
            dragStartScreenX = mouseScreenX;
            dragStartScreenY = mouseScreenY;
            dragStartEntityX = transform.x;
            dragStartEntityY = transform.y;
            dragStartRotation = transform.rotation;
            dragStartSx = std::max(std::fabs(transform.sx), kScaleMin);
            dragStartSy = std::max(std::fabs(transform.sy), kScaleMin);
            ScreenToWorld(mouseScreenX, mouseScreenY, cam, viewport, dragStartMouseX, dragStartMouseY);
        }

        if (dragging && mouseDown) {
            hoveredHandle = activeHandle;
            if (!dragMoved) {
                float sdx = mouseScreenX - dragStartScreenX;
                float sdy = mouseScreenY - dragStartScreenY;
                if (sdx * sdx + sdy * sdy > 0.25f) {
                    dragMoved = true;
                }
            }

            if (dragMoved) {
                float curWorldX, curWorldY;
                ScreenToWorld(mouseScreenX, mouseScreenY, cam, viewport, curWorldX, curWorldY);
                float worldDx = curWorldX - dragStartMouseX;
                float worldDy = curWorldY - dragStartMouseY;
                bool doSnap = (snapEnabled && snapSize > 0.0001f);

                if (activeHandle == 28) {
                    // Free move by dragging inside the rect or on its center pivot
                    float nx = dragStartEntityX + worldDx;
                    float ny = dragStartEntityY + worldDy;
                    if (doSnap) {
                        nx = SnapValue(nx, snapSize);
                        ny = SnapValue(ny, snapSize);
                    }
                    transform.x = nx;
                    transform.y = ny;
                } else if (activeHandle >= 20 && activeHandle <= 27) {
                    // Anchor opposite corner/edge in place in rotated local space
                    float c = std::cos(dragStartRotation);
                    float s = std::sin(dragStartRotation);
                    float localDx =  worldDx * c + worldDy * s;
                    float localDy = -worldDx * s + worldDy * c;

                    int idx = activeHandle - 20;
                    float hx0 = dragStartSx * 0.5f;
                    float hy0 = dragStartSy * 0.5f;
                    float newMinX = -hx0, newMaxX = hx0;
                    float newMinY = -hy0, newMaxY = hy0;

                    bool moveMinX = (idx == 0 || idx == 2 || idx == 6);
                    bool moveMaxX = (idx == 1 || idx == 3 || idx == 7);
                    bool moveMaxY = (idx == 0 || idx == 1 || idx == 4);
                    bool moveMinY = (idx == 2 || idx == 3 || idx == 5);
                    bool isCorner = (idx < 4);

                    if (isCorner && uniformScale) {
                        float signX = moveMaxX ? 1.0f : -1.0f;
                        float signY = moveMaxY ? 1.0f : -1.0f;
                        float diagLen = std::sqrt(dragStartSx * dragStartSx + dragStartSy * dragStartSy);
                        float scaleFactor = 1.0f;
                        if (diagLen > 1e-5f) {
                            float ux = (signX * dragStartSx) / diagLen;
                            float uy = (signY * dragStartSy) / diagLen;
                            float dr = localDx * ux + localDy * uy;
                            scaleFactor = (diagLen + dr) / diagLen;
                        }

                        float ratio = dragStartSx / std::max(dragStartSy, 1e-5f);
                        float kMin = std::max(kScaleMin / dragStartSx, kScaleMin / dragStartSy);
                        float kMax = std::min(kScaleMax / dragStartSx, kScaleMax / dragStartSy);
                        if (kMin <= kMax) {
                            scaleFactor = std::clamp(scaleFactor, kMin, kMax);
                        }

                        float newW = dragStartSx * scaleFactor;
                        float newH = dragStartSy * scaleFactor;
                        if (doSnap) {
                            if (dragStartSx >= dragStartSy) {
                                float minW = std::max(kScaleMin, kScaleMin * ratio);
                                float maxW = std::min(kScaleMax, kScaleMax * ratio);
                                float snappedW = SnapValue(newW, snapSize);
                                newW = (minW <= maxW) ? std::clamp(snappedW, minW, maxW)
                                                      : std::clamp(snappedW, kScaleMin, kScaleMax);
                                newH = newW / ratio;
                            } else {
                                float minH = std::max(kScaleMin, kScaleMin / ratio);
                                float maxH = std::min(kScaleMax, kScaleMax / ratio);
                                float snappedH = SnapValue(newH, snapSize);
                                newH = (minH <= maxH) ? std::clamp(snappedH, minH, maxH)
                                                      : std::clamp(snappedH, kScaleMin, kScaleMax);
                                newW = newH * ratio;
                            }
                        }
                        newW = std::clamp(newW, kScaleMin, kScaleMax);
                        newH = std::clamp(newH, kScaleMin, kScaleMax);

                        if (moveMinX) newMinX =  hx0 - newW; else newMaxX = -hx0 + newW;
                        if (moveMinY) newMinY =  hy0 - newH; else newMaxY = -hy0 + newH;
                    } else {
                        if (moveMinX) {
                            float rawW = dragStartSx - localDx;
                            float newW = std::clamp(doSnap ? SnapValue(rawW, snapSize) : rawW, kScaleMin, kScaleMax);
                            newMinX = hx0 - newW;
                        } else if (moveMaxX) {
                            float rawW = dragStartSx + localDx;
                            float newW = std::clamp(doSnap ? SnapValue(rawW, snapSize) : rawW, kScaleMin, kScaleMax);
                            newMaxX = -hx0 + newW;
                        }

                        if (moveMinY) {
                            float rawH = dragStartSy - localDy;
                            float newH = std::clamp(doSnap ? SnapValue(rawH, snapSize) : rawH, kScaleMin, kScaleMax);
                            newMinY = hy0 - newH;
                        } else if (moveMaxY) {
                            float rawH = dragStartSy + localDy;
                            float newH = std::clamp(doSnap ? SnapValue(rawH, snapSize) : rawH, kScaleMin, kScaleMax);
                            newMaxY = -hy0 + newH;
                        }
                    }

                    float shiftLocalX = 0.5f * (newMinX + newMaxX);
                    float shiftLocalY = 0.5f * (newMinY + newMaxY);
                    float shiftWorldX, shiftWorldY;
                    RotateLocal(shiftLocalX, shiftLocalY, c, s, shiftWorldX, shiftWorldY);

                    transform.x = dragStartEntityX + shiftWorldX;
                    transform.y = dragStartEntityY + shiftWorldY;
                    transform.sx = std::clamp(newMaxX - newMinX, kScaleMin, kScaleMax);
                    transform.sy = std::clamp(newMaxY - newMinY, kScaleMin, kScaleMax);
                }
            }
        }

        if (dragging && (!mouseDown || mouseReleased)) {
            dragging = false;
            dragMoved = false;
            activeHandle = -1;
            ComputeBoxHandlePositions(transform, cam, viewport, handles);
            center = WorldToScreen(transform.x, transform.y, cam, viewport);
            hoveredHandle = insideViewport
                ? HitTestRectHandles(mousePos, handles, center, transform, cam, viewport)
                : -1;
        }

        return dragging;
    }

    if (mode == GizmoMode::Scale) {
        ImVec2 handles[8];
        ComputeBoxHandlePositions(transform, cam, viewport, handles);

        if (!dragging) {
            hoveredHandle = insideViewport ? HitTestScaleHandles(mousePos, handles) : -1;
        }

        if (mouseClicked && !dragging && insideViewport && hoveredHandle != -1) {
            dragging = true;
            dragMoved = false;
            activeHandle = hoveredHandle;
            dragStartScreenX = mouseScreenX;
            dragStartScreenY = mouseScreenY;
            dragStartEntityX = transform.x;
            dragStartEntityY = transform.y;
            dragStartRotation = transform.rotation;
            dragStartSx = std::max(std::fabs(transform.sx), kScaleMin);
            dragStartSy = std::max(std::fabs(transform.sy), kScaleMin);
            ScreenToWorld(mouseScreenX, mouseScreenY, cam, viewport, dragStartMouseX, dragStartMouseY);
        }

        if (dragging && mouseDown) {
            hoveredHandle = activeHandle;
            if (!dragMoved) {
                float sdx = mouseScreenX - dragStartScreenX;
                float sdy = mouseScreenY - dragStartScreenY;
                if (sdx * sdx + sdy * sdy > 0.25f) {
                    dragMoved = true;
                }
            }

            if (dragMoved) {
                float curWorldX, curWorldY;
                ScreenToWorld(mouseScreenX, mouseScreenY, cam, viewport, curWorldX, curWorldY);
                float worldDx = curWorldX - dragStartMouseX;
                float worldDy = curWorldY - dragStartMouseY;

                // Project world mouse delta into the entity's rotated local basis:
                // local +X = (cos(rot), sin(rot)), local +Y = (-sin(rot), cos(rot)).
                float c = std::cos(dragStartRotation);
                float s = std::sin(dragStartRotation);
                float localDx =  worldDx * c + worldDy * s;
                float localDy = -worldDx * s + worldDy * c;

                static const float kHandleSign[8][2] = {
                    { -1.0f,  1.0f }, // 10: TL
                    {  1.0f,  1.0f }, // 11: TR
                    { -1.0f, -1.0f }, // 12: BL
                    {  1.0f, -1.0f }, // 13: BR
                    {  0.0f,  1.0f }, // 14: TopMid
                    {  0.0f, -1.0f }, // 15: BottomMid
                    { -1.0f,  0.0f }, // 16: LeftMid
                    {  1.0f,  0.0f }  // 17: RightMid
                };

                int idx = activeHandle - 10;
                if (idx >= 0 && idx < 8) {
                    float signX = kHandleSign[idx][0];
                    float signY = kHandleSign[idx][1];
                    bool isCorner = (idx < 4);
                    bool doSnap = (snapEnabled && snapSize > 0.0001f);

                    if (isCorner && uniformScale) {
                        // Project local delta onto the corner's unit diagonal to maintain aspect ratio.
                        float hx0 = dragStartSx * 0.5f;
                        float hy0 = dragStartSy * 0.5f;
                        float diagLen = std::sqrt(hx0 * hx0 + hy0 * hy0);
                        float scaleFactor = 1.0f;
                        if (diagLen > 1e-5f) {
                            float ux = (signX * hx0) / diagLen;
                            float uy = (signY * hy0) / diagLen;
                            float dr = localDx * ux + localDy * uy;
                            scaleFactor = (diagLen + dr) / diagLen;
                        }

                        float ratio = dragStartSx / std::max(dragStartSy, 1e-5f);
                        float kMin = std::max(kScaleMin / dragStartSx, kScaleMin / dragStartSy);
                        float kMax = std::min(kScaleMax / dragStartSx, kScaleMax / dragStartSy);
                        if (kMin <= kMax) {
                            scaleFactor = std::clamp(scaleFactor, kMin, kMax);
                        }

                        float newSx = dragStartSx * scaleFactor;
                        float newSy = dragStartSy * scaleFactor;
                        if (doSnap) {
                            if (dragStartSx >= dragStartSy) {
                                float minSx = std::max(kScaleMin, kScaleMin * ratio);
                                float maxSx = std::min(kScaleMax, kScaleMax * ratio);
                                float snappedSx = SnapValue(newSx, snapSize);
                                newSx = (minSx <= maxSx) ? std::clamp(snappedSx, minSx, maxSx)
                                                         : std::clamp(snappedSx, kScaleMin, kScaleMax);
                                newSy = newSx / ratio;
                            } else {
                                float minSy = std::max(kScaleMin, kScaleMin / ratio);
                                float maxSy = std::min(kScaleMax, kScaleMax / ratio);
                                float snappedSy = SnapValue(newSy, snapSize);
                                newSy = (minSy <= maxSy) ? std::clamp(snappedSy, minSy, maxSy)
                                                         : std::clamp(snappedSy, kScaleMin, kScaleMax);
                                newSx = newSy * ratio;
                            }
                        }
                        transform.sx = std::clamp(newSx, kScaleMin, kScaleMax);
                        transform.sy = std::clamp(newSy, kScaleMin, kScaleMax);
                    } else if (isCorner) {
                        float newSx = dragStartSx + 2.0f * signX * localDx;
                        float newSy = dragStartSy + 2.0f * signY * localDy;
                        if (doSnap) {
                            newSx = SnapValue(newSx, snapSize);
                            newSy = SnapValue(newSy, snapSize);
                        }
                        transform.sx = std::clamp(newSx, kScaleMin, kScaleMax);
                        transform.sy = std::clamp(newSy, kScaleMin, kScaleMax);
                    } else if (idx == 4 || idx == 5) {
                        float newSy = dragStartSy + 2.0f * signY * localDy;
                        if (doSnap) {
                            newSy = SnapValue(newSy, snapSize);
                        }
                        transform.sy = std::clamp(newSy, kScaleMin, kScaleMax);
                    } else {
                        float newSx = dragStartSx + 2.0f * signX * localDx;
                        if (doSnap) {
                            newSx = SnapValue(newSx, snapSize);
                        }
                        transform.sx = std::clamp(newSx, kScaleMin, kScaleMax);
                    }
                }
            }
        }

        if (dragging && (!mouseDown || mouseReleased)) {
            dragging = false;
            dragMoved = false;
            activeHandle = -1;
            ComputeBoxHandlePositions(transform, cam, viewport, handles);
            hoveredHandle = insideViewport ? HitTestScaleHandles(mousePos, handles) : -1;
        }

        return dragging;
    }

    if (mode == GizmoMode::Rotate) {
        ImVec2 center;
        float ringRadius = ComputeRotateRingRadius(transform, cam, viewport, center);

        if (!dragging) {
            hoveredHandle = insideViewport ? HitTestRotateHandle(mousePos, center, ringRadius, transform.rotation) : -1;
        }

        if (mouseClicked && !dragging && insideViewport && hoveredHandle != -1) {
            dragging = true;
            dragMoved = false;
            activeHandle = 3;
            dragStartScreenX = mouseScreenX;
            dragStartScreenY = mouseScreenY;
            float startWorldX, startWorldY;
            ScreenToWorld(mouseScreenX, mouseScreenY, cam, viewport, startWorldX, startWorldY);
            dragStartAngle = std::atan2(startWorldY - transform.y, startWorldX - transform.x);
            dragPrevAngle = dragStartAngle;
            dragAccumDelta = 0.0f;
            dragStartRotation = transform.rotation;
        }

        if (dragging && mouseDown) {
            hoveredHandle = activeHandle;
            if (!dragMoved) {
                float sdx = mouseScreenX - dragStartScreenX;
                float sdy = mouseScreenY - dragStartScreenY;
                if (sdx * sdx + sdy * sdy > 0.25f) {
                    dragMoved = true;
                }
            }

            if (dragMoved) {
                float curWorldX, curWorldY;
                ScreenToWorld(mouseScreenX, mouseScreenY, cam, viewport, curWorldX, curWorldY);
                float dx = curWorldX - transform.x;
                float dy = curWorldY - transform.y;
                if (dx * dx + dy * dy > 1e-8f) {
                    float currentAngle = std::atan2(dy, dx);
                    float step = currentAngle - dragPrevAngle;
                    while (step > kPi)  step -= 2.0f * kPi;
                    while (step < -kPi) step += 2.0f * kPi;
                    dragAccumDelta += step;
                    dragPrevAngle = currentAngle;
                }

                float targetRot = dragStartRotation + dragAccumDelta;
                if (snapEnabled && rotateSnapDeg > 0.01f) {
                    float stepRad = rotateSnapDeg * kDegToRad;
                    targetRot = SnapValue(targetRot, stepRad);
                }
                transform.rotation = targetRot;
            }
        }

        if (dragging && (!mouseDown || mouseReleased)) {
            dragging = false;
            dragMoved = false;
            activeHandle = -1;
            hoveredHandle = insideViewport ? HitTestRotateHandle(mousePos, center, ringRadius, transform.rotation) : -1;
        }

        return dragging;
    }

    // --- Move mode (supports both World and Local space) ---
    ImVec2 center, xTip, yTip, xDir, yDir;
    ComputeMoveHandlePositions(transform, cam, viewport, localSpace, center, xTip, yTip, xDir, yDir);

    if (!dragging) {
        hoveredHandle = insideViewport ? HitTestMoveHandles(mousePos, center, xTip, yTip) : -1;
    }

    if (mouseClicked && !dragging && insideViewport && hoveredHandle != -1) {
        dragging = true;
        dragMoved = false;
        activeHandle = hoveredHandle;
        dragStartScreenX = mouseScreenX;
        dragStartScreenY = mouseScreenY;
        ScreenToWorld(mouseScreenX, mouseScreenY, cam, viewport, dragStartMouseX, dragStartMouseY);
        dragStartEntityX = transform.x;
        dragStartEntityY = transform.y;
        dragStartRotation = transform.rotation;
    }

    if (dragging && mouseDown) {
        hoveredHandle = activeHandle;
        if (!dragMoved) {
            float sdx = mouseScreenX - dragStartScreenX;
            float sdy = mouseScreenY - dragStartScreenY;
            if (sdx * sdx + sdy * sdy > 0.25f) {
                dragMoved = true;
            }
        }

        if (dragMoved) {
            float curWorldX, curWorldY;
            ScreenToWorld(mouseScreenX, mouseScreenY, cam, viewport, curWorldX, curWorldY);
            float deltaX = curWorldX - dragStartMouseX;
            float deltaY = curWorldY - dragStartMouseY;
            bool doSnap = (snapEnabled && snapSize > 0.0001f);

            if (activeHandle == 0) {
                if (localSpace) {
                    float c = std::cos(dragStartRotation);
                    float s = std::sin(dragStartRotation);
                    float projX = deltaX * c + deltaY * s;
                    if (doSnap) projX = SnapValue(projX, snapSize);
                    transform.x = dragStartEntityX + projX * c;
                    transform.y = dragStartEntityY + projX * s;
                } else {
                    float nx = dragStartEntityX + deltaX;
                    if (doSnap) nx = SnapValue(nx, snapSize);
                    transform.x = nx;
                }
            } else if (activeHandle == 1) {
                if (localSpace) {
                    float c = std::cos(dragStartRotation);
                    float s = std::sin(dragStartRotation);
                    float projY = -deltaX * s + deltaY * c;
                    if (doSnap) projY = SnapValue(projY, snapSize);
                    transform.x = dragStartEntityX - projY * s;
                    transform.y = dragStartEntityY + projY * c;
                } else {
                    float ny = dragStartEntityY + deltaY;
                    if (doSnap) ny = SnapValue(ny, snapSize);
                    transform.y = ny;
                }
            } else if (activeHandle == 2) {
                float nx = dragStartEntityX + deltaX;
                float ny = dragStartEntityY + deltaY;
                if (doSnap) {
                    nx = SnapValue(nx, snapSize);
                    ny = SnapValue(ny, snapSize);
                }
                transform.x = nx;
                transform.y = ny;
            }
        }
    }

    if (dragging && (!mouseDown || mouseReleased)) {
        dragging = false;
        dragMoved = false;
        activeHandle = -1;
        ComputeMoveHandlePositions(transform, cam, viewport, localSpace, center, xTip, yTip, xDir, yDir);
        hoveredHandle = insideViewport ? HitTestMoveHandles(mousePos, center, xTip, yTip) : -1;
    }

    return dragging;
}
