#pragma once

#include <imgui.h>


// Guides drawn over the crop rectangle, to compose the image.
enum class CompositionGrid : int
{
    None = 0,
    Thirds,
    GoldenRatio,
    GoldenSpiral
};

constexpr int CompositionGridCount = (int)CompositionGrid::GoldenSpiral + 1;

const char* compositionGridName(CompositionGrid grid);

// Corners the golden spiral can start from.
constexpr int CompositionGridOrientations = 4;

// Draws the guides stretched to a rectangle of the screen. orientation: in
// [0, CompositionGridOrientations), only used by the spiral.
void drawCompositionGrid(
    ImDrawList* drawList,
    CompositionGrid grid,
    int orientation,
    const ImVec2& min,
    const ImVec2& max,
    ImU32 color
);

// Draws a regular grid, to align the image while it is rotated.
void drawAlignmentGrid(ImDrawList* drawList, const ImVec2& min, const ImVec2& max, ImU32 color);
