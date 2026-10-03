#include <app/AppIcon.h>

#include <cmath>


namespace {

// Geometry, relative to the icon size (same values as in generate_icon.py).
constexpr float TileRounding = 0.22f;
constexpr float StarRadius   = 0.40f;

// The outline of the star is a superellipse, |x|^p + |y|^p = 1: the lower
// the exponent, the thinner the points.
constexpr float StarExponent = 0.55f;
constexpr int   StarSegments = 64;

// Colors (same values as in generate_icon.py).
constexpr ImU32 TileColor = IM_COL32( 18,  21,  28, 255);
constexpr ImU32 StarColor = IM_COL32(255, 122,   0, 255);

constexpr float Pi = 3.14159265358979f;


// Signed power: keeps the sign of the value.
float signedPow(float value, float exponent)
{
    return std::copysign(std::pow(std::abs(value), exponent), value);
}

} // namespace


void drawAppIcon(ImDrawList* drawList, const ImVec2& pos, float size)
{
    const ImVec2 min(std::round(pos.x), std::round(pos.y));
    const ImVec2 max(min.x + size, min.y + size);

    // Tile
    drawList->AddRectFilled(min, max, TileColor, TileRounding * size);

    // Star
    const ImVec2 center(min.x + 0.5f * size, min.y + 0.5f * size);
    const float radius = StarRadius * size;
    ImVec2 points[StarSegments];

    for (int i = 0; i < StarSegments; i++) {
        const float angle = 2.f * Pi * (float)i / (float)StarSegments;

        points[i] = ImVec2(
            center.x + radius * signedPow(std::cos(angle), 2.f / StarExponent),
            center.y + radius * signedPow(std::sin(angle), 2.f / StarExponent)
        );
    }

    drawList->AddConcavePolyFilled(points, StarSegments, StarColor);
}
