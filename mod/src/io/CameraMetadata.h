#pragma once

#include <cstdint>
#include <ctime>
#include <string>


// Camera of a capture, stored as text in the metadata of the image: "key = value"
// lines, with the same numbers whatever the language of the system. The matrix
// and the registers are the ones of the game, before the roll of the mod.
struct CameraMetadata
{
    // To be increased when the meaning of a key changes
    static constexpr int FORMAT_VERSION = 1;

    std::string modVersion;
    std::time_t time = 0;
    float viewProj[4][4] = {};    // Registers c269-c272: camera relative, row-vector convention
    float register274[4] = {};
    float nearPlane = 0;          // Read in the matrix
    uint32_t renderWidth = 0;     // Render size of the game, before the rotation. A high resolution
    uint32_t renderHeight = 0;    // image is 'hdZoom' times larger.
    int quarterTurns = 0;         // Counterclockwise rotation of the image
    uint32_t hdZoom = 1;
    std::string rollMode = "none"; // Roll applied to the camera of the game, in degrees
    float rollAngle = 0;
    bool includeUi = false;
    bool hasDepth = false;

    // The values which are not finite numbers are left out.
    std::string toText() const;
};
