#pragma once

#include "CameraTracker.h"


// Orientation of a camera relative to the horizon, given the axis of the
// game's world frame that points up
struct Horizon
{
    struct Measure
    {
        bool valid = false; // False when looking straight up or down
        float roll = 0;     // Degrees, 0 when the horizon is level, 90 when world up points to the right of the screen
        float pitch = 0;    // Degrees, positive above the horizon
    };

    static Measure measure(const CameraTracker::Camera& camera, const float up[3]);
};
