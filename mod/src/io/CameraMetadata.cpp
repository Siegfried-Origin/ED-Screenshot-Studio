#include "CameraMetadata.h"

#include <charconv>
#include <cmath>


namespace
{
    void appendLine(std::string& text, const char* key, const std::string& value)
    {
        text += key;
        text += " = ";
        text += value;
        text += '\n';
    }


    // Same as printf("%.9g"), which gives back the same float when it is read,
    // without the decimal separator of the system
    void appendFloats(std::string& text, const char* key, const float* values, size_t count)
    {
        std::string line;

        for (size_t i = 0; i < count; i++) {
            if (!std::isfinite(values[i])) {
                return;
            }

            char number[32];
            const auto result = std::to_chars(number, number + sizeof(number), values[i], std::chars_format::general, 9);

            if (i > 0) {
                line += ' ';
            }

            line.append(number, result.ptr);
        }

        appendLine(text, key, line);
    }


    void appendTime(std::string& text, const char* key, std::time_t time)
    {
        std::tm utc = {};
#ifdef _WIN32
        const bool valid = gmtime_s(&utc, &time) == 0;
#else
        const bool valid = gmtime_r(&time, &utc) != nullptr;
#endif
        char value[32];

        if (valid && std::strftime(value, sizeof(value), "%Y-%m-%dT%H:%M:%SZ", &utc) > 0) {
            appendLine(text, key, value);
        }
    }
}


std::string CameraMetadata::toText() const
{
    std::string text;

    appendLine(text, "formatVersion", std::to_string(FORMAT_VERSION));
    appendLine(text, "modVersion", modVersion);
    appendTime(text, "captureTimeUtc", time);
    appendFloats(text, "viewProjection", &viewProj[0][0], 16);
    appendFloats(text, "register274", register274, 4);
    appendLine(text, "renderWidth", std::to_string(renderWidth));
    appendLine(text, "renderHeight", std::to_string(renderHeight));
    appendLine(text, "quarterTurns", std::to_string(quarterTurns));
    appendLine(text, "hdZoom", std::to_string(hdZoom));
    appendLine(text, "rollMode", rollMode);
    appendFloats(text, "rollAngle", &rollAngle, 1);
    appendLine(text, "includeUi", includeUi ? "1" : "0");

    if (hasDepth) {
        appendLine(text, "zEncoding", "near / distance");
        appendFloats(text, "nearPlane", &nearPlane, 1);
    }

    return text;
}
