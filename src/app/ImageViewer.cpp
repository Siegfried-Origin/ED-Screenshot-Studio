#include <app/ImageViewer.h>
#include <app/ToolDrawing.h>
#include <app/Translation.h>
#include <app/Widgets.h>

#include <fonts/IconsMaterialDesign.h>

#include <algorithm>
#include <cmath>
#include <cstdio>


namespace {

constexpr float Pi = 3.14159265358979f;

ImVec2 operator+(const ImVec2& a, const ImVec2& b) { return ImVec2(a.x + b.x, a.y + b.y); }
ImVec2 operator-(const ImVec2& a, const ImVec2& b) { return ImVec2(a.x - b.x, a.y - b.y); }
ImVec2 operator*(const ImVec2& a, float s)         { return ImVec2(a.x * s, a.y * s); }

ImVec2 lerp(const ImVec2& a, const ImVec2& b, float t)
{
    return ImVec2(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t);
}

struct RatioPreset
{
    const char* name;
    float x;
    float y;
};

// x = 0: original image ratio, x < 0: custom, y = 0: unconstrained.
constexpr RatioPreset RatioPresets[] = {
    { "Original",      0.0f,  1.0f },
    { "1:1",           1.0f,  1.0f },
    { "5:4",           5.0f,  4.0f },
    { "4:3",           4.0f,  3.0f },
    { "3:2",           3.0f,  2.0f },
    { "16:10",        16.0f, 10.0f },
    { "16:9",         16.0f,  9.0f },
    { "21:9",         21.0f,  9.0f },
    { "Custom",       -1.0f,  1.0f },
    { "Unconstrained", 1.0f,  0.0f },
};

constexpr int RatioPresetCount = (int)(sizeof(RatioPresets) / sizeof(RatioPresets[0]));
constexpr int RatioPresetCustom = RatioPresetCount - 2;

// Draws a curved double arrow centered on the mouse position, bending around
// the rotation pivot (Lightroom-like rotation cursor).
void drawRotateCursor(ImDrawList* drawList, const ImVec2& mouse, const ImVec2& pivot)
{
    ImVec2 dir = mouse - pivot;
    const float len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
    dir = (len > 1e-3f) ? dir * (1.0f / len) : ImVec2(1.0f, 0.0f);

    // Sizes are in pixels at 100% display scale.
    const float scale = ImGui::GetStyle().FontScaleDpi;

    // Arc whose middle point is the mouse position, concave toward the pivot.
    const float radius = 11.0f * scale;
    const float span   = 0.9f;
    const float mid    = std::atan2(dir.y, dir.x);
    const ImVec2 center = mouse - dir * radius;

    const ImU32 colors[2]    = { IM_COL32(0, 0, 0, 255), IM_COL32(255, 255, 255, 255) };
    const float thickness[2] = { 4.0f * scale, 1.75f * scale };
    const float headSize[2]  = { 6.5f * scale, 4.5f * scale };

    // Black outline pass, then white pass.
    for (int pass = 0; pass < 2; ++pass) {
        drawList->PathArcTo(center, radius, mid - span, mid + span, 16);
        drawList->PathStroke(colors[pass], 0, thickness[pass]);

        for (int end = -1; end <= 1; end += 2) {
            const float a = mid + (float)end * span;
            const ImVec2 radial(std::cos(a), std::sin(a));
            const ImVec2 tangent = ImVec2(-radial.y, radial.x) * (float)end;
            const ImVec2 p = center + radial * radius;
            const float hs = headSize[pass];

            drawList->AddTriangleFilled(
                p + tangent * hs,
                p + radial * hs - tangent * (0.25f * hs),
                p - radial * hs - tangent * (0.25f * hs),
                colors[pass]
            );
        }
    }
}


// Draws a hand centered on the mouse position (panning cursor): open when
// the view can be panned, closed, its fingers retracted, while it is panned.
//
// Its proportions and its thin outline follow the hand of the system link
// cursor.
void drawPanCursor(ImDrawList* drawList, const ImVec2& mouse, bool grabbing)
{
    // Sizes are in pixels at 100% display scale, positions are relative to
    // the mouse position.
    const float scale = ImGui::GetStyle().FontScaleDpi;

    const float outline = 1.0f;

    // Fingers, from the index to the little finger. They are narrower than
    // their pitch: the outline showing in between separates them evenly,
    // from their tip down to the palm.
    const float fingerWidth = 2.0f;
    const float fingerPitch = 3.0f;
    const float fingersLeft = -5.0f;

    // Top of each finger.
    const float fingerTopOpen[4]   = { -9.0f, -10.0f, -9.0f, -7.0f };
    const float fingerTopClosed[4] = { -4.0f,  -5.0f, -5.0f, -4.0f };
    const float* fingerTop = grabbing ? fingerTopClosed : fingerTopOpen;

    // Palm, as wide as the fingers so its sides continue theirs, narrowing
    // down to its flat bottom. Clockwise from its top left corner.
    const float palmTop = -1.0f;
    const ImVec2 palm[] = {
        ImVec2(-5.0f, palmTop), ImVec2( 6.0f, palmTop),
        ImVec2( 6.0f, 4.0f),    ImVec2( 4.5f, 7.0f),
        ImVec2(-1.5f, 7.0f),    ImVec2(-5.0f, 3.0f)
    };
    constexpr int palmCount = (int)(sizeof(palm) / sizeof(palm[0]));

    // Thumb, from inside the palm to its left: tucked in when grabbing.
    const float thumbRadius = 1.0f;
    const ImVec2 thumbBase(-3.5f, 3.0f);
    const ImVec2 thumbTip = grabbing ? ImVec2(-6.5f, 0.5f) : ImVec2(-8.0f, -1.0f);

    auto toScreen = [&](const ImVec2& p) {
        return mouse + p * scale;
    };

    // Filled segment with round ends, as a single shape.
    auto addCapsule = [&](const ImVec2& from, const ImVec2& to, float radius, ImU32 color) {
        const ImVec2 a = toScreen(from);
        const ImVec2 b = toScreen(to);
        const float angle = std::atan2(b.y - a.y, b.x - a.x);

        drawList->PathArcTo(b, radius * scale, angle - 0.5f * Pi, angle + 0.5f * Pi);
        drawList->PathArcTo(a, radius * scale, angle + 0.5f * Pi, angle + 1.5f * Pi);
        drawList->PathFillConvex(color);
    };

    ImVec2 palmScreen[palmCount];

    for (int i = 0; i < palmCount; ++i) {
        palmScreen[i] = toScreen(palm[i]);
    }

    // Black outline pass (same shapes, grown), then white pass.
    for (int pass = 0; pass < 2; ++pass) {
        const ImU32 color = (pass == 0) ? IM_COL32(0, 0, 0, 255) : IM_COL32(255, 255, 255, 255);
        const float grow  = (pass == 0) ? outline : 0.0f;

        // The fingers end inside the palm, which hides their round bottom.
        for (int i = 0; i < 4; ++i) {
            const float left = fingersLeft + (float)i * fingerPitch;

            drawList->AddRectFilled(
                toScreen(ImVec2(left - grow, fingerTop[i] - grow)),
                toScreen(ImVec2(left + fingerWidth + grow, palmTop + fingerWidth)),
                color, (0.5f * fingerWidth + grow) * scale
            );
        }

        // The palm is grown by stroking its border.
        drawList->AddConcavePolyFilled(palmScreen, palmCount, color);

        if (grow > 0.0f) {
            drawList->AddPolyline(palmScreen, palmCount, color, ImDrawFlags_Closed, 2.0f * grow * scale);
        }

        addCapsule(thumbBase, thumbTip, thumbRadius + grow, color);
    }
}


// Draws a crosshair centered on the mouse position (focus picking and
// straightening cursor).
void drawCrosshairCursor(ImDrawList* drawList, const ImVec2& mouse)
{
    const float scale = ImGui::GetStyle().FontScaleDpi;

    // Arms from the gap around the center to their end.
    const float gap = 3.0f * scale;
    const float length = 10.0f * scale;

    const ImVec2 dirs[4] = {
        ImVec2(1.0f, 0.0f), ImVec2(-1.0f, 0.0f), ImVec2(0.0f, 1.0f), ImVec2(0.0f, -1.0f)
    };

    // Black outline pass, then white pass.
    for (int pass = 0; pass < 2; ++pass) {
        const ImU32 color = (pass == 0) ? IM_COL32(0, 0, 0, 255) : IM_COL32(255, 255, 255, 255);
        const float thickness = ((pass == 0) ? 3.5f : 1.5f) * scale;
        const float grow = (pass == 0) ? 1.0f * scale : 0.0f;

        for (const ImVec2& dir : dirs) {
            drawList->AddLine(mouse + dir * (gap - grow), mouse + dir * (length + grow), color, thickness);
        }
    }
}


// Draws the rotation angle next to the mouse position.
void drawAngleLabel(ImDrawList* drawList, const ImVec2& mouse, float angle)
{
    char label[32];
    snprintf(label, sizeof(label), "%.1f deg", angle);

    const float scale = ImGui::GetStyle().FontScaleDpi;
    const ImVec2 textPos = mouse + ImVec2(18.0f, 14.0f) * scale;
    const ImVec2 textSize = ImGui::CalcTextSize(label);

    drawList->AddRectFilled(
        textPos - ImVec2(4.0f, 2.0f) * scale,
        textPos + textSize + ImVec2(4.0f, 2.0f) * scale,
        IM_COL32(0, 0, 0, 180), 3.0f * scale
    );
    drawList->AddText(textPos, IM_COL32(255, 255, 255, 255), label);
}


// Draws the focus point marker: corner brackets around the point, like an
// autofocus point in a camera viewfinder.
void drawFocusMarker(ImDrawList* drawList, const ImVec2& center)
{
    const float scale = ImGui::GetStyle().FontScaleDpi;

    const float half = 14.0f * scale;
    const float bracket = 6.0f * scale;

    const ImVec2 corners[4] = {
        ImVec2(-1.0f, -1.0f), ImVec2(1.0f, -1.0f), ImVec2(1.0f, 1.0f), ImVec2(-1.0f, 1.0f)
    };

    for (int pass = 0; pass < 2; ++pass) {
        const ImU32 color = (pass == 0) ? IM_COL32(0, 0, 0, 160) : IM_COL32(255, 170, 0, 255);
        const float thickness = ((pass == 0) ? 4.0f : 2.0f) * scale;

        for (const ImVec2& corner : corners) {
            const ImVec2 p = center + corner * half;

            const ImVec2 points[3] = {
                p - ImVec2(corner.x * bracket, 0.0f),
                p,
                p - ImVec2(0.0f, corner.y * bracket)
            };

            drawList->AddPolyline(points, 3, color, ImDrawFlags_None, thickness);
        }

        drawList->AddCircleFilled(center, ((pass == 0) ? 3.0f : 2.0f) * scale, color);
    }
}


// Checkerboard fixed to the screen, over the part of the image in the clip
// rectangle.
void drawCheckerboard(ImDrawList* drawList, const ImVec2 (&quad)[4])
{
    const float size = std::round(8.0f * ImGui::GetStyle().FontScaleDpi);

    const ImVec2 clipMin = drawList->GetClipRectMin();
    const ImVec2 clipMax = drawList->GetClipRectMax();

    ImVec2 min = quad[0];
    ImVec2 max = quad[0];

    for (const ImVec2& p : quad) {
        min = ImVec2(std::min(min.x, p.x), std::min(min.y, p.y));
        max = ImVec2(std::max(max.x, p.x), std::max(max.y, p.y));
    }

    min = ImVec2(std::max(min.x, clipMin.x), std::max(min.y, clipMin.y));
    max = ImVec2(std::min(max.x, clipMax.x), std::min(max.y, clipMax.y));

    drawList->AddQuadFilled(quad[0], quad[1], quad[2], quad[3], IM_COL32(150, 150, 150, 255));

    // The image can be rotated: only keep the squares inside of it.
    const auto inside = [&](const ImVec2& p) {
        for (int i = 0; i < 4; ++i) {
            const ImVec2 edge = quad[(i + 1) % 4] - quad[i];
            const ImVec2 v = p - quad[i];

            if (edge.x * v.y - edge.y * v.x < 0.0f) {
                return false;
            }
        }

        return true;
    };

    const int columns = (int)std::ceil((max.x - min.x) / size);
    const int rows    = (int)std::ceil((max.y - min.y) / size);

    for (int y = 0; y < rows; ++y) {
        for (int x = y % 2; x < columns; x += 2) {
            const ImVec2 squareMin = min + ImVec2((float)x, (float)y) * size;
            const ImVec2 squareMax(std::min(squareMin.x + size, max.x), std::min(squareMin.y + size, max.y));

            if (inside((squareMin + squareMax) * 0.5f)) {
                drawList->AddRectFilled(squareMin, squareMax, IM_COL32(100, 100, 100, 255));
            }
        }
    }
}

} // namespace


