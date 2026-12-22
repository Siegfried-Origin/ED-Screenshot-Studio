#pragma once

#include <app/ViewerTool.h>

#include <io/Document.h>

#include <renderer/RetouchSpot.h>

#include <vector>


// Retouches the image: a click or a stroke replaces a spot by another part of
// the image, chosen automatically. Dragging the selected spot or its source
// moves them.
class RetouchTool : public ViewerTool
{
public:
    // Settings of the brush, for the next spots.
    struct Brush
    {
        bool heal       = true;

        // Fraction of the image height.
        float radius    = 0.015f;
        float feather   = 0.3f;
        float opacity   = 1.0f;
    };

    // Sets the spots to edit. Both must stay valid until the next call.
    void setSpots(std::vector<RetouchSpot>* spots, const Document* document);

    // True when the spots changed since the last call.
    bool takeChange();

    const Brush& brush() const { return _brush; }

    // Changes the brush, and the selected spot if any.
    void setBrush(const Brush& brush);

    // Makes the brush larger (steps > 0) or smaller, for the next spots.
    void resizeBrush(int steps);

    bool hasSelection() const { return selectedSpot() != nullptr; }
    void clearSelection() { _selected = -1; }
    void deleteSelection();

    virtual bool hitTest(const ViewTransform& view, const ImVec2& mouse) override;
    virtual void beginDrag(const ViewTransform& view, const ImVec2& mouse) override;
    virtual void drag(const ViewTransform& view, const ImVec2& mouse) override;
    virtual void endDrag() override;
    virtual bool wheel(int steps) override;
    virtual void draw(ImDrawList* drawList, const ViewTransform& view, const ImVec2& mouse, bool hovered) override;

    static constexpr float MinBrushRadius = 0.001f;
    static constexpr float MaxBrushRadius = 0.25f;

private:
    enum class Handle
    {
        None,
        Paint,      // New spot
        Target,     // Moves a spot, not its source
        Source      // Moves the source of a spot
    };

    struct Hit
    {
        Handle handle = Handle::None;
        int spot = -1;
    };

    // Selected spot, nullptr when there is none.
    RetouchSpot* selectedSpot() const;

    void select(int spot);

    // Conversions with the relative coordinates of the strokes.
    ImVec2 toImage(const glm::vec2& p) const { return ImVec2(p.x * _imageWidth, p.y * _imageHeight); }
    glm::vec2 fromImage(const ImVec2& p) const;

    // True when an image position is in a stroke moved by an offset. grab:
    // smallest distance accepted, in image pixels.
    bool strokeContains(const BrushStroke& stroke, const glm::vec2& offset, const ImVec2& position, float grab) const;

    Hit hitAt(const ViewTransform& view, const ImVec2& mouse) const;

    void paint(const ImVec2& imagePoint);

    // Updates the outline, in image pixels, when the stroke changed.
    void updateOutline(const BrushStroke& stroke);

    void drawOutline(ImDrawList* drawList, const ViewTransform& view, const glm::vec2& offset, bool highlighted) const;
    void drawSelection(ImDrawList* drawList, const ViewTransform& view, const RetouchSpot& spot, Handle handle);
    void drawStroke(ImDrawList* drawList, const ViewTransform& view) const;

    std::vector<RetouchSpot>* _spots = nullptr;
    const Document* _document = nullptr;
    float _imageWidth = 1.0f;
    float _imageHeight = 1.0f;

    Brush _brush;
    int _selected = -1;
    bool _changed = false;

    // Drag in progress, with the state when it started.
    Handle _dragHandle = Handle::None;
    bool _dragging = false;
    ImVec2 _dragStartMouse = ImVec2(0.0f, 0.0f);
    RetouchSpot _dragStartSpot;

    // Stroke being painted.
    BrushStroke _stroke;

    // Outline of the selected stroke, as separate lines.
    struct Line
    {
        ImVec2 from;
        ImVec2 to;
    };

    BrushStroke _outlineStroke;
    std::vector<Line> _outline;

    // Screen distance, in pixels at 100% display scale.
    static constexpr float GrabDistance = 8.0f;

    // Distance between two points of a stroke, relative to its radius.
    static constexpr float StrokeSpacing = 0.2f;
};
