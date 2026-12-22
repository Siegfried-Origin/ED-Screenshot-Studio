#pragma once

#include <shader/bindings/common/structs.h>

#include <vector>


// Line painted with a brush.
struct BrushStroke
{
    // Removes from the painted mask instead of adding to it.
    bool erase = false;

    // Fraction of the image height.
    float radius = 0.05f;

    // Part of the radius used by the soft edge, in [0, 1].
    float feather = 0.5f;

    // Opacity, in [0, 1].
    float flow = 1.0f;

    // Positions of the brush, as fractions of the image size.
    std::vector<glm::vec2> points;

    // Segments to draw on an image of the given size, in the given channel.
    // Each point of the stroke adds one.
    std::vector<BrushSegment> segments(const glm::vec2& imageSize, int channel) const
    {
        std::vector<BrushSegment> result;
        result.reserve(points.size());

        for (size_t i = 0; i < points.size(); ++i) {
            // The first segment is a dot: more points only add segments.
            result.push_back({
                points[(i > 0) ? i - 1 : 0] * imageSize,
                points[i] * imageSize,
                radius * imageSize.y,
                feather,
                flow,
                channel
            });
        }

        return result;
    }

    bool operator==(const BrushStroke& other) const
    {
        return erase == other.erase
            && radius == other.radius
            && feather == other.feather
            && flow == other.flow
            && points == other.points;
    }
};
