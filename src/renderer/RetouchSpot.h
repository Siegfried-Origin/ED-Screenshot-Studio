#pragma once

#include <renderer/BrushStroke.h>

#include <cstddef>


// Part of the image replaced by another one, to remove a defect.
struct RetouchSpot
{
    // Matches the colors of the copy to the ones around the spot (healing
    // brush), instead of copying the pixels as they are (clone stamp).
    bool heal = true;

    // Replaced area. Strokes never erase here.
    BrushStroke stroke;

    // From the replaced area to the copied one, as a fraction of the image
    // size.
    glm::vec2 sourceOffset = glm::vec2(0.0f);

    bool operator==(const RetouchSpot& other) const
    {
        return heal == other.heal && stroke == other.stroke && sourceOffset == other.sourceOffset;
    }
};

// More would make the edits too slow.
constexpr size_t RetouchSpotsMax = 500;
