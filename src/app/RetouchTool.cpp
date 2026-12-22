#include <app/RetouchTool.h>
#include <app/RetouchSource.h>
#include <app/ToolDrawing.h>

#include <algorithm>
#include <cmath>


namespace {

constexpr float Pi = 3.14159265358979f;

float distance(const ImVec2& a, const ImVec2& b)
{
    return std::hypot(a.x - b.x, a.y - b.y);
}


float distanceToSegment(const ImVec2& p, const ImVec2& a, const ImVec2& b)
{
    const float x = b.x - a.x;
    const float y = b.y - a.y;
    const float t = std::clamp(((p.x - a.x) * x + (p.y - a.y) * y) / std::max(x * x + y * y, 1e-6f), 0.0f, 1.0f);

    return distance(p, ImVec2(a.x + t * x, a.y + t * y));
}

} // namespace


void RetouchTool::setSpots(std::vector<RetouchSpot>* spots, const Document* document)
{
    _spots = spots;
    _document = document;

    if (document) {
        _imageWidth  = (float)document->width();
        _imageHeight = (float)document->height();
    }
}


bool RetouchTool::takeChange()
{
    const bool changed = _changed;
    _changed = false;

    return changed;
}


void RetouchTool::setBrush(const Brush& brush)
{
    _brush = brush;

    if (RetouchSpot* spot = selectedSpot()) {
        spot->heal = brush.heal;
        spot->stroke.radius  = brush.radius;
        spot->stroke.feather = brush.feather;
        spot->stroke.flow    = brush.opacity;

        _changed = true;
    }
}


void RetouchTool::resizeBrush(int steps)
{
    // The brush shows the size of the selected spot otherwise.
    clearSelection();

    _brush.radius = std::clamp(_brush.radius * std::pow(1.15f, (float)steps), MinBrushRadius, MaxBrushRadius);
}


void RetouchTool::deleteSelection()
{
    if (selectedSpot()) {
        _spots->erase(_spots->begin() + _selected);
        clearSelection();

        _changed = true;
    }
}


RetouchSpot* RetouchTool::selectedSpot() const
{
    // The spots also change without the tool, when an edit is undone.
    const bool valid = _spots && _selected >= 0 && _selected < (int)_spots->size();

    return valid ? &(*_spots)[_selected] : nullptr;
}


void RetouchTool::select(int spot)
{
    _selected = spot;

    if (const RetouchSpot* selected = selectedSpot()) {
        _brush.heal     = selected->heal;
        _brush.radius   = selected->stroke.radius;
        _brush.feather  = selected->stroke.feather;
        _brush.opacity  = selected->stroke.flow;
    }
}


glm::vec2 RetouchTool::fromImage(const ImVec2& p) const
{
    // 1/10 pixel of a 10K image is enough, and makes short text in the files.
    return glm::round(glm::vec2(p.x / _imageWidth, p.y / _imageHeight) * 1e5f) / 1e5f;
}


bool RetouchTool::strokeContains(const BrushStroke& stroke, const glm::vec2& offset, const ImVec2& position, float grab) const
{
    const float radius = std::max(stroke.radius * _imageHeight, grab);

    for (size_t i = 0; i < stroke.points.size(); ++i) {
        const ImVec2 from = toImage(stroke.points[(i > 0) ? i - 1 : 0] + offset);
        const ImVec2 to   = toImage(stroke.points[i] + offset);

        if (distanceToSegment(position, from, to) < radius) {
            return true;
        }
    }

    return false;
}


RetouchTool::Hit RetouchTool::hitAt(const ViewTransform& view, const ImVec2& mouse) const
{
    if (!_spots) {
        return {};
    }

    const float grab = GrabDistance * ImGui::GetStyle().FontScaleDpi / view.zoom;
    const ImVec2 position = view.toImage(mouse);

    if (const RetouchSpot* spot = selectedSpot()) {
        if (strokeContains(spot->stroke, glm::vec2(0.0f), position, grab))    { return { Handle::Target, _selected }; }
        if (strokeContains(spot->stroke, spot->sourceOffset, position, grab)) { return { Handle::Source, _selected }; }
    }

    // The other spots only show their first point.
    for (size_t i = _spots->size(); i-- > 0;) {
        const BrushStroke& stroke = (*_spots)[i].stroke;

        if (!stroke.points.empty() && distance(position, toImage(stroke.points[0])) < grab) {
            return { Handle::Target, (int)i };
        }
    }

    const bool insideImage =
        position.x >= 0.0f && position.y >= 0.0f &&
        position.x < _imageWidth && position.y < _imageHeight;

    return { (insideImage && _spots->size() < RetouchSpotsMax) ? Handle::Paint : Handle::None, -1 };
}


bool RetouchTool::hitTest(const ViewTransform& view, const ImVec2& mouse)
{
    return hitAt(view, mouse).handle != Handle::None;
}


