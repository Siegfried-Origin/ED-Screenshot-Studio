#include <app/CompositionGrid.h>

#include <cmath>
#include <utility>


namespace {

constexpr float Pi = 3.14159265358979f;

// Inverse of the golden ratio
constexpr float InversePhi = 0.61803398875f;


// Lines across the rectangle, at a fraction of its width and of its height.
void drawCross(ImDrawList* drawList, const ImVec2& min, const ImVec2& max, float fraction, ImU32 color)
{
    const float x = min.x + fraction * (max.x - min.x);
    const float y = min.y + fraction * (max.y - min.y);

    drawList->AddLine(ImVec2(x, min.y), ImVec2(x, max.y), color);
    drawList->AddLine(ImVec2(min.x, y), ImVec2(max.x, y), color);
}


// Golden rectangle divided into squares, each one with a quarter of circle.
// It is stretched when the rectangle has another ratio.
void drawGoldenSpiral(ImDrawList* drawList, int orientation, const ImVec2& min, const ImVec2& max, ImU32 color)
{
    constexpr int SquareCount = 10;
    constexpr int ArcSegmentCount = 24;

    const float width  = max.x - min.x;
    const float height = max.y - min.y;

    // The spiral is computed for a landscape rectangle, in [0, 1] x [0, 1].
    auto toScreen = [&](float x, float y) {
        if (height > width) {
            std::swap(x, y);
        }

        if (orientation & 1) { x = 1.0f - x; }
        if (orientation & 2) { y = 1.0f - y; }

        return ImVec2(min.x + x * width, min.y + y * height);
    };

    const float scale = ImGui::GetStyle().FontScaleDpi;

    // Rectangle left to divide. The squares are taken from its left, top,
    // right then bottom.
    float left = 0.0f, top = 0.0f, right = 1.0f, bottom = 1.0f;

    ImVec2 spiral[SquareCount * ArcSegmentCount + 1];
    int spiralCount = 0;

    for (int i = 0; i < SquareCount; ++i) {
        const float squareWidth  = InversePhi * (right - left);
        const float squareHeight = InversePhi * (bottom - top);

        // Center and radii of the arc
        ImVec2 center;
        ImVec2 radii;

        switch (i % 4) {
            case 0:
                center = ImVec2(left + squareWidth, bottom);
                radii  = ImVec2(squareWidth, bottom - top);
                left   = center.x;
                drawList->AddLine(toScreen(left, top), toScreen(left, bottom), color);
                break;

            case 1:
                center = ImVec2(left, top + squareHeight);
                radii  = ImVec2(right - left, squareHeight);
                top    = center.y;
                drawList->AddLine(toScreen(left, top), toScreen(right, top), color);
                break;

            case 2:
                center = ImVec2(right - squareWidth, top);
                radii  = ImVec2(squareWidth, bottom - top);
                right  = center.x;
                drawList->AddLine(toScreen(right, top), toScreen(right, bottom), color);
                break;

            case 3:
                center = ImVec2(right, bottom - squareHeight);
                radii  = ImVec2(right - left, squareHeight);
                bottom = center.y;
                drawList->AddLine(toScreen(left, bottom), toScreen(right, bottom), color);
                break;
        }

        // Each arc starts where the previous one ends.
        for (int j = (i == 0) ? 0 : 1; j <= ArcSegmentCount; ++j) {
            const float angle = Pi + 0.5f * Pi * ((float)i + (float)j / (float)ArcSegmentCount);

            spiral[spiralCount++] = toScreen(center.x + radii.x * std::cos(angle), center.y + radii.y * std::sin(angle));
        }
    }

    drawList->AddPolyline(spiral, spiralCount, color, ImDrawFlags_None, 1.5f * scale);
}

} // namespace


const char* compositionGridName(CompositionGrid grid)
{
    switch (grid) {
        case CompositionGrid::None:         return "None";
        case CompositionGrid::Thirds:       return "Rule of Thirds";
        case CompositionGrid::GoldenRatio:  return "Golden Ratio";
        case CompositionGrid::GoldenSpiral: return "Golden Spiral";
        default:                            return "";
    }
}


void drawCompositionGrid(
    ImDrawList* drawList,
    CompositionGrid grid,
    int orientation,
    const ImVec2& min,
    const ImVec2& max,
    ImU32 color)
{
    switch (grid) {
        case CompositionGrid::Thirds:
            drawCross(drawList, min, max, 1.0f / 3.0f, color);
            drawCross(drawList, min, max, 2.0f / 3.0f, color);
            break;

        case CompositionGrid::GoldenRatio:
            drawCross(drawList, min, max, 1.0f - InversePhi, color);
            drawCross(drawList, min, max, InversePhi, color);
            break;

        case CompositionGrid::GoldenSpiral:
            drawGoldenSpiral(drawList, orientation, min, max, color);
            break;

        default:
            break;
    }
}


void drawAlignmentGrid(ImDrawList* drawList, const ImVec2& min, const ImVec2& max, ImU32 color)
{
    constexpr int Divisions = 9;

    for (int i = 1; i < Divisions; ++i) {
        drawCross(drawList, min, max, (float)i / (float)Divisions, color);
    }
}
