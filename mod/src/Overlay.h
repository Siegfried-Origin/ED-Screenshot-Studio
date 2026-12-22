#pragma once

#include "Config.h"
#include "util/ReShade.h"

#include <string>


// "ED Screenshot" tab of the ReShade overlay: edits the settings and shows
// what the add-on is doing. The caller saves and applies the changes.
class Overlay
{
public:
    struct Status
    {
        std::string capture;     // Capture in progress, empty when idle
        std::string lastResult;  // Last file written
#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
        std::string horizon;     // Orientation of the game's camera
        std::string calibration; // Result of the last calibration
#endif
    };

    // Returns true when a setting changed
    bool draw(reshade::api::effect_runtime* runtime, Config& config, const Status& status);

    // The screenshot key is being changed: key presses must not take screenshots
    bool isEditingKey() const { return _editingKey; }

    // True once after a new key was chosen: its press must not take a screenshot
    bool takeKeyChanged();

    // Stops changing the key when the overlay is closed
    void onPresent();

    // True once after "Log camera registers" was clicked
    bool takeDumpRequest();

#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    // True once after "Calibrate up" was clicked
    bool takeCalibrationRequest();
#endif

private:
    bool drawKey(reshade::api::effect_runtime* runtime, Config& config);
    bool drawOutputFolder(Config& config);
#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    bool drawCameraRoll(Config& config, const Status& status);
#endif

private:
    bool _editingKey = false;
    bool _keyChanged = false;
    uint32_t _framesSinceDraw = 0;
    bool _dumpRequested = false;
#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    bool _calibrationRequested = false;
#endif

    // Text field of the output folder, applied when the edit ends
    char _folder[1024] = {};
    bool _editingFolder = false;
};