// ----------------------------------------------------------------------------
// CropGeometry
// ----------------------------------------------------------------------------

void ImageViewer::CropGeometry::rotation(float& c, float& s) const
{
    const float a = angle * Pi / 180.0f;
    c = std::cos(a);
    s = std::sin(a);

    // cos(a + 90) = -sin(a), sin(a + 90) = cos(a)
    for (int i = 0; i < (quarterTurns & 3); ++i) {
        const float t = c;
        c = -s;
        s = t;
    }
}


ImVec2 ImageViewer::CropGeometry::toImage(const ImVec2& d) const
{
    float c, s;
    rotation(c, s);

    return ImVec2(
        0.5f * imageWidth  + c * d.x + s * d.y,
        0.5f * imageHeight - s * d.x + c * d.y
    );
}


ImVec2 ImageViewer::CropGeometry::toRotated(const ImVec2& p) const
{
    float c, s;
    rotation(c, s);

    const float qx = p.x - 0.5f * imageWidth;
    const float qy = p.y - 0.5f * imageHeight;

    return ImVec2(c * qx - s * qy, s * qx + c * qy);
}


bool ImageViewer::CropGeometry::isIdentity() const
{
    return angle == 0.0f
        && quarterTurns == 0
        && outputWidth()  == (unsigned int)imageWidth
        && outputHeight() == (unsigned int)imageHeight
        && std::abs(min.x + 0.5f * imageWidth)  < 0.5f
        && std::abs(min.y + 0.5f * imageHeight) < 0.5f;
}


