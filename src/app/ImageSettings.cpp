#include <app/ImageSettings.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <system_error>
#include <unordered_map>


namespace {

// First line of the text form of the settings.
constexpr const char* SettingsHeader = "ED Screenshot Studio settings";

// Lists the settings shared between images. visit receives the name of the
// setting in files, its name for the user, an accessor and the valid range.
// The names in files must never change.
template<typename Visitor>
void visitAdjustments(Visitor&& visit)
{
    visit("temperature",        "Temperature",      [](auto& s) -> auto& { return s.temperature; },         -1.0f, 1.0f);
    visit("tint",               "Tint",             [](auto& s) -> auto& { return s.tint; },                -1.0f, 1.0f);
    visit("exposure",           "Exposure",         [](auto& s) -> auto& { return s.exposure; },            -8.0f, 8.0f);
    visit("contrast",           "Contrast",         [](auto& s) -> auto& { return s.contrast; },            -1.0f, 1.0f);
    visit("highlights",         "Highlights",       [](auto& s) -> auto& { return s.highlights; },          -1.0f, 1.0f);
    visit("shadows",            "Shadows",          [](auto& s) -> auto& { return s.shadows; },             -1.0f, 1.0f);
    visit("whites",             "Whites",           [](auto& s) -> auto& { return s.whites; },              -1.0f, 1.0f);
    visit("blacks",             "Blacks",           [](auto& s) -> auto& { return s.blacks; },              -1.0f, 1.0f);
    visit("texture",            "Texture",          [](auto& s) -> auto& { return s.texture; },             -1.0f, 1.0f);
    visit("clarity",            "Clarity",          [](auto& s) -> auto& { return s.clarity; },             -1.0f, 1.0f);
    visit("vibrance",           "Vibrance",         [](auto& s) -> auto& { return s.vibrance; },            -1.0f, 1.0f);
    visit("saturation",         "Saturation",       [](auto& s) -> auto& { return s.saturation; },          -1.0f, 1.0f);
    visit("gamma",              "Gamma",            [](auto& s) -> auto& { return s.gamma; },                0.1f, 4.0f);
    visit("toneMapping",        "Tone Mapping",     [](auto& s) -> auto& { return s.toneMapping; },          0, 3);

    visit("bloom",              "Bloom Factor",     [](auto& s) -> auto& { return s.bloomMix; },             0.0f, 1.0f);

    visit("dof.blur",           "Blur",             [](auto& s) -> auto& { return s.depthOfFieldBlur; },     0.0f, 1.0f);
    visit("dof.range",          "Focus Range",      [](auto& s) -> auto& { return s.depthOfFieldRange; },    0.0f, 0.99f);
    visit("dof.mode",           "Depth of Field Rendering", [](auto& s) -> auto& { return s.depthOfFieldMode; }, 0, 1);
    visit("aperture.blades",    "Aperture Blades",  [](auto& s) -> auto& { return s.apertureBlades; },       false, true);
    visit("aperture.count",     "Blades",           [](auto& s) -> auto& { return s.apertureBladeCount; },   3, 16);
    visit("aperture.rotation",  "Blade Rotation",   [](auto& s) -> auto& { return s.apertureRotation; },     0.0f, 180.0f);
    visit("aperture.curvature", "Blade Curvature",  [](auto& s) -> auto& { return s.apertureCurvature; },    0.0f, 1.0f);
}


// Lists the settings which belong to a given image. The rotation comes first:
// it also changes the crop rectangle.
template<typename Visitor>
void visitImageSettings(Visitor&& visit)
{
    constexpr float Max = 1e6f;

    const ImVec2 minPoint(-Max, -Max);
    const ImVec2 maxPoint( Max,  Max);

    visit("focus",              "Focus Point",      [](auto& s) -> auto& { return s.focusPoint; },                  minPoint, maxPoint);

    visit("crop.imageWidth",    "Crop",             [](auto& s) -> auto& { return s.crop.geometry.imageWidth; },    0.0f, Max);
    visit("crop.imageHeight",   "Crop",             [](auto& s) -> auto& { return s.crop.geometry.imageHeight; },   0.0f, Max);
    visit("crop.quarterTurns",  "Rotate 90\xc2\xb0", [](auto& s) -> auto& { return s.crop.geometry.quarterTurns; }, 0, 3);
    visit("crop.angle",         "Rotation",         [](auto& s) -> auto& { return s.crop.geometry.angle; },         -45.0f, 45.0f);
    visit("crop.ratio",         "Crop Ratio",       [](auto& s) -> auto& { return s.crop.ratioPreset; },            0, ImageViewer::ratioPresetCount() - 1);
    visit("crop.portrait",      "Crop Ratio",       [](auto& s) -> auto& { return s.crop.ratioPortrait; },          false, true);
    visit("crop.customRatioX",  "Crop Ratio",       [](auto& s) -> auto& { return s.crop.customRatioX; },           0.01f, Max);
    visit("crop.customRatioY",  "Crop Ratio",       [](auto& s) -> auto& { return s.crop.customRatioY; },           0.01f, Max);
    visit("crop.min",           "Crop",             [](auto& s) -> auto& { return s.crop.geometry.min; },           minPoint, maxPoint);
    visit("crop.max",           "Crop",             [](auto& s) -> auto& { return s.crop.geometry.max; },           minPoint, maxPoint);
    visit("crop.requestedMin",  "Crop",             [](auto& s) -> auto& { return s.crop.requestedMin; },           minPoint, maxPoint);
    visit("crop.requestedMax",  "Crop",             [](auto& s) -> auto& { return s.crop.requestedMax; },           minPoint, maxPoint);
}


template<typename T>
bool sameValue(const T& a, const T& b) { return a == b; }

bool sameValue(const ImVec2& a, const ImVec2& b) { return a.x == b.x && a.y == b.y; }


// Values are written with the shortest text giving the same value back,
// whatever the locale.
template<typename T>
std::string toText(const T& value)
{
    char buffer[32];
    const std::to_chars_result result = std::to_chars(buffer, buffer + sizeof(buffer), value);

    return std::string(buffer, result.ptr);
}

std::string toText(const bool& value)   { return value ? "1" : "0"; }
std::string toText(const ImVec2& value) { return toText(value.x) + " " + toText(value.y); }


// The files may have been edited or damaged: values are limited to their
// valid range, invalid ones are ignored.
template<typename T>
bool fromText(const std::string& text, T& value, T minValue, T maxValue)
{
    T parsed{};
    const std::from_chars_result result = std::from_chars(text.data(), text.data() + text.size(), parsed);

    if (result.ec != std::errc() || !std::isfinite((double)parsed)) {
        return false;
    }

    value = std::clamp(parsed, minValue, maxValue);

    return true;
}

bool fromText(const std::string& text, bool& value, bool, bool)
{
    int parsed = 0;

    if (!fromText(text, parsed, 0, 1)) {
        return false;
    }

    value = parsed != 0;

    return true;
}

bool fromText(const std::string& text, ImVec2& value, const ImVec2& minValue, const ImVec2& maxValue)
{
    const size_t separator = text.find(' ');
    ImVec2 parsed;

    if (separator == std::string::npos ||
        !fromText(text.substr(0, separator),  parsed.x, minValue.x, maxValue.x) ||
        !fromText(text.substr(separator + 1), parsed.y, minValue.y, maxValue.y)) {
        return false;
    }

    value = parsed;

    return true;
}

} // namespace


