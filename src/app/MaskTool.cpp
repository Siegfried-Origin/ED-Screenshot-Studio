#include <app/MaskTool.h>

#include <algorithm>
#include <cmath>


namespace {

constexpr float Pi = 3.14159265358979f;

float distance(const ImVec2& a, const ImVec2& b)
{
    return std::hypot(a.x - b.x, a.y - b.y);
}


// Draws a shape twice: a dark outline, then the shape itself, so it is visible
// over any image. draw receives the color and the extra thickness.
template<typename Draw>
void drawOutlined(ImU32 color, Draw&& draw)
{
    const float scale = ImGui::GetStyle().FontScaleDpi;

    draw(IM_COL32(0, 0, 0, 160), 2.0f * scale);
    draw(color, 0.0f);
}


void drawHandle(ImDrawList* drawList, const ImVec2& position, bool highlighted)
{
    const float scale = ImGui::GetStyle().FontScaleDpi;
    const ImU32 color = highlighted ? IM_COL32(255, 170, 0, 255) : IM_COL32(255, 255, 255, 255);

    drawOutlined(color, [&](ImU32 passColor, float grow) {
        drawList->AddCircleFilled(position, 5.0f * scale + 0.5f * grow, passColor);
    });
}

} // namespace


void MaskTool::setMask(LocalMask* mask, const Document* document)
{
    if (!mask) {
        _drawGradient = false;
    }

    _mask = mask;
    _document = document;

    if (document) {
        _imageWidth  = (float)document->width();
        _imageHeight = (float)document->height();
    }
}


bool MaskTool::takeChange()
{
    const bool changed = _changed;
    _changed = false;

    return changed;
}


void MaskTool::resizeBrush(int steps)
{
    _brush.radius = std::clamp(_brush.radius * std::pow(1.15f, (float)steps), MinBrushRadius, MaxBrushRadius);
}


ImVec2 MaskTool::ellipsePoint(const ViewTransform& view, float x, float y, float offset) const
{
    const float angle = _mask->rotation * Pi / 180.0f;
    const float c = std::cos(angle);
    const float s = std::sin(angle);

    const float length = std::max(std::hypot(x, y), 1e-6f);
    const float px = x * _mask->radii.x * _imageHeight + offset / view.zoom * x / length;
    const float py = y * _mask->radii.y * _imageHeight + offset / view.zoom * y / length;

    const ImVec2 center = toImage(_mask->center);

    return view.toScreen(ImVec2(center.x + c * px - s * py, center.y + s * px + c * py));
}


MaskTool::Handle MaskTool::handleAt(const ViewTransform& view, const ImVec2& mouse) const
{
    if (!_mask) {
        return Handle::None;
    }

    const float scale = ImGui::GetStyle().FontScaleDpi;
    const float grab = GrabDistance * scale;

    auto within = [&](const ImVec2& position) {
        return distance(mouse, position) < grab;
    };

    switch (type()) {
        case LocalMaskType::Brush:
            return Handle::Paint;

        case LocalMaskType::Depth:
            return Handle::PickDepth;

        case LocalMaskType::Linear: {
            if (_drawGradient) {
                return Handle::NewGradient;
            }

            const ImVec2 start = view.toScreen(toImage(_mask->start));
            const ImVec2 end   = view.toScreen(toImage(_mask->end));

            if (within(start)) { return Handle::Start; }
            if (within(end))   { return Handle::End; }

            // Middle handle
            return within(ImVec2(0.5f * (start.x + end.x), 0.5f * (start.y + end.y))) ? Handle::Move : Handle::None;
        }

        case LocalMaskType::Radial:
            if (_drawGradient) {
                return Handle::NewGradient;
            }

            if (within(ellipsePoint(view, 0.0f, -1.0f, RotationHandleOffset * scale))) { return Handle::Rotation; }
            if (within(ellipsePoint(view, 1.0f, 0.0f)) || within(ellipsePoint(view, -1.0f, 0.0f))) { return Handle::RadiusX; }
            if (within(ellipsePoint(view, 0.0f, 1.0f)) || within(ellipsePoint(view, 0.0f, -1.0f))) { return Handle::RadiusY; }

            return within(view.toScreen(toImage(_mask->center))) ? Handle::Move : Handle::None;

        default:
            return Handle::None;
    }
}


bool MaskTool::hitTest(const ViewTransform& view, const ImVec2& mouse)
{
    return handleAt(view, mouse) != Handle::None;
}


void MaskTool::beginDrag(const ViewTransform& view, const ImVec2& mouse)
{
    _dragHandle = handleAt(view, mouse);
    _dragStartMouse = mouse;
    _dragStartMask = *_mask;

    if (_dragHandle == Handle::Paint) {
        BrushStroke stroke;
        stroke.erase   = erasing();
        stroke.radius  = _brush.radius;
        stroke.feather = _brush.feather;
        stroke.flow    = _brush.flow;

        _mask->strokes.push_back(stroke);
    }
}