unsigned int ImageViewer::CropGeometry::outputWidth() const
{
    return (unsigned int)std::max(1.0f, std::round(max.x - min.x));
}


unsigned int ImageViewer::CropGeometry::outputHeight() const
{
    return (unsigned int)std::max(1.0f, std::round(max.y - min.y));
}


ImVec2 ImageViewer::CropGeometry::outputToImage(unsigned int x, unsigned int y) const
{
    const ImVec2 d(
        min.x + ((float)x + 0.5f) * (max.x - min.x) / (float)outputWidth(),
        min.y + ((float)y + 0.5f) * (max.y - min.y) / (float)outputHeight()
    );

    return toImage(d);
}


// ----------------------------------------------------------------------------
// Crop logic
// ----------------------------------------------------------------------------

int ImageViewer::ratioPresetCount()
{
    return RatioPresetCount;
}


ImageViewer::CropState ImageViewer::cropState() const
{
    return { _crop, _requestedMin, _requestedMax, _ratioPreset, _ratioPortrait, _customRatioX, _customRatioY };
}


void ImageViewer::setCropState(const CropState& state)
{
    const CropGeometry& crop = state.geometry;

    // The crop never exceeds the diagonal of the image, whatever its angle.
    const float width  = crop.max.x - crop.min.x;
    const float height = crop.max.y - crop.min.y;
    const float maxSize = std::hypot(_crop.imageWidth, _crop.imageHeight) + 1.0f;

    if (crop.imageWidth != _crop.imageWidth || crop.imageHeight != _crop.imageHeight ||
        width <= 0.0f || height <= 0.0f || width > maxSize || height > maxSize) {
        return;
    }

    // Fit the view again when the displayed content changes.
    if (crop.min.x != _crop.min.x || crop.min.y != _crop.min.y ||
        crop.max.x != _crop.max.x || crop.max.y != _crop.max.y ||
        crop.angle != _crop.angle || crop.quarterTurns != _crop.quarterTurns) {
        _viewFitting = true;
    }

    _crop = crop;
    _requestedMin = state.requestedMin;
    _requestedMax = state.requestedMax;
    _ratioPreset = state.ratioPreset;
    _ratioPortrait = state.ratioPortrait;
    _customRatioX = state.customRatioX;
    _customRatioY = state.customRatioY;

    _dragMode = DragMode::None;
}


void ImageViewer::resetCrop(float imageWidth, float imageHeight)
{
    _crop.imageWidth  = imageWidth;
    _crop.imageHeight = imageHeight;
    _crop.angle = 0.0f;
    _crop.quarterTurns = 0;
    _crop.min = ImVec2(-0.5f * imageWidth, -0.5f * imageHeight);
    _crop.max = ImVec2( 0.5f * imageWidth,  0.5f * imageHeight);

    _requestedMin = _crop.min;
    _requestedMax = _crop.max;

    applyAspectRatio();
}


float ImageViewer::aspectRatio() const
{
    const RatioPreset& preset = RatioPresets[_ratioPreset];

    if (preset.y == 0.0f) {
        return 0.0f;
    }

    if (preset.x == 0.0f) {
        // Original ratio: orientation is that of the image itself.
        return _crop.orientedWidth() / std::max(_crop.orientedHeight(), 1.0f);
    }

    float r = (preset.x < 0.0f)
        ? std::max(_customRatioX, 0.01f) / std::max(_customRatioY, 0.01f)
        : preset.x / preset.y;

    if (preset.x > 0.0f && _ratioPortrait) {
        r = 1.0f / r;
    }

    return r;
}


void ImageViewer::applyAspectRatio()
{
    const float r = aspectRatio();

    if (r <= 0.0f) {
        return;
    }

    const float W = _crop.orientedWidth();
    const float H = _crop.orientedHeight();

    float w = W;
    float h = H;

    if (W / H > r) { w = H * r; }
    else           { h = W / r; }

    _requestedMin = ImVec2(-0.5f * w, -0.5f * h);
    _requestedMax = ImVec2( 0.5f * w,  0.5f * h);

    _crop.min = _requestedMin;
    _crop.max = _requestedMax;
    constrainCrop();
}


void ImageViewer::approachCropUniform(const ImVec2& targetMin, const ImVec2& targetMax)
{
    if (cropFits(targetMin, targetMax)) {
        _crop.min = targetMin;
        _crop.max = targetMax;
        return;
    }

    float lo = 0.0f;
    float hi = 1.0f;

    for (int i = 0; i < 20; ++i) {
        const float t = 0.5f * (lo + hi);

        if (cropFits(lerp(_crop.min, targetMin, t), lerp(_crop.max, targetMax, t))) {
            lo = t;
        }
        else {
            hi = t;
        }
    }

    const ImVec2 newMin = lerp(_crop.min, targetMin, lo);
    const ImVec2 newMax = lerp(_crop.max, targetMax, lo);

    _crop.min = newMin;
    _crop.max = newMax;
}


void ImageViewer::setCropMode(bool enabled)
{
    if (enabled) {
        _focusPickMode = false;
    }

    if (_cropMode != enabled) {
        _cropMode = enabled;
        _straightenMode = false;
        _dragMode = DragMode::None;

        // The displayed content changes: fit it again.
        _viewFitting = true;
    }
}


void ImageViewer::setFocusPickMode(bool enabled)
{
    if (enabled) {
        setCropMode(false);
    }

    _focusPickMode = enabled;
    _dragMode = DragMode::None;
}


void ImageViewer::setTool(ViewerTool* tool)
{
    if (_tool != tool) {
        _tool = tool;

        if (_dragMode == DragMode::Tool) {
            _dragMode = DragMode::None;
        }
    }
}


bool ImageViewer::takeFocusPick(ImVec2& imagePoint)
{
    if (!_hasFocusPick) {
        return false;
    }

    imagePoint = _focusPick;
    _hasFocusPick = false;

    return true;
}


void ImageViewer::resetCrop()
{
    resetCrop(_crop.imageWidth, _crop.imageHeight);
    _viewFitting = true;
}


