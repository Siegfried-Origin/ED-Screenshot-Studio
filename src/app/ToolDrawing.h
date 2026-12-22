#pragma once

#include <imgui.h>


// Shapes shared by the tools edited on the image. Sizes are in pixels at 100%
// display scale.

// Draws a shape twice: a dark outline, then the shape itself, so it is visible
// over any image. draw receives the color and the extra thickness.
template<typename Draw>
void drawOutlined(ImU32 color, Draw&& draw)
{
    const float scale = ImGui::GetStyle().FontScaleDpi;

    draw(IM_COL32(0, 0, 0, 160), 2.0f * scale);
    draw(color, 0.0f);
}


inline void drawHandle(ImDrawList* drawList, const ImVec2& position, bool highlighted)
{
    const float scale = ImGui::GetStyle().FontScaleDpi;
    const ImU32 color = highlighted ? IM_COL32(255, 170, 0, 255) : IM_COL32(255, 255, 255, 255);

    drawOutlined(color, [&](ImU32 passColor, float grow) {
        drawList->AddCircleFilled(position, 5.0f * scale + 0.5f * grow, passColor);
    });
}


// Circle of a brush, with the limit of its soft edge. radius is in screen
// pixels, feather is the part of it used by the soft edge.
inline void drawBrushCircle(ImDrawList* drawList, const ImVec2& center, float radius, float feather)
{
    const float scale = ImGui::GetStyle().FontScaleDpi;

    radius = (radius > 1.0f) ? radius : 1.0f;

    drawOutlined(IM_COL32(255, 255, 255, 255), [&](ImU32 color, float grow) {
        drawList->AddCircle(center, radius, color, 0, 1.25f * scale + grow);
    });

    if (feather > 0.0f && feather < 1.0f) {
        drawList->AddCircle(center, radius * (1.0f - feather), IM_COL32(255, 255, 255, 110), 0, 1.0f * scale);
    }
}
