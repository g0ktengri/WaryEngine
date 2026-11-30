#ifndef GIZMO_H
#define GIZMO_H

#include "imgui.h"
#include "Entity.h"     // Camera, ViewportRect
#include "Components.h" // Transform

enum class GizmoMode { Select, Move, Rotate, Scale, Rect };

// Free coordinate helpers (safe against degenerate viewports / near-zero zoom).
ImVec2 WorldToScreen(float worldX, float worldY, const Camera& cam, const ViewportRect& viewport);
void ScreenToWorld(float screenX, float screenY, const Camera& cam, const ViewportRect& viewport,
                   float& outWorldX, float& outWorldY);

// Rotated entity picking test: transforms (worldX, worldY) into local entity space
// by -t.rotation and tests |lx| <= |t.sx| * 0.5f && |ly| <= |t.sy| * 0.5f.
bool CheckPointInsideRotated(const Transform& t, float worldX, float worldY);

// Viewport overlay helpers (all clipped to viewport via PushClipRect/PopClipRect).
void DrawSelectionOutline(ImDrawList* drawList, const Transform& t, const Camera& cam,
                          const ViewportRect& viewport, ImU32 color = IM_COL32(165, 198, 232, 230));
void DrawColliderBox(ImDrawList* drawList, const Transform& t, const Camera& cam,
                     const ViewportRect& viewport, bool isStatic, bool isTrigger);
void DrawCircleCollider(ImDrawList* drawList, float centerX, float centerY, float radius,
                        const Camera& cam, const ViewportRect& viewport,
                        bool isStatic, bool isTrigger);
void DrawVelocityVector(ImDrawList* drawList, const Transform& t, float vx, float vy,
                        const Camera& cam, const ViewportRect& viewport);
void DrawCameraFrustum(ImDrawList* drawList, float camX, float camY, float camZoom, float aspect,
                       const Camera& viewCam, const ViewportRect& viewport, bool isPrimary);
void DrawLightGizmo(ImDrawList* drawList, float x, float y, float radius, const float color[3],
                    const Camera& cam, const ViewportRect& viewport, bool selected);
void DrawTilemapOverlay(ImDrawList* drawList, float originX, float originY, float cellW, float cellH,
                        int hoverGx, int hoverGy, bool showHoverCell,
                        const Camera& cam, const ViewportRect& viewport);
void DrawParentLink(ImDrawList* drawList, float parentX, float parentY, float childX, float childY,
                    const Camera& cam, const ViewportRect& viewport);

class Gizmo {
public:
    GizmoMode mode = GizmoMode::Move;

    // Draws the active gizmo (or selection outline only in GizmoMode::Select).
    // When localSpace is true in Move mode, X/Y arrows align with transform.rotation.
    void Draw(ImDrawList* drawList, const Transform& transform, const Camera& cam, const ViewportRect& viewport,
              bool localSpace = false);

    // Returns true while a drag is in progress.
    // Backwards-compatible defaults keep existing call sites valid.
    bool Update(Transform& transform, const Camera& cam, const ViewportRect& viewport,
                bool mouseDown, bool mouseClicked, bool mouseReleased,
                float mouseScreenX, float mouseScreenY,
                bool snapEnabled = false, float snapSize = 0.25f, float rotateSnapDeg = 15.0f,
                bool uniformScale = false, bool localSpace = false);

    bool IsDragging() const { return dragging; }
    bool IsHoveringHandle() const { return hoveredHandle != -1; }

private:
    bool dragging = false;
    bool dragMoved = false;
    int activeHandle = -1;
    int hoveredHandle = -1;
    GizmoMode lastMode = GizmoMode::Move;

    float dragStartScreenX = 0.0f;
    float dragStartScreenY = 0.0f;
    float lastMouseScreenX = 0.0f;
    float lastMouseScreenY = 0.0f;

    float dragStartMouseX = 0.0f;
    float dragStartMouseY = 0.0f;
    float dragStartEntityX = 0.0f;
    float dragStartEntityY = 0.0f;
    float dragStartRotation = 0.0f;
    float dragStartSx = 0.0f;
    float dragStartSy = 0.0f;
    float dragStartAngle = 0.0f;
    float dragPrevAngle = 0.0f;
    float dragAccumDelta = 0.0f;
};

#endif