void ImageViewer::rotate90(bool clockwise)
{
    if (_crop.imageWidth <= 0.0f || _crop.imageHeight <= 0.0f) {
        return;
    }

    _dragMode = DragMode::None;
    _crop.quarterTurns = (_crop.quarterTurns + (clockwise ? 1 : 3)) & 3;

    // Rotated space turns with the image: a clockwise quarter turn maps
    // (x, y) to (-y, x).
    auto rotateRect = [clockwise](ImVec2& mn, ImVec2& mx) {
        const ImVec2 oldMin = mn;
        const ImVec2 oldMax = mx;

        if (clockwise) {
            mn = ImVec2(-oldMax.y, oldMin.x);
            mx = ImVec2(-oldMin.y, oldMax.x);
        }
        else {
            mn = ImVec2(oldMin.y, -oldMax.x);
            mx = ImVec2(oldMax.y, -oldMin.x);
        }
    };

    rotateRect(_crop.min, _crop.max);
    rotateRect(_requestedMin, _requestedMax);

    // The aspect ratio constraint follows the crop orientation.
    const RatioPreset& preset = RatioPresets[_ratioPreset];

    if (preset.x > 0.0f && preset.y > 0.0f && preset.x != preset.y) {
        _ratioPortrait = !_ratioPortrait;
    }
    else if (_ratioPreset == RatioPresetCustom) {
        std::swap(_customRatioX, _customRatioY);
    }

    constrainCrop();
    _viewFitting = true;
}


void ImageViewer::setAngle(float angle)
{
    _crop.angle = std::clamp(angle, -MaxAngle, MaxAngle);
    _crop.min = _requestedMin;
    _crop.max = _requestedMax;
    constrainCrop();
}


float ImageViewer::straightenedAngle(const ImVec2& mouse) const
{
    const ImVec2 line = mouse - _dragStartMouse;

    if (std::hypot(line.x, line.y) < MinStraightenLength * ImGui::GetStyle().FontScaleDpi) {
        return _crop.angle;
    }

    // Always in [-45, 45]: the line is then along one of the axes.
    return std::remainder(_crop.angle - std::atan2(line.y, line.x) * 180.0f / Pi, 90.0f);
}


void ImageViewer::nextCompositionGrid()
{
    _compositionGrid = (CompositionGrid)(((int)_compositionGrid + 1) % CompositionGridCount);
}


void ImageViewer::flipCompositionGrid()
{
    _compositionGridOrientation = (_compositionGridOrientation + 1) % CompositionGridOrientations;
}


bool ImageViewer::cropFits(const ImVec2& min, const ImVec2& max) const
{
    const float eps = 1e-3f;

    const ImVec2 corners[4] = {
        ImVec2(min.x, min.y), ImVec2(max.x, min.y),
        ImVec2(max.x, max.y), ImVec2(min.x, max.y)
    };

    for (const ImVec2& corner : corners) {
        const ImVec2 p = _crop.toImage(corner);

        if (p.x < -eps || p.x > _crop.imageWidth  + eps ||
            p.y < -eps || p.y > _crop.imageHeight + eps) {
            return false;
        }
    }

    return true;
}


void ImageViewer::approachCrop(const ImVec2& targetMin, const ImVec2& targetMax)
{
    // Handle each axis separately so the crop can slide along an image
    // border instead of getting stuck.
    for (int axis = 0; axis < 2; ++axis) {
        ImVec2 mn = _crop.min;
        ImVec2 mx = _crop.max;

        if (axis == 0) { mn.x = targetMin.x; mx.x = targetMax.x; }
        else           { mn.y = targetMin.y; mx.y = targetMax.y; }

        if (cropFits(mn, mx)) {
            _crop.min = mn;
            _crop.max = mx;
            continue;
        }

        // Bisection toward the furthest feasible position.
        float lo = 0.0f;
        float hi = 1.0f;

        for (int i = 0; i < 20; ++i) {
            const float t = 0.5f * (lo + hi);

            if (cropFits(lerp(_crop.min, mn, t), lerp(_crop.max, mx, t))) {
                lo = t;
            }
            else {
                hi = t;
            }
        }

        const ImVec2 newMin = lerp(_crop.min, mn, lo);
        const ImVec2 newMax = lerp(_crop.max, mx, lo);

        _crop.min = newMin;
        _crop.max = newMax;
    }
}


void ImageViewer::constrainCrop()
{
    const float W = _crop.imageWidth;
    const float H = _crop.imageHeight;

    ImVec2 center = (_crop.min + _crop.max) * 0.5f;
    ImVec2 half   = (_crop.max - _crop.min) * 0.5f;

    // Bring the center inside the image (with a small margin).
    const float margin = 0.5f * MinCropSize;
    ImVec2 pc = _crop.toImage(center);
    pc.x = std::clamp(pc.x, std::min(margin, 0.5f * W), std::max(W - margin, 0.5f * W));
    pc.y = std::clamp(pc.y, std::min(margin, 0.5f * H), std::max(H - margin, 0.5f * H));
    center = _crop.toRotated(pc);

    // Each corner in image space is pc + s * B: find the largest s <= 1 for
    // which all corners stay within [0, W] x [0, H].
    float c, s;
    _crop.rotation(c, s);

    float scale = 1.0f;

    for (int sy = -1; sy <= 1; sy += 2) {
        for (int sx = -1; sx <= 1; sx += 2) {
            const float dx = (float)sx * half.x;
            const float dy = (float)sy * half.y;

            const ImVec2 B(c * dx + s * dy, -s * dx + c * dy);

            if (B.x > 0.0f) scale = std::min(scale, (W - pc.x) / B.x);
            if (B.x < 0.0f) scale = std::min(scale, pc.x / -B.x);
            if (B.y > 0.0f) scale = std::min(scale, (H - pc.y) / B.y);
            if (B.y < 0.0f) scale = std::min(scale, pc.y / -B.y);
        }
    }

    scale = std::max(scale, 0.0f);
    half = half * scale;

    _crop.min = center - half;
    _crop.max = center + half;
}


// ----------------------------------------------------------------------------
// View
// ----------------------------------------------------------------------------

void ImageViewer::contentBounds(ImVec2& min, ImVec2& max) const
{
    if (_cropMode) {
        // Bounding box of the rotated image.
        float c, s;
        _crop.rotation(c, s);
        c = std::abs(c);
        s = std::abs(s);

        const float hw = 0.5f * (c * _crop.imageWidth + s * _crop.imageHeight);
        const float hh = 0.5f * (s * _crop.imageWidth + c * _crop.imageHeight);

        min = ImVec2(-hw, -hh);
        max = ImVec2( hw,  hh);
    }
    else {
        min = _crop.min;
        max = _crop.max;
    }
}