ImageSettings ImageSettings::withAdjustmentsOf(const ImageSettings& other) const
{
    ImageSettings settings = other;

    settings.focusPoint = focusPoint;
    settings.crop = crop;

    return settings;
}


bool ImageSettings::operator==(const ImageSettings& other) const
{
    bool same = true;

    auto compare = [&](const char*, const char*, auto field, const auto&, const auto&) {
        same = same && sameValue(field(*this), field(other));
    };

    visitAdjustments(compare);
    visitImageSettings(compare);

    return same;
}


std::string changedSettingName(const ImageSettings& a, const ImageSettings& b)
{
    std::string name;

    auto compare = [&](const char*, const char* label, auto field, const auto&, const auto&) {
        if (name.empty() && !sameValue(field(a), field(b))) {
            name = label;
        }
    };

    visitAdjustments(compare);
    visitImageSettings(compare);

    return name;
}


std::string serializeSettings(const ImageSettings& settings, SettingsScope scope)
{
    std::string text = std::string(SettingsHeader) + "\n";

    auto write = [&](const char* name, const char*, auto field, const auto&, const auto&) {
        text += std::string(name) + " = " + toText(field(settings)) + "\n";
    };

    visitAdjustments(write);

    if (scope == SettingsScope::All) {
        visitImageSettings(write);
    }

    return text;
}


bool parseSettings(const std::string& text, ImageSettings& settings)
{
    std::istringstream stream(text);
    std::string line;

    // The text may come from the clipboard, with Windows line ends.
    auto readLine = [&]() {
        if (!std::getline(stream, line)) {
            return false;
        }

        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        return true;
    };

    if (!readLine() || line != SettingsHeader) {
        return false;
    }

    const std::string separator = " = ";
    std::unordered_map<std::string, std::string> values;

    while (readLine()) {
        const size_t position = line.find(separator);

        if (position != std::string::npos) {
            values[line.substr(0, position)] = line.substr(position + separator.size());
        }
    }

    auto read = [&](const char* name, const char*, auto field, const auto& minValue, const auto& maxValue) {
        const auto value = values.find(name);

        if (value != values.end()) {
            fromText(value->second, field(settings), minValue, maxValue);
        }
    };

    visitAdjustments(read);
    visitImageSettings(read);

    return true;
}
