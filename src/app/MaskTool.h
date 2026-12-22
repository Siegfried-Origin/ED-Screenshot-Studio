#pragma once

#include <app/ViewerTool.h>

#include <io/Document.h>

#include <renderer/LocalMask.h>


// Edits the geometry of a local mask on the image: handles of the gradients,
// brush, and choice of a depth.
class MaskTool : public ViewerTool
{
public:
    // Settings of the brush, for the next strokes.
    struct Brush
    {
        // Fraction of the image height.
        float radius    = 0.05f;
        float feather   = 0.5f;
        float flow      = 1.0f;
        bool erase      = false;
    };

    // Sets the mask to edit. Both must stay valid until the next call.
    void setMask(LocalMask* mask, const Document* document);

    // Shows the handles of the gradients. They cannot be used when hidden, but
    // the one being dragged stays visible.
    void setHandlesVisible(bool visible) { _handlesVisible = visible; }

    // The next drag draws the gradient from scratch.
    void drawNewGradient() { _drawGradient = true; }

    // True when the mask changed since the last call.
    bool takeChange();

    Brush& brush() { return _brush; }

    // Makes the brush larger (steps > 0) or smaller.
    void resizeBrush(int steps);

    virtual bool hitTest(const ViewTransform& view, const ImVec2& mouse) override;
    virtual void beginDrag(const ViewTransform& view, const ImVec2& mouse) override;
    virtual void drag(const ViewTransform& view, const ImVec2& mouse) override;
    virtual bool wheel(int steps) override;
    virtual void draw(ImDrawList* drawList, const ViewTransform& view, const ImVec2& mouse, bool hovered) override;

    static constexpr float MinBrushRadius = 0.002f;
    static constexpr float MaxBrushRadius = 0.5f;

private:
    enum class Handle
    {
        None,
        Move,           // Whole gradient
        Start,          // Linear gradient
        End,
        RadiusX,        // Radial gradient
        RadiusY,
        Rotation,
        NewGradient,
        Paint,
        PickDepth
    };

    LocalMaskType type() const { return (LocalMaskType)_mask->type; }

    // Conversions with the relative coordinates of the masks.
    ImVec2 toImage(const glm::vec2& p) const { return ImVec2(p.x * _imageWidth, p.y * _imageHeight); }
    glm::vec2 fromImage(const ImVec2& p) const { return glm::vec2(p.x / _imageWidth, p.y / _imageHeight); }

    // Screen position of a point of the ellipse of the radial gradient, given
    // in its own axes, 1 being the radius. offset: distance added along the
    // direction of the point, in screen pixels.
    ImVec2 ellipsePoint(const ViewTransform& view, float x, float y, float offset = 0.0f) const;

    Handle handleAt(const ViewTransform& view, const ImVec2& mouse) const;

    // Alt inverts the mode of the brush.
    bool erasing() const { return _brush.erase != ImGui::GetIO().KeyAlt; }

    void paint(const ImVec2& imagePoint);

    void drawLinear(ImDrawList* drawList, const ViewTransform& view, Handle handle) const;
    void drawRadial(ImDrawList* drawList, const ViewTransform& view, Handle handle) const;
    void drawBrush(ImDrawList* drawList, const ViewTransform& view, const ImVec2& mouse) const;

    LocalMask* _mask = nullptr;
    const Document* _document = nullptr;
    float _imageWidth = 1.0f;
    float _imageHeight = 1.0f;

    Brush _brush;
    bool _handlesVisible = true;
    bool _drawGradient = false;
    bool _changed = false;

    // Drag in progress, with the state when it started.
    Handle _dragHandle = Handle::None;
    bool _dragging = false;
    ImVec2 _dragStartMouse = ImVec2(0.0f, 0.0f);
    LocalMask _dragStartMask;

    // Screen distances, in pixels at 100% display scale.
    static constexpr float GrabDistance = 10.0f;
    static constexpr float RotationHandleOffset = 28.0f;

    // Distance between two points of a stroke, relative to its radius.
    static constexpr float StrokeSpacing = 0.15f;
};
