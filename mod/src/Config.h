#pragma once

#include "capture/ImageWriter.h"

#include <cstdint>
#include <filesystem>
#include <string>


#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
enum class CameraRoll
{
    Off,
    Level,    // Horizon level on screen
    Portrait, // Horizon vertical on screen, screenshots rotated upright
    Fixed     // Camera rolled by a fixed angle
};
#endif


// Settings of the [EDScreenshot] section of ReShade.ini, also edited in the
// "ED Screenshot" tab of the ReShade overlay. The defaults are the member
// initializers.
struct Config
{
    uint32_t screenshotKey = 0x7B; // VK_F12
    ImageFormat format = ImageFormat::Tiff;
    bool captureDepth = true;
    bool captureHd = true;         // Assemble the tiles of the game's high resolution screenshots
    bool includeUi = false;        // Capture after the cockpit HUD and holograms are drawn
    std::string outputFolder;      // UTF-8, empty for the default folder
    bool overlayDocked = false;    // The overlay was put with the ones of ReShade once, see Overlay
#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    CameraRoll cameraRoll = CameraRoll::Off;
    float fixedRoll = 0;           // Degrees, for CameraRoll::Fixed
    float up[3] = { 0, 1, 0 };     // Up in the game's world frame, see the calibration in the overlay
#endif

    // Reads ReShade.ini, then writes it back so that every key appears in it
    static Config load();

    void save() const;

    std::filesystem::path getOutputFolder() const;
};