void ImageViewer::fitToCanvas(const ImVec2& canvasSize, const ImVec2& contentSize)
{
    const float padding = _cropMode ? CropModePadding * ImGui::GetStyle().FontScaleDpi : 0.0f;

    _viewZoom = std::min(
        std::max(canvasSize.x - 2.0f * padding, 1.0f) / contentSize.x,
        std::max(canvasSize.y - 2.0f * padding, 1.0f) / contentSize.y
    );

    _viewOffset = ImVec2(
        0.5f * (canvasSize.x - contentSize.x * _viewZoom),
        0.5f * (canvasSize.y - contentSize.y * _viewZoom)
    );
}


void ImageViewer::zoomAbout(const ImVec2& canvasPoint, float zoom, const ImVec2& contentSize)
{
    const float minZoom = _viewMinImageSize / std::max(contentSize.x, contentSize.y);

    const float newZoom = std::clamp(
        zoom,
        std::min(minZoom, _viewMaxZoom),
        _viewMaxZoom
    );

    const float zoomFactor = newZoom / _viewZoom;

    _viewOffset.x = canvasPoint.x - (canvasPoint.x - _viewOffset.x) * zoomFactor;
    _viewOffset.y = canvasPoint.y - (canvasPoint.y - _viewOffset.y) * zoomFactor;

    _viewZoom = newZoom;
    _viewFitting = false;
}


void ImageViewer::clampView(const ImVec2& canvasSize, const ImVec2& contentSize)
{
    if (canvasSize.x <= 0.0f || canvasSize.y <= 0.0f) {
        return;
    }

    const float minZoom =
        _viewMinImageSize / std::max(contentSize.x, contentSize.y);

    _viewZoom = std::clamp(
        _viewZoom,
        std::min(minZoom, _viewMaxZoom),
        _viewMaxZoom
    );

    // Per axis:
    // - If the content fits in the canvas, it is centered.
    // - Otherwise its borders cannot enter the canvas, so the content can
    //   never be "lost" out of view.
    auto clampAxis = [](float offset, float size, float canvas) {
        if (size <= canvas) {
            return 0.5f * (canvas - size);
        }

        return std::clamp(offset, canvas - size, 0.0f);
    };

    _viewOffset.x = clampAxis(_viewOffset.x, contentSize.x * _viewZoom, canvasSize.x);
    _viewOffset.y = clampAxis(_viewOffset.y, contentSize.y * _viewZoom, canvasSize.y);
}


// ----------------------------------------------------------------------------
// Rendering & interaction
// ----------------------------------------------------------------------------

int ImageViewer::hitTestCrop(const ImVec2& mouse, const ImVec2& cropMin, const ImVec2& cropMax) const
{
    const float dl = std::abs(mouse.x - cropMin.x);
    const float dr = std::abs(mouse.x - cropMax.x);
    const float dt = std::abs(mouse.y - cropMin.y);
    const float db = std::abs(mouse.y - cropMax.y);

    // Closest side on one axis when within the given distance, 0 otherwise.
    auto nearest = [](float dMin, float dMax, float distance, int handleMin, int handleMax) {
        if (std::min(dMin, dMax) >= distance) {
            return 0;
        }
        return (dMin <= dMax) ? handleMin : handleMax;
    };

    // Grab distances follow the display scale, as the handles.
    const float scale = ImGui::GetStyle().FontScaleDpi;

    // Corners have a larger grab area than edges.
    const int cornerX = nearest(dl, dr, CornerGrabDistance * scale, HandleLeft, HandleRight);
    const int cornerY = nearest(dt, db, CornerGrabDistance * scale, HandleTop, HandleBottom);

    if (cornerX != 0 && cornerY != 0) {
        return cornerX | cornerY;
    }

    const float e = EdgeGrabDistance * scale;
    const bool inX = mouse.x > cropMin.x - e && mouse.x < cropMax.x + e;
    const bool inY = mouse.y > cropMin.y - e && mouse.y < cropMax.y + e;

    const int edgeX = inY ? nearest(dl, dr, e, HandleLeft, HandleRight) : 0;
    const int edgeY = inX ? nearest(dt, db, e, HandleTop, HandleBottom) : 0;

    if (edgeX != 0 || edgeY != 0) {
        return edgeX | edgeY;
    }

    if (mouse.x >= cropMin.x && mouse.x <= cropMax.x &&
        mouse.y >= cropMin.y && mouse.y <= cropMax.y) {
        return 0;
    }

    return -1;
}


void ImageViewer::drawCropOverlay(
    ImDrawList* drawList,
    const ImVec2& canvasMin,
    const ImVec2& canvasMax,
    const ImVec2& cropMin,
    const ImVec2& cropMax) const
{
    const ImU32 shade  = IM_COL32(0, 0, 0, 150);
    const ImU32 border = IM_COL32(255, 255, 255, 230);
    const ImU32 grid   = IM_COL32(255, 255, 255, 90);

    // Darken everything outside the crop.
    drawList->AddRectFilled(canvasMin, ImVec2(canvasMax.x, cropMin.y), shade);
    drawList->AddRectFilled(ImVec2(canvasMin.x, cropMax.y), canvasMax, shade);
    drawList->AddRectFilled(ImVec2(canvasMin.x, cropMin.y), ImVec2(cropMin.x, cropMax.y), shade);
    drawList->AddRectFilled(ImVec2(cropMax.x, cropMin.y), ImVec2(canvasMax.x, cropMax.y), shade);

    // Composition guides, replaced by a finer grid while rotating to help
    // straighten.
    if (_dragMode == DragMode::Rotate) {
        drawAlignmentGrid(drawList, cropMin, cropMax, grid);
    }
    else {
        drawCompositionGrid(drawList, _compositionGrid, _compositionGridOrientation, cropMin, cropMax, grid);
    }

    // Sizes are in pixels at 100% display scale.
    const float scale = ImGui::GetStyle().FontScaleDpi;

    drawList->AddRect(cropMin, cropMax, border, 0.0f, 0, 1.5f * scale);

    // Corner handles (L-shaped) and edge handles.
    const float len = 18.0f * scale;
    const float thick = 4.0f * scale;
    const ImVec2 corners[4] = {
        cropMin, ImVec2(cropMax.x, cropMin.y), cropMax, ImVec2(cropMin.x, cropMax.y)
    };
    const ImVec2 dirs[4] = {
        ImVec2(1.0f, 1.0f), ImVec2(-1.0f, 1.0f), ImVec2(-1.0f, -1.0f), ImVec2(1.0f, -1.0f)
    };

    for (int i = 0; i < 4; ++i) {
        const ImVec2& p = corners[i];
        drawList->AddLine(p, ImVec2(p.x + dirs[i].x * len, p.y), border, thick);
        drawList->AddLine(p, ImVec2(p.x, p.y + dirs[i].y * len), border, thick);
    }

    const ImVec2 mid = (cropMin + cropMax) * 0.5f;
    const float h = 0.5f * len;

    drawList->AddLine(ImVec2(mid.x - h, cropMin.y), ImVec2(mid.x + h, cropMin.y), border, thick);
    drawList->AddLine(ImVec2(mid.x - h, cropMax.y), ImVec2(mid.x + h, cropMax.y), border, thick);
    drawList->AddLine(ImVec2(cropMin.x, mid.y - h), ImVec2(cropMin.x, mid.y + h), border, thick);
    drawList->AddLine(ImVec2(cropMax.x, mid.y - h), ImVec2(cropMax.x, mid.y + h), border, thick);
}