void MaskTool::drag(const ViewTransform& view, const ImVec2& mouse)
{
    // The mask may have been deleted or replaced during the drag.
    if (!_mask || _mask->type != _dragStartMask.type) {
        return;
    }

    const ImVec2 point = view.toImage(mouse);
    const glm::vec2 position = fromImage(point);
    const glm::vec2 startPosition = fromImage(view.toImage(_dragStartMouse));
    const glm::vec2 delta = position - startPosition;
    const bool moved = mouse.x != _dragStartMouse.x || mouse.y != _dragStartMouse.y;

    _dragging = true;

    switch (_dragHandle) {
        case Handle::Paint:
            paint(point);
            return;

        case Handle::PickDepth: {
            // Centers the range on the depth under the mouse. The sky is not
            // part of it.
            const float depth = _document->depthAt(point.x, point.y);

            if (depth <= 0.0f) {
                return;
            }

            const float center = _document->depthRange().positionOf(depth);
            const float half = 0.5f * (_dragStartMask.depthFar - _dragStartMask.depthNear);

            _mask->depthNear = std::max(center - half, 0.0f);
            _mask->depthFar  = std::min(center + half, 1.0f);
            break;
        }

        default:
            break;
    }

    if (_dragHandle != Handle::PickDepth && !moved) {
        return;
    }

    // Vector from the center of the ellipse, in its own axes, in pixels.
    auto ellipseVector = [&]() {
        const ImVec2 center = toImage(_mask->center);
        const float angle = _mask->rotation * Pi / 180.0f;
        const float x = point.x - center.x;
        const float y = point.y - center.y;

        return ImVec2(std::cos(angle) * x + std::sin(angle) * y, -std::sin(angle) * x + std::cos(angle) * y);
    };

    const float minRadius = 2.0f / _imageHeight;

    switch (_dragHandle) {
        case Handle::Start:
            _mask->start = position;
            break;

        case Handle::End:
            _mask->end = position;
            break;

        case Handle::Move:
            _mask->start  = _dragStartMask.start + delta;
            _mask->end    = _dragStartMask.end + delta;
            _mask->center = _dragStartMask.center + delta;
            break;

        case Handle::RadiusX:
            _mask->radii.x = std::max(std::abs(ellipseVector().x) / _imageHeight, minRadius);
            break;

        case Handle::RadiusY:
            _mask->radii.y = std::max(std::abs(ellipseVector().y) / _imageHeight, minRadius);
            break;

        case Handle::Rotation: {
            // The handle is above the ellipse.
            const ImVec2 center = toImage(_mask->center);
            const float degrees = std::atan2(point.y - center.y, point.x - center.x) * 180.0f / Pi + 90.0f;

            _mask->rotation = std::remainder(degrees, 360.0f);
            break;
        }

        case Handle::NewGradient:
            _drawGradient = false;

            if (type() == LocalMaskType::Linear) {
                _mask->start = startPosition;
                _mask->end   = position;
            }
            else {
                // From the center to the corner of the ellipse
                _mask->center = startPosition;
                _mask->radii  = glm::max(glm::vec2(
                    std::abs(delta.x) * _imageWidth / _imageHeight,
                    std::abs(delta.y)
                ), glm::vec2(minRadius));
                _mask->rotation = 0.0f;
            }
            break;

        default:
            break;
    }

    _changed = true;
}


void MaskTool::paint(const ImVec2& imagePoint)
{
    BrushStroke& stroke = _mask->strokes.back();

    // 1/10 pixel of a 10K image is enough, and makes short text in the files.
    const glm::vec2 position = glm::round(fromImage(imagePoint) * 1e5f) / 1e5f;

    if (!stroke.points.empty()) {
        const ImVec2 last = toImage(stroke.points.back());

        if (distance(last, imagePoint) < std::max(StrokeSpacing * stroke.radius * _imageHeight, 1.0f)) {
            return;
        }
    }

    stroke.points.push_back(position);
    _changed = true;
}


bool MaskTool::wheel(int steps)
{
    if (!_mask || type() != LocalMaskType::Brush) {
        return false;
    }

    resizeBrush(steps);

    return true;
}


void MaskTool::draw(ImDrawList* drawList, const ViewTransform& view, const ImVec2& mouse, bool hovered)
{
    if (!_mask) {
        return;
    }

    // Highlighted handle: the one being dragged, or under the mouse.
    const Handle handle = _dragging ? _dragHandle : (hovered ? handleAt(view, mouse) : Handle::None);
    _dragging = false;

    switch (type()) {
        case LocalMaskType::Linear:
            if (!_drawGradient) {
                drawLinear(drawList, view, handle);
            }
            break;

        case LocalMaskType::Radial:
            if (!_drawGradient) {
                drawRadial(drawList, view, handle);
            }
            break;

        case LocalMaskType::Brush:
            if (hovered) {
                drawBrush(drawList, view, mouse);
                ImGui::SetMouseCursor(ImGuiMouseCursor_None);
            }
            return;

        default:
            break;
    }

    if (handle == Handle::Move) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    }
    else if (handle != Handle::None) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
}


