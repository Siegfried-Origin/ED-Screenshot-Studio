#pragma once

#include <glm/glm.hpp>


// Isolates a part of the image, for a sticker or a thumbnail. The local masks
// choose this part (see LocalMask::cutout), the image is left whole without
// any.
struct CutoutSettings
{
    bool enabled = false;

    // Displacement of the edges, positive outward, and width of their
    // transition, in pixels.
    float edgeShift     = 0.0f;
    float edgeFeather   = 0.0f;

    // Width of the outline, as a fraction of the image height, and its sRGB
    // encoded color.
    float outlineWidth      = 0.0f;
    glm::vec3 outlineColor  = glm::vec3(1.0f);

    // Opacity of the rest of the image, in [0, 1].
    float restOpacity = 0.0f;

    // Uniform background, transparent when disabled. sRGB encoded color.
    bool background             = false;
    glm::vec3 backgroundColor   = glm::vec3(0.0f);

    bool operator==(const CutoutSettings& other) const
    {
        return enabled          == other.enabled
            && edgeShift        == other.edgeShift
            && edgeFeather      == other.edgeFeather
            && outlineWidth     == other.outlineWidth
            && outlineColor     == other.outlineColor
            && restOpacity      == other.restOpacity
            && background       == other.background
            && backgroundColor  == other.backgroundColor;
    }

    // True when the result is not opaque.
    bool transparent() const
    {
        return enabled && !background && restOpacity < 1.0f;
    }
};