void ImageViewer::reset(float imageWidth, float imageHeight)
{
    // A new image starts unedited: back to the original aspect ratio.
    _ratioPreset = 0;
    _ratioPortrait = false;

    resetCrop(imageWidth, imageHeight);
    _cropMode = false;
    _straightenMode = false;
    _focusPickMode = false;
    _hasFocusPick = false;
    _dragMode = DragMode::None;
    _viewFitting = true;
}


void ImageViewer::draw(ImTextureID texture, float imageWidth, float imageHeight)
{
    if (imageWidth <= 0.0f || imageHeight <= 0.0f) {
        return;
    }

    if (_crop.imageWidth != imageWidth || _crop.imageHeight != imageHeight) {
        reset(imageWidth, imageHeight);
    }

    const ImVec2 canvasPos  = ImGui::GetCursorScreenPos();
    const ImVec2 canvasSize = ImGui::GetContentRegionAvail();

    if (canvasSize.x <= 0.0f || canvasSize.y <= 0.0f) {
        return;
    }

    ImVec2 contentMin, contentMax;
    contentBounds(contentMin, contentMax);
    ImVec2 contentSize = contentMax - contentMin;

    if (_viewFitting && _dragMode != DragMode::Rotate) {
        fitToCanvas(canvasSize, contentSize);
    }
    else if (canvasSize.x != _prevCanvasSize.x || canvasSize.y != _prevCanvasSize.y) {
        // Preserve the same viewport center across canvas resizes.
        _viewOffset.x += 0.5f * (canvasSize.x - _prevCanvasSize.x);
        _viewOffset.y += 0.5f * (canvasSize.y - _prevCanvasSize.y);
    }

    _prevCanvasSize = canvasSize;

    ImGui::InvisibleButton(
        "ViewerCanvas",
        canvasSize,
        ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle
    );

    const bool hovered = ImGui::IsItemHovered();
    const bool active  = ImGui::IsItemActive();
    const ImGuiIO& io = ImGui::GetIO();

    auto toScreen = [&](const ImVec2& d) {
        return ImVec2(
            canvasPos.x + _viewOffset.x + (d.x - contentMin.x) * _viewZoom,
            canvasPos.y + _viewOffset.y + (d.y - contentMin.y) * _viewZoom
        );
    };

    auto toRotated = [&](const ImVec2& screen) {
        return ImVec2(
            contentMin.x + (screen.x - canvasPos.x - _viewOffset.x) / _viewZoom,
            contentMin.y + (screen.y - canvasPos.y - _viewOffset.y) / _viewZoom
        );
    };

    // Whole mapping of the image to the screen, for the tools.
    auto viewTransform = [&]() {
        float c, s;
        _crop.rotation(c, s);

        return ViewTransform{
            toScreen(_crop.toRotated(ImVec2(0.0f, 0.0f))),
            ImVec2( c * _viewZoom, s * _viewZoom),
            ImVec2(-s * _viewZoom, c * _viewZoom),
            _viewZoom
        };
    };

    ViewerTool* const tool = (_cropMode || _focusPickMode) ? nullptr : _tool;

    // ------------------------------------------------------------------------
    // Start of a drag
    // ------------------------------------------------------------------------

    if (ImGui::IsItemActivated()) {
        _dragStartMouse = io.MousePos;
        _dragStartMin = _crop.min;
        _dragStartMax = _crop.max;
        _dragStartAngle = _crop.angle;

        if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) {
            _dragMode = DragMode::Pan;
        }
        else if (_focusPickMode) {
            _dragMode = DragMode::Pick;
        }
        else if (tool && tool->hitTest(viewTransform(), io.MousePos)) {
            _dragMode = DragMode::Tool;
            tool->beginDrag(viewTransform(), io.MousePos);
        }
        else if (!_cropMode) {
            _dragMode = DragMode::Pan;
        }
        else if (_straightenMode || io.KeyCtrl) {
            _dragMode = DragMode::Straighten;
        }
        else {
            const int hit = hitTestCrop(io.MousePos, toScreen(_crop.min), toScreen(_crop.max));

            if (hit > 0) {
                _dragMode = DragMode::Resize;
                _dragHandles = hit;
            }
            else if (hit == 0) {
                _dragMode = DragMode::Move;
            }
            else {
                _dragMode = DragMode::Rotate;
                _rotatePivot = toScreen((_crop.min + _crop.max) * 0.5f);
                _rotateOrigin = _viewOffset - contentMin * _viewZoom;
                _rotateZoom = _viewZoom;
                _dragStartMouseAngle = std::atan2(io.MousePos.y - _rotatePivot.y, io.MousePos.x - _rotatePivot.x);
            }
        }
    }

    if (!active) {
        if (_dragMode == DragMode::Tool && tool) {
            tool->endDrag();
        }
        else if (_dragMode == DragMode::Straighten) {
            const float angle = straightenedAngle(io.MousePos);

            if (angle != _crop.angle) {
                setAngle(angle);
                _straightenMode = false;
            }
        }

        _dragMode = DragMode::None;
    }

    // ------------------------------------------------------------------------
    // Drag handling
    // ------------------------------------------------------------------------

    bool cropChanged = false;

    switch (_dragMode) {
    case DragMode::Pan:
        _viewOffset.x += io.MouseDelta.x;
        _viewOffset.y += io.MouseDelta.y;

        if (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f) {
            _viewFitting = false;
        }
        break;

    case DragMode::Move: {
        const ImVec2 delta = (io.MousePos - _dragStartMouse) * (1.0f / _viewZoom);
        approachCrop(_dragStartMin + delta, _dragStartMax + delta);
        cropChanged = true;
        break;
    }

    case DragMode::Resize: {
        const ImVec2 mouse = toRotated(io.MousePos);
        const float ratio = aspectRatio();
        ImVec2 mn = _dragStartMin;
        ImVec2 mx = _dragStartMax;

        if (ratio > 0.0f) {
            const bool L = _dragHandles & HandleLeft;
            const bool R = _dragHandles & HandleRight;
            const bool T = _dragHandles & HandleTop;
            const bool B = _dragHandles & HandleBottom;
            const bool horizontal = L || R;
            const bool vertical   = T || B;

            // Anchor: opposite side / corner; centered on the free axis for
            // edge handles.
            const ImVec2 center = (mn + mx) * 0.5f;
            const float ax = L ? mx.x : (R ? mn.x : center.x);
            const float ay = T ? mx.y : (B ? mn.y : center.y);

            float w = mx.x - mn.x;
            float h = mx.y - mn.y;

            if (horizontal) w = L ? ax - mouse.x : mouse.x - ax;
            if (vertical)   h = T ? ay - mouse.y : mouse.y - ay;

            if (horizontal && vertical) {
                // Corner: follow the dominant dimension.
                if (w > h * ratio) h = w / ratio;
                else               w = h * ratio;
            }
            else if (horizontal) {
                h = w / ratio;
            }
            else {
                w = h * ratio;
            }

            const float minScale = std::max({ 1.0f, MinCropSize / std::max(w, 1e-3f), MinCropSize / std::max(h, 1e-3f) });
            w = std::max(w, 1e-3f) * minScale;
            h = std::max(h, 1e-3f) * minScale;

            mn.x = L ? ax - w : (R ? ax : ax - 0.5f * w);
            mx.x = mn.x + w;
            mn.y = T ? ay - h : (B ? ay : ay - 0.5f * h);
            mx.y = mn.y + h;

            approachCropUniform(mn, mx);
        }
        else {
            if (_dragHandles & HandleLeft)   mn.x = std::min(mouse.x, mx.x - MinCropSize);
            if (_dragHandles & HandleRight)  mx.x = std::max(mouse.x, mn.x + MinCropSize);
            if (_dragHandles & HandleTop)    mn.y = std::min(mouse.y, mx.y - MinCropSize);
            if (_dragHandles & HandleBottom) mx.y = std::max(mouse.y, mn.y + MinCropSize);

            approachCrop(mn, mx);
        }

        cropChanged = true;
        break;
    }

    case DragMode::Rotate: {
        const float mouseAngle = std::atan2(io.MousePos.y - _rotatePivot.y, io.MousePos.x - _rotatePivot.x);
        float delta = (mouseAngle - _dragStartMouseAngle) * 180.0f / Pi;

        // Unwrap around +/-180 degrees.
        if (delta >  180.0f) delta -= 360.0f;
        if (delta < -180.0f) delta += 360.0f;

        setAngle(_dragStartAngle + delta);
        break;
    }

    case DragMode::Pick: {
        // The focus follows the mouse while the button is held.
        const ImVec2 p = _crop.toImage(toRotated(io.MousePos));

        if (p.x >= 0.0f && p.y >= 0.0f && p.x < imageWidth && p.y < imageHeight &&
            (p.x != _focusPick.x || p.y != _focusPick.y || ImGui::IsItemActivated())) {
            _focusPick = p;
            _hasFocusPick = true;
        }
        break;
    }

    case DragMode::Tool:
        tool->drag(viewTransform(), io.MousePos);
        break;

    default:
        break;
    }

    if (cropChanged) {
        _requestedMin = _crop.min;
        _requestedMax = _crop.max;
    }

    // ------------------------------------------------------------------------
    // Zoom about the cursor
    // ------------------------------------------------------------------------

    contentBounds(contentMin, contentMax);
    contentSize = contentMax - contentMin;

    if (_dragMode == DragMode::Rotate) {
        // Keep the image center and zoom where they were when the rotation
        // started, whatever the rotated bounds are.
        _viewZoom = _rotateZoom;
        _viewOffset = _rotateOrigin + contentMin * _rotateZoom;
    }
    else {
        const bool toolWheel = hovered && tool && io.KeyCtrl && io.MouseWheel != 0.0f &&
            tool->wheel((io.MouseWheel > 0.0f) ? 1 : -1);

        if (hovered && !toolWheel && io.MouseWheel != 0.0f) {
            zoomAbout(io.MousePos - canvasPos, _viewZoom * powf(1.1f, io.MouseWheel), contentSize);
        }

        // Toolbar / menu / shortcut zoom commands, about the canvas center.
        if (_actualPixelsPending) {
            zoomAbout(canvasSize * 0.5f, 1.0f, contentSize);
        }
        else if (_zoomStepsPending != 0) {
            // Next level of the zoom ladder in the requested direction.
            const float level = std::log2(_viewZoom) * (float)ZoomStepsPerOctave;
            const float eps = 1e-3f;
            const float target = (_zoomStepsPending > 0)
                ? std::floor(level + eps) + (float)_zoomStepsPending
                : std::ceil(level - eps) + (float)_zoomStepsPending;

            zoomAbout(canvasSize * 0.5f, std::exp2(target / (float)ZoomStepsPerOctave), contentSize);
        }
    }

    _actualPixelsPending = false;
    _zoomStepsPending = 0;

    if (_dragMode != DragMode::Rotate) {
        clampView(canvasSize, contentSize);
    }

    // ------------------------------------------------------------------------
    // Cursor feedback
    // ------------------------------------------------------------------------

    bool showRotateCursor = false;
    bool showPanCursor = false;
    bool showCrosshairCursor = false;

    // The view can be panned when the image does not fit in the canvas.
    const ImVec2 viewMin = canvasPos + _viewOffset;
    const ImVec2 viewMax = viewMin + contentSize * _viewZoom;
    const bool canPan =
        (viewMax.x - viewMin.x) > canvasSize.x ||
        (viewMax.y - viewMin.y) > canvasSize.y;

    // Outside of the crop mode, a left click on the image pans the view.
    const bool overImage = hovered && ImGui::IsMouseHoveringRect(viewMin, viewMax);
    const bool hoverTool = tool && (_dragMode == DragMode::Tool ||
        (_dragMode == DragMode::None && overImage && tool->hitTest(viewTransform(), io.MousePos)));
    const bool hoverPan = !_cropMode && !_focusPickMode && !hoverTool && _dragMode == DragMode::None && overImage;

    if (_focusPickMode && (_dragMode == DragMode::Pick || (_dragMode == DragMode::None && overImage))) {
        // No system crosshair: hide the cursor and draw our own.
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        showCrosshairCursor = true;
    }
    else if (_cropMode && (_dragMode == DragMode::Straighten ||
        (_dragMode == DragMode::None && overImage && (_straightenMode || io.KeyCtrl)))) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        showCrosshairCursor = true;
    }
    else if (canPan && (_dragMode == DragMode::Pan || hoverPan)) {
        // No system cursor for panning: hide it and draw our own, an open
        // hand which closes while panning.
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        showPanCursor = true;
    }
    else if (_cropMode && (hovered || active)) {
        int handles = -1;

        if (_dragMode == DragMode::Resize)      handles = _dragHandles;
        else if (_dragMode == DragMode::Move)   handles = 0;
        else if (_dragMode == DragMode::None)   handles = hitTestCrop(io.MousePos, toScreen(_crop.min), toScreen(_crop.max));

        if (handles == 0) {
            // Moving the crop rectangle: four arrows, unlike the panning.
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        }
        else if (handles > 0) {
            const bool h = handles & (HandleLeft | HandleRight);
            const bool v = handles & (HandleTop | HandleBottom);
            const bool nwse = handles == (HandleLeft | HandleTop) || handles == (HandleRight | HandleBottom);

            if (h && v)  ImGui::SetMouseCursor(nwse ? ImGuiMouseCursor_ResizeNWSE : ImGuiMouseCursor_ResizeNESW);
            else if (h)  ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            else         ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
        }
        else {
            // No system cursor for rotation: hide it and draw our own.
            ImGui::SetMouseCursor(ImGuiMouseCursor_None);
            showRotateCursor = true;
        }
    }

    // ------------------------------------------------------------------------
    // Drawing
    // ------------------------------------------------------------------------

    const ImVec2 canvasMax = canvasPos + canvasSize;

    const ImVec2 quad[4] = {
        toScreen(_crop.toRotated(ImVec2(0.0f,       0.0f))),
        toScreen(_crop.toRotated(ImVec2(imageWidth, 0.0f))),
        toScreen(_crop.toRotated(ImVec2(imageWidth, imageHeight))),
        toScreen(_crop.toRotated(ImVec2(0.0f,       imageHeight)))
    };

    const ImVec2 cropMin = toScreen(_crop.min);
    const ImVec2 cropMax = toScreen(_crop.max);

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->PushClipRect(canvasPos, canvasMax, true);

    if (!_cropMode) {
        // Only show the cropped area.
        drawList->PushClipRect(cropMin, cropMax, true);
    }

    if (_transparent) {
        drawCheckerboard(drawList, quad);
    }

    drawList->AddImageQuad(
        texture,
        quad[0], quad[1], quad[2], quad[3],
        ImVec2(0.0f, 0.0f), ImVec2(1.0f, 0.0f), ImVec2(1.0f, 1.0f), ImVec2(0.0f, 1.0f)
    );

    if (_focusPickMode) {
        drawFocusMarker(drawList, toScreen(_crop.toRotated(_focusPoint)));
    }

    if (tool) {
        tool->draw(drawList, viewTransform(), io.MousePos, hoverTool);
    }

    if (!_cropMode) {
        drawList->PopClipRect();
    }
    else {
        drawCropOverlay(drawList, canvasPos, canvasMax, cropMin, cropMax);
    }

    if (_dragMode == DragMode::Straighten) {
        drawOutlined(IM_COL32(255, 170, 0, 255), [&](ImU32 color, float grow) {
            drawList->AddLine(_dragStartMouse, io.MousePos, color, 1.75f * ImGui::GetStyle().FontScaleDpi + grow);
        });
    }

    drawList->PopClipRect();

    if (showPanCursor) {
        drawPanCursor(ImGui::GetForegroundDrawList(), io.MousePos, _dragMode == DragMode::Pan);
    }

    if (showCrosshairCursor) {
        drawCrosshairCursor(ImGui::GetForegroundDrawList(), io.MousePos);

        if (_dragMode == DragMode::Straighten) {
            drawAngleLabel(ImGui::GetForegroundDrawList(), io.MousePos, straightenedAngle(io.MousePos));
        }
    }

    if (showRotateCursor) {
        ImDrawList* foreground = ImGui::GetForegroundDrawList();
        const ImVec2 pivot = (_dragMode == DragMode::Rotate) ? _rotatePivot : (cropMin + cropMax) * 0.5f;

        drawRotateCursor(foreground, io.MousePos, pivot);

        if (_dragMode == DragMode::Rotate) {
            drawAngleLabel(foreground, io.MousePos, _crop.angle);
        }
    }
}