void MaskTool::drawLinear(ImDrawList* drawList, const ViewTransform& view, Handle handle) const
{
    const float scale = ImGui::GetStyle().FontScaleDpi;

    const ImVec2 start  = view.toScreen(toImage(_mask->start));
    const ImVec2 end    = view.toScreen(toImage(_mask->end));
    const ImVec2 middle = ImVec2(0.5f * (start.x + end.x), 0.5f * (start.y + end.y));

    const float length = std::max(distance(start, end), 1e-3f);

    // Lines across the whole image, perpendicular to the gradient.
    const float extent = view.zoom * (_imageWidth + _imageHeight);
    const ImVec2 across(-(end.y - start.y) / length * extent, (end.x - start.x) / length * extent);

    drawOutlined(IM_COL32(255, 255, 255, 220), [&](ImU32 color, float grow) {
        const float thickness = 1.25f * scale + grow;

        for (const ImVec2& p : { start, end }) {
            drawList->AddLine(ImVec2(p.x - across.x, p.y - across.y), ImVec2(p.x + across.x, p.y + across.y), color, thickness);
        }

        drawList->AddLine(start, end, color, thickness);
    });

    drawHandle(drawList, start,  handle == Handle::Start);
    drawHandle(drawList, middle, handle == Handle::Move);
    drawHandle(drawList, end,    handle == Handle::End);
}


void MaskTool::drawRadial(ImDrawList* drawList, const ViewTransform& view, Handle handle) const
{
    const float scale = ImGui::GetStyle().FontScaleDpi;
    constexpr int SegmentCount = 96;

    auto drawEllipse = [&](float size, ImU32 color, float thickness) {
        for (int i = 0; i < SegmentCount; ++i) {
            const float angle = 2.0f * Pi * (float)i / (float)SegmentCount;
            drawList->PathLineTo(ellipsePoint(view, size * std::cos(angle), size * std::sin(angle)));
        }

        drawList->PathStroke(color, ImDrawFlags_Closed, thickness);
    };

    const ImVec2 top = ellipsePoint(view, 0.0f, -1.0f);
    const ImVec2 rotation = ellipsePoint(view, 0.0f, -1.0f, RotationHandleOffset * scale);

    drawOutlined(IM_COL32(255, 255, 255, 220), [&](ImU32 color, float grow) {
        drawEllipse(1.0f, color, 1.25f * scale + grow);
        drawList->AddLine(top, rotation, color, 1.25f * scale + grow);
    });

    // Limit of the full effect
    if (_mask->radialFeather < 1.0f) {
        drawEllipse(1.0f - _mask->radialFeather, IM_COL32(255, 255, 255, 110), 1.0f * scale);
    }

    drawHandle(drawList, view.toScreen(toImage(_mask->center)), handle == Handle::Move);
    drawHandle(drawList, ellipsePoint(view,  1.0f, 0.0f),       handle == Handle::RadiusX);
    drawHandle(drawList, ellipsePoint(view, -1.0f, 0.0f),       handle == Handle::RadiusX);
    drawHandle(drawList, ellipsePoint(view, 0.0f,  1.0f),       handle == Handle::RadiusY);
    drawHandle(drawList, top,                                   handle == Handle::RadiusY);
    drawHandle(drawList, rotation,                              handle == Handle::Rotation);
}


void MaskTool::drawBrush(ImDrawList* drawList, const ViewTransform& view, const ImVec2& mouse) const
{
    const float scale = ImGui::GetStyle().FontScaleDpi;
    const float radius = std::max(_brush.radius * _imageHeight * view.zoom, 1.0f);
    const float sign = 4.0f * scale;

    drawOutlined(IM_COL32(255, 255, 255, 255), [&](ImU32 color, float grow) {
        const float thickness = 1.25f * scale + grow;

        drawList->AddCircle(mouse, radius, color, 0, thickness);

        // Plus sign when painting, minus sign when erasing
        drawList->AddLine(ImVec2(mouse.x - sign, mouse.y), ImVec2(mouse.x + sign, mouse.y), color, thickness);

        if (!erasing()) {
            drawList->AddLine(ImVec2(mouse.x, mouse.y - sign), ImVec2(mouse.x, mouse.y + sign), color, thickness);
        }
    });

    // Limit of the full effect
    if (_brush.feather > 0.0f && _brush.feather < 1.0f) {
        drawList->AddCircle(mouse, radius * (1.0f - _brush.feather), IM_COL32(255, 255, 255, 110), 0, 1.0f * scale);
    }
}
