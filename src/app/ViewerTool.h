#pragma once

#include <imgui.h>


// Mapping between image space (pixels) and the screen: a rotation, a uniform
// scale and an offset.
struct ViewTransform
{
    // Screen position of the image origin, and of its unit vectors relative
    // to it.
    ImVec2 origin;
    ImVec2 axisX;
    ImVec2 axisY;

    // Screen pixels per image pixel.
    float zoom;

    ImVec2 toScreen(const ImVec2& p) const
    {
        return ImVec2(
            origin.x + axisX.x * p.x + axisY.x * p.y,
            origin.y + axisX.y * p.x + axisY.y * p.y
        );
    }

    ImVec2 toImage(const ImVec2& p) const
    {
        const float x = (p.x - origin.x) / (zoom * zoom);
        const float y = (p.y - origin.y) / (zoom * zoom);

        return ImVec2(axisX.x * x + axisX.y * y, axisY.x * x + axisY.y * y);
    }
};


// Tool edited directly on the image, see ImageViewer::setTool(). Positions are
// on the screen.
class ViewerTool
{
public:
    virtual ~ViewerTool() = default;

    // True when the tool uses a left click at this position. The click pans
    // the view otherwise.
    virtual bool hitTest(const ViewTransform& view, const ImVec2& mouse) = 0;

    // The drag starts with the click and ends when the button is released.
    // drag() is called at least once. endDrag() is not called when the drag is
    // interrupted, by another tool for instance.
    virtual void beginDrag(const ViewTransform& view, const ImVec2& mouse) = 0;
    virtual void drag(const ViewTransform& view, const ImVec2& mouse) = 0;
    virtual void endDrag() {}

    // Mouse wheel with the Ctrl key. Returns false when the tool does not use
    // it: the wheel then zooms the view.
    virtual bool wheel(int steps) = 0;

    // Draws the tool over the image, clipped to it. hovered: the mouse is over
    // the image and the tool would use a click, or is being dragged.
    virtual void draw(ImDrawList* drawList, const ViewTransform& view, const ImVec2& mouse, bool hovered) = 0;
};