void RetouchTool::beginDrag(const ViewTransform& view, const ImVec2& mouse)
{
    const Hit hit = hitAt(view, mouse);

    _dragHandle = hit.handle;
    _dragStartMouse = mouse;

    // Nothing is selected while painting.
    select(hit.spot);

    if (const RetouchSpot* spot = selectedSpot()) {
        _dragStartSpot = *spot;
    }
    else {
        _stroke = BrushStroke();
        _stroke.radius  = _brush.radius;
        _stroke.feather = _brush.feather;
        _stroke.flow    = _brush.opacity;
    }
}


void RetouchTool::drag(const ViewTransform& view, const ImVec2& mouse)
{
    _dragging = true;

    if (_dragHandle == Handle::Paint) {
        paint(view.toImage(mouse));
        return;
    }

    RetouchSpot* spot = selectedSpot();
    const bool moved = mouse.x != _dragStartMouse.x || mouse.y != _dragStartMouse.y;

    if (!spot || !moved || spot->stroke.points.size() != _dragStartSpot.stroke.points.size()) {
        return;
    }

    const ImVec2 position = view.toImage(mouse);
    const ImVec2 start = view.toImage(_dragStartMouse);
    const glm::vec2 delta = fromImage(ImVec2(position.x - start.x, position.y - start.y));

    if (_dragHandle == Handle::Source) {
        spot->sourceOffset = _dragStartSpot.sourceOffset + delta;
    }
    else {
        // The source stays where it is.
        for (size_t i = 0; i < spot->stroke.points.size(); ++i) {
            spot->stroke.points[i] = _dragStartSpot.stroke.points[i] + delta;
        }

        spot->sourceOffset = _dragStartSpot.sourceOffset - delta;
    }

    _changed = true;
}


void RetouchTool::endDrag()
{
    if (_dragHandle == Handle::Paint && _spots && _document && !_stroke.points.empty()) {
        RetouchSpot spot;
        spot.heal = _brush.heal;
        spot.stroke = _stroke;
        spot.sourceOffset = findRetouchSource(*_document, _stroke, spot.heal);

        _spots->push_back(spot);
        select((int)_spots->size() - 1);

        _changed = true;
    }

    _dragHandle = Handle::None;
}


void RetouchTool::paint(const ImVec2& imagePoint)
{
    const float spacing = std::max(StrokeSpacing * _stroke.radius * _imageHeight, 1.0f);

    if (_stroke.points.empty() || distance(toImage(_stroke.points.back()), imagePoint) >= spacing) {
        _stroke.points.push_back(fromImage(imagePoint));
    }
}


bool RetouchTool::wheel(int steps)
{
    if (!_spots) {
        return false;
    }

    resizeBrush(steps);

    return true;
}


void RetouchTool::draw(ImDrawList* drawList, const ViewTransform& view, const ImVec2& mouse, bool hovered)
{
    // Ended without endDrag()
    if (!_dragging) {
        _dragHandle = Handle::None;
    }

    const bool dragging = _dragging;
    _dragging = false;

    // The handles are hidden when the mouse leaves the image, to look at the
    // result.
    if (!_spots || !hovered) {
        return;
    }

    if (_dragHandle == Handle::Paint) {
        drawStroke(drawList, view);
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        return;
    }

    const Hit hit = dragging ? Hit{ _dragHandle, _selected } : hitAt(view, mouse);

    for (size_t i = 0; i < _spots->size(); ++i) {
        const RetouchSpot& spot = (*_spots)[i];

        if ((int)i != _selected && !spot.stroke.points.empty()) {
            drawHandle(drawList, view.toScreen(toImage(spot.stroke.points[0])), (int)i == hit.spot);
        }
    }

    if (const RetouchSpot* spot = selectedSpot()) {
        drawSelection(drawList, view, *spot, (hit.spot == _selected) ? hit.handle : Handle::None);
    }

    if (hit.handle == Handle::Paint) {
        drawBrushCircle(drawList, mouse, _brush.radius * _imageHeight * view.zoom, _brush.feather);
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
    }
    else if (hit.handle != Handle::None) {
        ImGui::SetMouseCursor((hit.spot == _selected) ? ImGuiMouseCursor_ResizeAll : ImGuiMouseCursor_Hand);
    }
}


void RetouchTool::drawStroke(ImDrawList* drawList, const ViewTransform& view) const
{
    const ImU32 color = IM_COL32(255, 255, 255, 90);
    const float radius = std::max(_stroke.radius * _imageHeight * view.zoom, 1.0f);

    for (const glm::vec2& point : _stroke.points) {
        drawList->PathLineTo(view.toScreen(toImage(point)));
    }

    if (_stroke.points.size() > 1) {
        drawList->PathStroke(color, ImDrawFlags_None, 2.0f * radius);
    }
    else {
        drawList->PathClear();
    }

    if (!_stroke.points.empty()) {
        drawBrushCircle(drawList, view.toScreen(toImage(_stroke.points.back())), radius, _stroke.feather);
    }
}


