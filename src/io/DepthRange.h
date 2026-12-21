#pragma once

#include <algorithm>
#include <cmath>


// Range of the depths of an image, sky excluded. The raw depth of the ZBuffer
// is near / distance: it covers many orders of magnitude, from the cockpit to
// the planets. Positions in the range are therefore logarithmic, from 0 (the
// nearest geometry) to 1 (the farthest one).
struct DepthRange
{
    // Raw depths, > 0. nearest >= farthest: the depth is reversed.
    float nearest  = 1.0f;
    float farthest = 1.0f;

    // log2 of the raw depth at a position.
    float log2DepthAt(float position) const
    {
        return std::log2(nearest) + position * (std::log2(farthest) - std::log2(nearest));
    }

    // Position of a raw depth > 0.
    float positionOf(float depth) const
    {
        const float extent = std::log2(farthest) - std::log2(nearest);

        if (extent >= 0.0f) {
            return 0.0f;
        }

        return std::clamp((std::log2(depth) - std::log2(nearest)) / extent, 0.0f, 1.0f);
    }
};
