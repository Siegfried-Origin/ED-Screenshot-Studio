#pragma once

#include <shader/bindings/common/structs.h>

#include <vector>


// Line painted with the brush of a mask.
struct BrushStroke
{
    // Removes from the mask instead of adding to it.
    bool erase = false;

    // Fraction of the image height.
    float radius = 0.05f;

    // Part of the radius used by the soft edge, in [0, 1].
    float feather = 0.5f;

    // Opacity, in [0, 1].
    float flow = 1.0f;

    // Positions of the brush, as fractions of the image size.
    std::vector<glm::vec2> points;

    bool operator==(const BrushStroke& other) const
    {
        return erase == other.erase
            && radius == other.radius
            && feather == other.feather
            && flow == other.flow
            && points == other.points;
    }
};


enum class LocalMaskType : int
{
    Space   = LOCAL_MASK_SPACE,
    Depth   = LOCAL_MASK_DEPTH,
    Linear  = LOCAL_MASK_LINEAR,
    Radial  = LOCAL_MASK_RADIAL,
    Brush   = LOCAL_MASK_BRUSH
};

constexpr int LocalMaskTypeCount = LOCAL_MASK_BRUSH + 1;


// Part of the image with its own adjustments, added to the ones of the whole
// image. The geometry is relative to the size of the image, so a mask can be
// used on another one.
struct LocalMask
{
    // Value of LocalMaskType, as an int for the settings.
    int type = LOCAL_MASK_SPACE;

    bool enabled = true;

    // Covers what the mask does not.
    bool invert = false;

    // Strength of the adjustments, in [0, 1].
    float amount = 1.0f;

    // Depth: nearest and farthest positions of the range, and transition out
    // of it (see DepthRange).
    float depthNear     = 0.0f;
    float depthFar      = 0.5f;
    float depthFeather  = 0.05f;

    // Linear gradient: full effect before the start, none after the end.
    // Fractions of the image size.
    glm::vec2 start = glm::vec2(0.5f, 0.25f);
    glm::vec2 end   = glm::vec2(0.5f, 0.75f);

    // Radial: center, as a fraction of the image size, radii, as fractions of
    // the image height, rotation in degrees, and part of the radius used by
    // the transition, in [0, 1].
    glm::vec2 center    = glm::vec2(0.5f, 0.5f);
    glm::vec2 radii     = glm::vec2(0.35f, 0.25f);
    float rotation      = 0.0f;
    float radialFeather = 0.5f;

    // Brush
    std::vector<BrushStroke> strokes;

    // Same units as the adjustments of the whole image, 0 by default (see
    // ImageProcessingRenderer).
    float temperature   = 0.0f;
    float tint          = 0.0f;
    float exposure      = 0.0f;
    float contrast      = 0.0f;
    float highlights    = 0.0f;
    float shadows       = 0.0f;
    float whites        = 0.0f;
    float blacks        = 0.0f;
    float texture       = 0.0f;
    float clarity       = 0.0f;
    float vibrance      = 0.0f;
    float saturation    = 0.0f;

    // True when the mask reads the ZBuffer: it has no effect without one.
    bool needsZBuffer() const
    {
        return type == LOCAL_MASK_SPACE || type == LOCAL_MASK_DEPTH;
    }

    // True when an adjustment uses the luminance layers.
    bool hasLocalToneAdjustments() const
    {
        return contrast != 0.0f || highlights != 0.0f || shadows != 0.0f || texture != 0.0f || clarity != 0.0f;
    }

    bool hasAdjustments() const
    {
        return hasLocalToneAdjustments()
            || temperature != 0.0f || tint != 0.0f || exposure != 0.0f
            || whites != 0.0f || blacks != 0.0f
            || vibrance != 0.0f || saturation != 0.0f;
    }
};
