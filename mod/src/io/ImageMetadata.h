#pragma once

#include <ctime>
#include <string>


// Information saved with an image, in either format. The empty texts and a
// time of 0 are left out.
struct ImageMetadata
{
    std::string software;  // Name and version of the mod
    std::time_t time = 0;  // Of the capture
    std::string camera;    // Text of a CameraMetadata, empty when the camera is unknown

    // Local time in the format of TIFF and OpenEXR, "YYYY:MM:DD HH:MM:SS".
    // Empty when there is no time.
    std::string getLocalDate() const;

    // Seconds to add to the local time to get the UTC one
    float getUtcOffset() const;
};
