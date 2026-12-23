#include "Config.h"

#include "util/FileUtil.h"
#include "util/Log.h"
#include "util/ReShade.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <sstream>


namespace
{
    const char* const SECTION = "EDScreenshot";
#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    const char* const CAMERA_ROLLS[] = { "off", "level", "portrait", "fixed" };
#endif


    std::string getString(const char* key, const std::string& defaultValue)
    {
        char value[1024] = {};
        size_t size = sizeof(value);

        if (!reshade::get_config_value(nullptr, SECTION, key, value, &size)) {
            return defaultValue;
        }

        return value;
    }


    template <typename T>
    T getValue(const char* key, T defaultValue)
    {
        T value = defaultValue;

        if (!reshade::get_config_value(nullptr, SECTION, key, value)) {
            return defaultValue;
        }

        return value;
    }
}


Config Config::load()
{
    Config config;

    config.screenshotKey = getValue<uint32_t>("ScreenshotKey", config.screenshotKey);
    config.captureDepth = getValue<bool>("CaptureDepth", config.captureDepth);
    config.captureHd = getValue<bool>("CaptureHD", config.captureHd);
    config.includeUi = getValue<bool>("IncludeUI", config.includeUi);
    config.outputFolder = getString("OutputFolder", config.outputFolder);
    config.overlayDocked = getValue<bool>("OverlayDocked", config.overlayDocked);

#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    const std::string roll = getString("CameraRoll", "off");
    const auto rollIt = std::find(std::begin(CAMERA_ROLLS), std::end(CAMERA_ROLLS), roll);

    if (rollIt != std::end(CAMERA_ROLLS)) {
        config.cameraRoll = (CameraRoll)(rollIt - std::begin(CAMERA_ROLLS));
    }
    else {
        Log::warning("unknown camera roll '" + roll + "', using off");
    }

    config.fixedRoll = getValue<float>("FixedRoll", config.fixedRoll);

    float up[3] = {};
    std::istringstream upText(getString("UpVector", ""));

    if (upText >> up[0] >> up[1] >> up[2]) {
        const float length = std::sqrt(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);

        if (length > 0.5f) {
            for (int i = 0; i < 3; i++) {
                config.up[i] = up[i] / length;
            }
        }
    }
#endif

    const std::string format = getString("Format", "tiff");

    if (format == "exr") {
        config.format = ImageFormat::Exr;
    }
    else if (format != "tiff") {
        Log::warning("unknown format '" + format + "', using tiff");
    }

    config.save();

    return config;
}


void Config::save() const
{
    reshade::set_config_value(nullptr, SECTION, "ScreenshotKey", screenshotKey);
    reshade::set_config_value(nullptr, SECTION, "Format", format == ImageFormat::Exr ? "exr" : "tiff");
    reshade::set_config_value(nullptr, SECTION, "CaptureDepth", captureDepth);
    reshade::set_config_value(nullptr, SECTION, "CaptureHD", captureHd);
    reshade::set_config_value(nullptr, SECTION, "IncludeUI", includeUi);
    reshade::set_config_value(nullptr, SECTION, "OutputFolder", outputFolder.c_str());
    reshade::set_config_value(nullptr, SECTION, "OverlayDocked", overlayDocked);
#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    reshade::set_config_value(nullptr, SECTION, "CameraRoll", CAMERA_ROLLS[(int)cameraRoll]);
    reshade::set_config_value(nullptr, SECTION, "FixedRoll", fixedRoll);

    char upText[96];
    std::snprintf(upText, sizeof(upText), "%.6f %.6f %.6f", up[0], up[1], up[2]);
    reshade::set_config_value(nullptr, SECTION, "UpVector", static_cast<const char*>(upText));
#endif
}


std::filesystem::path Config::getOutputFolder() const
{
    return outputFolder.empty() ?
        FileUtil::getDefaultScreenshotFolder() :
        std::filesystem::u8path(outputFolder);
}