void RetouchTool::updateOutline(const BrushStroke& stroke)
{
    if (stroke.points == _outlineStroke.points && stroke.radius == _outlineStroke.radius) {
        return;
    }

    _outlineStroke = stroke;
    _outline.clear();

    const float radius = stroke.radius * _imageHeight;
    const size_t count = stroke.points.size();

    std::vector<ImVec2> centers;
    centers.reserve(count);

    for (const glm::vec2& point : stroke.points) {
        centers.push_back(toImage(point));
    }

    // The stroke is the union of the capsules between its points: its outline
    // is made of the parts of their circles and sides which are in none of them.
    auto addLine = [&](const ImVec2& from, const ImVec2& to) {
        const ImVec2 middle(0.5f * (from.x + to.x), 0.5f * (from.y + to.y));

        for (size_t i = 0; i < count; ++i) {
            if (distanceToSegment(middle, centers[(i > 0) ? i - 1 : 0], centers[i]) < 0.99f * radius) {
                return;
            }
        }

        _outline.push_back({ from, to });
    };

    constexpr int CircleLines = 48;
    const float lineLength = 2.0f * Pi * radius / (float)CircleLines;

    for (size_t i = 0; i < count; ++i) {
        const ImVec2& center = centers[i];

        auto circlePoint = [&](int step) {
            const float angle = 2.0f * Pi * (float)step / (float)CircleLines;
            return ImVec2(center.x + radius * std::cos(angle), center.y + radius * std::sin(angle));
        };

        for (int j = 0; j < CircleLines; ++j) {
            addLine(circlePoint(j), circlePoint(j + 1));
        }

        const ImVec2& previous = centers[(i > 0) ? i - 1 : 0];
        const float length = distance(previous, center);

        if (length <= 0.0f) {
            continue;
        }

        const ImVec2 normal(radius * (previous.y - center.y) / length, radius * (center.x - previous.x) / length);
        const int sideLines = (int)std::ceil(length / lineLength);

        auto sidePoint = [&](int step, float side) {
            const float t = (float)step / (float)sideLines;
            return ImVec2(
                previous.x + t * (center.x - previous.x) + side * normal.x,
                previous.y + t * (center.y - previous.y) + side * normal.y
            );
        };

        for (int j = 0; j < sideLines; ++j) {
            addLine(sidePoint(j, -1.0f), sidePoint(j + 1, -1.0f));
            addLine(sidePoint(j,  1.0f), sidePoint(j + 1,  1.0f));
        }
    }
}


void RetouchTool::drawOutline(ImDrawList* drawList, const ViewTransform& view, const glm::vec2& offset, bool highlighted) const
{
    const float scale = ImGui::GetStyle().FontScaleDpi;
    const ImU32 color = highlighted ? IM_COL32(255, 170, 0, 255) : IM_COL32(255, 255, 255, 255);
    const ImVec2 shift = toImage(offset);

    drawOutlined(color, [&](ImU32 passColor, float grow) {
        for (const Line& line : _outline) {
            drawList->AddLine(
                view.toScreen(ImVec2(line.from.x + shift.x, line.from.y + shift.y)),
                view.toScreen(ImVec2(line.to.x + shift.x, line.to.y + shift.y)),
                passColor, 1.25f * scale + grow
            );
        }
    });
}


void RetouchTool::drawSelection(ImDrawList* drawList, const ViewTransform& view, const RetouchSpot& spot, Handle handle)
{
    if (spot.stroke.points.empty()) {
        return;
    }

    const float scale = ImGui::GetStyle().FontScaleDpi;

    updateOutline(spot.stroke);
    drawOutline(drawList, view, spot.sourceOffset, handle == Handle::Source);
    drawOutline(drawList, view, glm::vec2(0.0f), handle == Handle::Target);

    // Arrow from the source to the spot, between their outlines.
    const size_t middle = spot.stroke.points.size() / 2;
    const ImVec2 target = view.toScreen(toImage(spot.stroke.points[middle]));
    const ImVec2 source = view.toScreen(toImage(spot.stroke.points[middle] + spot.sourceOffset));

    const float radius = spot.stroke.radius * _imageHeight * view.zoom;
    const float length = distance(source, target);
    const float head = 7.0f * scale;

    if (length < 2.0f * radius + 2.0f * head) {
        return;
    }

    const ImVec2 direction((target.x - source.x) / length, (target.y - source.y) / length);
    const ImVec2 start(source.x + radius * direction.x, source.y + radius * direction.y);
    const ImVec2 end(target.x - radius * direction.x, target.y - radius * direction.y);
    const ImVec2 base(end.x - head * direction.x, end.y - head * direction.y);
    const ImVec2 side(-0.5f * head * direction.y, 0.5f * head * direction.x);

    drawOutlined(IM_COL32(255, 255, 255, 200), [&](ImU32 color, float grow) {
        drawList->AddLine(start, end, color, 1.25f * scale + grow);
        drawList->AddLine(ImVec2(base.x + side.x, base.y + side.y), end, color, 1.25f * scale + grow);
        drawList->AddLine(ImVec2(base.x - side.x, base.y - side.y), end, color, 1.25f * scale + grow);
    });
}
