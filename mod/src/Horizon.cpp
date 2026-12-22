#include "Horizon.h"

#include <algorithm>
#include <cmath>


namespace
{
    constexpr float RAD_TO_DEG = 57.2957795f;

    // Length of the up vector projected on the screen below which the roll is
    // meaningless (camera within ~6 degrees of vertical)
    constexpr float MIN_SCREEN_UP = 0.1f;


    float dot(const float* a, const float* b)
    {
        return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    }
}


Horizon::Measure Horizon::measure(const CameraTracker::Camera& camera, const float up[3])
{
    Measure measure;

    if (!camera.valid) {
        return measure;
    }

    // World up seen on the screen
    const float x = dot(up, camera.right);
    const float y = dot(up, camera.up);

    measure.valid = std::sqrt(x * x + y * y) > MIN_SCREEN_UP;
    measure.roll = std::atan2(x, y) * RAD_TO_DEG;
    measure.pitch = std::asin(std::clamp(dot(up, camera.forward), -1.0f, 1.0f)) * RAD_TO_DEG;

    return measure;
}