void ImageViewer::cropControls()
{
    // Crop options are only shown while editing the crop.
    if (!_cropMode) {
        if (ImGui::Button(trLabel("Crop & Rotate"))) {
            setCropMode(true);
        }
        return;
    }

    if (primaryButton(trLabel("Done"))) {
        setCropMode(false);
    }

    ImGui::SameLine();

    if (ImGui::Button(trLabel("Reset Crop"))) {
        resetCrop();
    }

    float angle = _crop.angle;

    if (sliderWithDefault(trLabel("Angle"), &angle, 0.0f, -MaxAngle, MaxAngle, "%.2f\xc2\xb0")) {
        setAngle(angle);
    }

    if (toggleButton(trLabel(ICON_MD_STRAIGHTEN, "Straighten"), _straightenMode)) {
        setStraightenMode(!_straightenMode);
    }

    itemTooltip(tr("Draw a line along the horizon, or along a vertical, to level the image (Ctrl + drag)"));

    bool ratioChanged = false;

    rowLabel(trLabel("Ratio"));

    if (ImGui::BeginCombo("##Ratio", tr(RatioPresets[_ratioPreset].name))) {
        for (int i = 0; i < RatioPresetCount; ++i) {
            const bool selected = (i == _ratioPreset);

            if (ImGui::Selectable(trLabel(RatioPresets[i].name), selected) && !selected) {
                _ratioPreset = i;
                ratioChanged = true;
            }

            if (selected) {
                ImGui::SetItemDefaultFocus();
            }
        }

        ImGui::EndCombo();
    }

    const RatioPreset& preset = RatioPresets[_ratioPreset];

    if (preset.x > 0.0f && preset.y > 0.0f && preset.x != preset.y) {
        if (checkboxRow(trLabel("Portrait"), &_ratioPortrait)) {
            ratioChanged = true;
        }
    }

    if (_ratioPreset == RatioPresetCustom) {
        float xy[2] = { _customRatioX, _customRatioY };

        rowLabel("X : Y");

        if (ImGui::InputFloat2("##XY", xy, "%.2f")) {
            _customRatioX = std::max(xy[0], 0.01f);
            _customRatioY = std::max(xy[1], 0.01f);
            ratioChanged = true;
        }
    }

    if (ratioChanged) {
        applyAspectRatio();
    }

    rowLabel(trLabel("Grid"));

    if (ImGui::BeginCombo("##Grid", tr(compositionGridName(_compositionGrid)))) {
        for (int i = 0; i < CompositionGridCount; ++i) {
            const CompositionGrid grid = (CompositionGrid)i;

            if (ImGui::Selectable(trLabel(compositionGridName(grid)), grid == _compositionGrid)) {
                _compositionGrid = grid;
            }

            if (grid == _compositionGrid) {
                ImGui::SetItemDefaultFocus();
            }
        }

        ImGui::EndCombo();
    }

    itemTooltip(tr("Composition guides, never exported (O for the next ones)"));

    if (_compositionGrid == CompositionGrid::GoldenSpiral) {
        if (ImGui::Button(trLabel("Flip Spiral"))) {
            flipCompositionGrid();
        }

        itemTooltip(tr("Starts the spiral from the next corner (Shift+O)"));
    }

    ImGui::TextDisabled("%s", tr("Drag the border to resize, inside to move,"));
    ImGui::TextDisabled("%s", tr("outside to rotate. Middle button pans."));
}
