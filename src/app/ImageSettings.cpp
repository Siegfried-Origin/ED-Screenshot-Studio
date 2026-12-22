#include <app/ImageSettings.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <system_error>
#include <unordered_map>
#include <vector>


namespace {

// First line of the text form of the settings.
constexpr const char* SettingsHeader = "ED Screenshot Studio settings";

// Names of the color ranges of the mixer, in files and for the user.
struct MixerColorNames
{
    const char* hue;
    const char* hueLabel;
    const char* saturation;
    const char* saturationLabel;
    const char* luminance;
    const char* luminanceLabel;
};

constexpr MixerColorNames MIXER_COLOR_NAMES[COLOR_MIXER_COLORS] = {
    { "mixer.hue.red", "Hue Red", "mixer.saturation.red", "Saturation Red", "mixer.luminance.red", "Luminance Red" },
    { "mixer.hue.orange", "Hue Orange", "mixer.saturation.orange", "Saturation Orange", "mixer.luminance.orange", "Luminance Orange" },
    { "mixer.hue.yellow", "Hue Yellow", "mixer.saturation.yellow", "Saturation Yellow", "mixer.luminance.yellow", "Luminance Yellow" },
    { "mixer.hue.green", "Hue Green", "mixer.saturation.green", "Saturation Green", "mixer.luminance.green", "Luminance Green" },
    { "mixer.hue.aqua", "Hue Aqua", "mixer.saturation.aqua", "Saturation Aqua", "mixer.luminance.aqua", "Luminance Aqua" },
    { "mixer.hue.blue", "Hue Blue", "mixer.saturation.blue", "Saturation Blue", "mixer.luminance.blue", "Luminance Blue" },
    { "mixer.hue.purple", "Hue Purple", "mixer.saturation.purple", "Saturation Purple", "mixer.luminance.purple", "Luminance Purple" },
    { "mixer.hue.magenta", "Hue Magenta", "mixer.saturation.magenta", "Saturation Magenta", "mixer.luminance.magenta", "Luminance Magenta" }
};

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

    visit("antialiasing",       "Antialiasing",     [](auto& s) -> auto& { return s.antialiasing; },         false, true);

    const ToneCurve identity;

    visit("curve.rgb",          "Tone Curve",       [](auto& s) -> auto& { return s.toneCurves[ImageSettings::CurveRGB]; },   identity, identity);
    visit("curve.red",          "Red Curve",        [](auto& s) -> auto& { return s.toneCurves[ImageSettings::CurveRed]; },   identity, identity);
    visit("curve.green",        "Green Curve",      [](auto& s) -> auto& { return s.toneCurves[ImageSettings::CurveGreen]; }, identity, identity);
    visit("curve.blue",         "Blue Curve",       [](auto& s) -> auto& { return s.toneCurves[ImageSettings::CurveBlue]; },  identity, identity);

    for (size_t i = 0; i < COLOR_MIXER_COLORS; ++i) {
        const MixerColorNames& names = MIXER_COLOR_NAMES[i];

        visit(names.hue,        names.hueLabel,         [i](auto& s) -> auto& { return s.mixerHue[i]; },        -1.0f, 1.0f);
        visit(names.saturation, names.saturationLabel,  [i](auto& s) -> auto& { return s.mixerSaturation[i]; }, -1.0f, 1.0f);
        visit(names.luminance,  names.luminanceLabel,   [i](auto& s) -> auto& { return s.mixerLuminance[i]; },  -1.0f, 1.0f);
    }

    visit("bloom",              "Bloom Factor",     [](auto& s) -> auto& { return s.bloomMix; },             0.0f, 1.0f);

    visit("halation",           "Halation",         [](auto& s) -> auto& { return s.halation; },             0.0f, 1.0f);
    visit("spikes",             "Diffraction Spikes", [](auto& s) -> auto& { return s.diffractionSpikes; },  0.0f, 1.0f);
    visit("spikes.length",      "Spikes Length",    [](auto& s) -> auto& { return s.diffractionLength; },    0.0f, 1.0f);
    visit("glare.threshold",    "Light Threshold",  [](auto& s) -> auto& { return s.glareThreshold; },       0.0f, 4.0f);
    visit("lens.aberration",    "Chromatic Aberration", [](auto& s) -> auto& { return s.chromaticAberration; }, 0.0f, 5.0f);
    visit("lens.aberration.spread", "Aberration Spread", [](auto& s) -> auto& { return s.chromaticAberrationSpread; }, -1.0f, 1.0f);

    visit("vignette",           "Vignette",         [](auto& s) -> auto& { return s.vignette; },            -1.0f, 1.0f);
    visit("vignette.midpoint",  "Vignette Midpoint", [](auto& s) -> auto& { return s.vignetteMidpoint; },    0.0f, 1.0f);
    visit("vignette.feather",   "Vignette Feather", [](auto& s) -> auto& { return s.vignetteFeather; },      0.0f, 1.0f);
    visit("vignette.roundness", "Vignette Roundness", [](auto& s) -> auto& { return s.vignetteRoundness; }, -1.0f, 1.0f);

    visit("grain",              "Grain",            [](auto& s) -> auto& { return s.grain; },                0.0f, 1.0f);
    visit("grain.size",         "Grain Size",       [](auto& s) -> auto& { return s.grainSize; },            1.0f, 8.0f);
    visit("grain.roughness",    "Grain Roughness",  [](auto& s) -> auto& { return s.grainRoughness; },       0.0f, 1.0f);

    visit("dof.blur",           "Blur",             [](auto& s) -> auto& { return s.depthOfFieldBlur; },     0.0f, 1.0f);
    visit("dof.range",          "Focus Range",      [](auto& s) -> auto& { return s.depthOfFieldRange; },    0.0f, 0.99f);
    visit("dof.quality",        "Depth of Field Quality", [](auto& s) -> auto& { return s.depthOfFieldQuality; }, 0, 1);
    visit("aperture.blades",    "Aperture Blades",  [](auto& s) -> auto& { return s.apertureBlades; },       false, true);
    visit("aperture.count",     "Blades",           [](auto& s) -> auto& { return s.apertureBladeCount; },   3, 16);
    visit("aperture.rotation",  "Blade Rotation",   [](auto& s) -> auto& { return s.apertureRotation; },     0.0f, 180.0f);
    visit("aperture.curvature", "Blade Curvature",  [](auto& s) -> auto& { return s.apertureCurvature; },    0.0f, 1.0f);

    visit("fog.amount",         "Fog Amount",       [](auto& s) -> auto& { return s.fogAmount; },            0.0f, 1.0f);
    visit("fog.distance",       "Fog Distance",     [](auto& s) -> auto& { return s.fogDistance; },          0.0f, 1.0f);
    visit("fog.softness",       "Fog Softness",     [](auto& s) -> auto& { return s.fogSoftness; },          0.0f, 1.0f);
    visit("fog.color",          "Fog Color",        [](auto& s) -> auto& { return s.fogColor; },             glm::vec3(0.0f), glm::vec3(1.0f));
    visit("fog.sky",            "Fog over the Sky", [](auto& s) -> auto& { return s.fogSky; },               0.0f, 1.0f);

    visit("cutout",             "Cutout",           [](auto& s) -> auto& { return s.cutout.enabled; },       false, true);
    visit("cutout.edge.shift",  "Cutout Edge",      [](auto& s) -> auto& { return s.cutout.edgeShift; },    -5.0f, 5.0f);
    visit("cutout.edge.feather", "Cutout Feather",  [](auto& s) -> auto& { return s.cutout.edgeFeather; },   0.0f, 20.0f);
    visit("cutout.outline",     "Cutout Outline",   [](auto& s) -> auto& { return s.cutout.outlineWidth; },  0.0f, 0.05f);
    visit("cutout.outline.color", "Outline Color",  [](auto& s) -> auto& { return s.cutout.outlineColor; },  glm::vec3(0.0f), glm::vec3(1.0f));
    visit("cutout.rest",        "Cutout Rest Opacity", [](auto& s) -> auto& { return s.cutout.restOpacity; }, 0.0f, 1.0f);
    visit("cutout.background",  "Cutout Background", [](auto& s) -> auto& { return s.cutout.background; },   false, true);
    visit("cutout.background.color", "Background Color", [](auto& s) -> auto& { return s.cutout.backgroundColor; }, glm::vec3(0.0f), glm::vec3(1.0f));
}


// Lists the settings of a mask, but its brush strokes, in the same way.
template<typename Visitor>
void visitMask(Visitor&& visit)
{
    // The geometry can be out of the image.
    const glm::vec2 minPoint(-10.0f);
    const glm::vec2 maxPoint( 10.0f);

    visit("type",               "Type",             [](auto& m) -> auto& { return m.type; },                 0, LocalMaskTypeCount - 1);
    visit("enabled",            "Visibility",       [](auto& m) -> auto& { return m.enabled; },              false, true);
    visit("invert",             "Invert",           [](auto& m) -> auto& { return m.invert; },               false, true);
    visit("amount",             "Amount",           [](auto& m) -> auto& { return m.amount; },               0.0f, 1.0f);
    visit("cutout",             "Cutout",           [](auto& m) -> auto& { return m.cutout; },               CUTOUT_UNUSED, CUTOUT_INTERSECT);

    visit("depth.near",         "Range",            [](auto& m) -> auto& { return m.depthNear; },            0.0f, 1.0f);
    visit("depth.far",          "Range",            [](auto& m) -> auto& { return m.depthFar; },             0.0f, 1.0f);
    visit("depth.feather",      "Feather",          [](auto& m) -> auto& { return m.depthFeather; },         0.0f, 1.0f);
    visit("linear.start",       "Position",         [](auto& m) -> auto& { return m.start; },                minPoint, maxPoint);
    visit("linear.end",         "Position",         [](auto& m) -> auto& { return m.end; },                  minPoint, maxPoint);
    visit("radial.center",      "Position",         [](auto& m) -> auto& { return m.center; },               minPoint, maxPoint);
    visit("radial.radii",       "Size",             [](auto& m) -> auto& { return m.radii; },                glm::vec2(0.0f), maxPoint);
    visit("radial.rotation",    "Rotation",         [](auto& m) -> auto& { return m.rotation; },             -180.0f, 180.0f);
    visit("radial.feather",     "Feather",          [](auto& m) -> auto& { return m.radialFeather; },        0.0f, 1.0f);

    visit("temperature",        "Temperature",      [](auto& m) -> auto& { return m.temperature; },         -1.0f, 1.0f);
    visit("tint",               "Tint",             [](auto& m) -> auto& { return m.tint; },                -1.0f, 1.0f);
    visit("exposure",           "Exposure",         [](auto& m) -> auto& { return m.exposure; },            -8.0f, 8.0f);
    visit("contrast",           "Contrast",         [](auto& m) -> auto& { return m.contrast; },            -1.0f, 1.0f);
    visit("highlights",         "Highlights",       [](auto& m) -> auto& { return m.highlights; },          -1.0f, 1.0f);
    visit("shadows",            "Shadows",          [](auto& m) -> auto& { return m.shadows; },             -1.0f, 1.0f);
    visit("whites",             "Whites",           [](auto& m) -> auto& { return m.whites; },              -1.0f, 1.0f);
    visit("blacks",             "Blacks",           [](auto& m) -> auto& { return m.blacks; },              -1.0f, 1.0f);
    visit("texture",            "Texture",          [](auto& m) -> auto& { return m.texture; },             -1.0f, 1.0f);
    visit("clarity",            "Clarity",          [](auto& m) -> auto& { return m.clarity; },             -1.0f, 1.0f);
    visit("vibrance",           "Vibrance",         [](auto& m) -> auto& { return m.vibrance; },            -1.0f, 1.0f);
    visit("saturation",         "Saturation",       [](auto& m) -> auto& { return m.saturation; },          -1.0f, 1.0f);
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


// Lists the members of a group of adjustments.
template<typename Visitor>
void visitGroup(SettingsGroup group, Visitor&& visit)
{
    const auto visitAll = [&](auto... members) { (visit(members), ...); };

    switch (group) {
        case SettingsGroup::Light:
            visitAll(
                &ImageSettings::exposure, &ImageSettings::contrast,
                &ImageSettings::highlights, &ImageSettings::shadows,
                &ImageSettings::whites, &ImageSettings::blacks,
                &ImageSettings::gamma, &ImageSettings::toneMapping
            );
            break;

        case SettingsGroup::Color:
            visitAll(
                &ImageSettings::temperature, &ImageSettings::tint,
                &ImageSettings::vibrance, &ImageSettings::saturation
            );
            break;

        case SettingsGroup::Detail:
            visitAll(&ImageSettings::texture, &ImageSettings::clarity, &ImageSettings::antialiasing);
            break;

        case SettingsGroup::ToneCurve:
            visitAll(&ImageSettings::toneCurves);
            break;

        case SettingsGroup::ColorMixer:
            visitAll(&ImageSettings::mixerHue, &ImageSettings::mixerSaturation, &ImageSettings::mixerLuminance);
            break;

        case SettingsGroup::Glow:
            visitAll(
                &ImageSettings::bloomMix, &ImageSettings::halation,
                &ImageSettings::diffractionSpikes, &ImageSettings::diffractionLength,
                &ImageSettings::glareThreshold
            );
            break;

        case SettingsGroup::Vignette:
            visitAll(
                &ImageSettings::vignette, &ImageSettings::vignetteMidpoint,
                &ImageSettings::vignetteFeather, &ImageSettings::vignetteRoundness
            );
            break;

        case SettingsGroup::LensAndFilm:
            visitAll(
                &ImageSettings::chromaticAberration, &ImageSettings::chromaticAberrationSpread,
                &ImageSettings::grain, &ImageSettings::grainSize, &ImageSettings::grainRoughness
            );
            break;

        case SettingsGroup::DepthOfField:
            visitAll(
                &ImageSettings::depthOfFieldBlur, &ImageSettings::depthOfFieldRange,
                &ImageSettings::depthOfFieldQuality,
                &ImageSettings::apertureBlades, &ImageSettings::apertureBladeCount,
                &ImageSettings::apertureRotation, &ImageSettings::apertureCurvature
            );
            break;

        case SettingsGroup::Fog:
            visitAll(
                &ImageSettings::fogAmount, &ImageSettings::fogDistance, &ImageSettings::fogSoftness,
                &ImageSettings::fogColor, &ImageSettings::fogSky
            );
            break;

        case SettingsGroup::Cutout:
            visit(&ImageSettings::cutout);
            break;
    }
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

// Coordinates of the points, one after the other.
std::string toText(const ToneCurve& value)
{
    std::string text;

    for (const ToneCurve::Point& point : value.points()) {
        text += (text.empty() ? "" : " ") + toText(point.x) + " " + toText(point.y);
    }

    return text;
}

template<glm::length_t N>
std::string toText(const glm::vec<N, float>& value)
{
    std::string text = toText(value[0]);

    for (glm::length_t i = 1; i < N; ++i) {
        text += " " + toText(value[i]);
    }

    return text;
}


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

bool fromText(const std::string& text, ToneCurve& value, const ToneCurve&, const ToneCurve&)
{
    std::istringstream stream(text);
    std::string x, y;
    std::vector<ToneCurve::Point> points;

    while (stream >> x) {
        ToneCurve::Point point;

        if (!(stream >> y) || !fromText(x, point.x, 0.0f, 1.0f) || !fromText(y, point.y, 0.0f, 1.0f)) {
            return false;
        }

        points.push_back(point);
    }

    if (!ToneCurve::isValid(points)) {
        return false;
    }

    value = ToneCurve(points);

    return true;
}


// Numbers separated by spaces. Returns an empty list when one is invalid.
std::vector<float> numbersFromText(const std::string& text)
{
    std::vector<float> numbers;

    const char* position = text.data();
    const char* const end = position + text.size();

    while (position != end) {
        float number = 0.0f;
        const std::from_chars_result result = std::from_chars(position, end, number);

        if (result.ec != std::errc() || !std::isfinite(number) || (result.ptr != end && *result.ptr != ' ')) {
            return {};
        }

        numbers.push_back(number);
        position = (result.ptr != end) ? result.ptr + 1 : end;
    }

    return numbers;
}


template<glm::length_t N>
bool fromText(const std::string& text, glm::vec<N, float>& value, const glm::vec<N, float>& minValue, const glm::vec<N, float>& maxValue)
{
    const std::vector<float> numbers = numbersFromText(text);

    if (numbers.size() != (size_t)N) {
        return false;
    }

    for (glm::length_t i = 0; i < N; ++i) {
        value[i] = std::clamp(numbers[i], minValue[i], maxValue[i]);
    }

    return true;
}


// A brush stroke is a list of numbers: erase, radius, feather, flow, then the
// coordinates of its points.
std::string toText(const BrushStroke& stroke)
{
    std::string text = toText(stroke.erase) + " " + toText(stroke.radius) + " " + toText(stroke.feather) + " " + toText(stroke.flow);

    for (const glm::vec2& point : stroke.points) {
        text += " " + toText(point);
    }

    return text;
}


bool fromText(const std::string& text, BrushStroke& stroke)
{
    constexpr size_t HeaderSize = 4;

    const std::vector<float> numbers = numbersFromText(text);

    if (numbers.size() < HeaderSize + 2 || numbers.size() % 2 != 0) {
        return false;
    }

    stroke.erase   = numbers[0] != 0.0f;
    stroke.radius  = std::clamp(numbers[1], 0.0f, 10.0f);
    stroke.feather = std::clamp(numbers[2], 0.0f, 1.0f);
    stroke.flow    = std::clamp(numbers[3], 0.0f, 1.0f);
    stroke.points.clear();

    for (size_t i = HeaderSize; i < numbers.size(); i += 2) {
        stroke.points.push_back(glm::clamp(glm::vec2(numbers[i], numbers[i + 1]), -10.0f, 10.0f));
    }

    return true;
}


// A retouched spot is a list of numbers: heal, offset of the source, then its
// brush stroke.
std::string toText(const RetouchSpot& spot)
{
    return toText(spot.heal) + " " + toText(spot.sourceOffset) + " " + toText(spot.stroke);
}


bool fromText(const std::string& text, RetouchSpot& spot)
{
    std::istringstream stream(text);
    std::string heal, offsetX, offsetY, stroke;

    if (!(stream >> heal >> offsetX >> offsetY >> std::ws) || !std::getline(stream, stroke)) {
        return false;
    }

    return fromText(heal, spot.heal, false, true)
        && fromText(offsetX + " " + offsetY, spot.sourceOffset, glm::vec2(-10.0f), glm::vec2(10.0f))
        && fromText(stroke, spot.stroke);
}


// Name, for the user, of the edit turning a list of spots into another one.
// Empty when they are the same.
std::string changedRetouchName(const std::vector<RetouchSpot>& a, const std::vector<RetouchSpot>& b)
{
    if (a == b) {
        return "";
    }

    if (a.size() < b.size()) {
        return b.back().heal ? "Heal" : "Clone";
    }

    return (a.size() > b.size()) ? "Delete Spot" : "Retouched Spot";
}


// Name, for the user, of the first setting which differs between two masks.
// Empty when they are the same.
std::string changedMaskSettingName(const LocalMask& a, const LocalMask& b)
{
    std::string name;

    visitMask([&](const char*, const char* label, auto field, const auto&, const auto&) {
        if (name.empty() && !sameValue(field(a), field(b))) {
            name = label;
        }
    });

    if (name.empty() && a.strokes != b.strokes) {
        name = "Brush Stroke";
    }

    return name;
}


std::string maskPrefix(size_t index)
{
    return "mask." + std::to_string(index) + ".";
}


std::string serializeMasks(const std::vector<LocalMask>& masks)
{
    std::string text = "mask.count = " + std::to_string(masks.size()) + "\n";

    for (size_t i = 0; i < masks.size(); ++i) {
        const LocalMask& mask = masks[i];
        const std::string prefix = maskPrefix(i);

        visitMask([&](const char* name, const char*, auto field, const auto&, const auto&) {
            text += prefix + name + " = " + toText(field(mask)) + "\n";
        });

        for (size_t j = 0; j < mask.strokes.size(); ++j) {
            text += prefix + "stroke." + std::to_string(j) + " = " + toText(mask.strokes[j]) + "\n";
        }
    }

    return text;
}


void parseMasks(const std::unordered_map<std::string, std::string>& values, std::vector<LocalMask>& masks)
{
    const auto countText = values.find("mask.count");
    int count = 0;

    if (countText == values.end() || !fromText(countText->second, count, 0, LOCAL_MASKS_MAX)) {
        return;
    }

    masks.assign((size_t)count, LocalMask());

    for (size_t i = 0; i < masks.size(); ++i) {
        LocalMask& mask = masks[i];
        const std::string prefix = maskPrefix(i);

        visitMask([&](const char* name, const char*, auto field, const auto& minValue, const auto& maxValue) {
            const auto value = values.find(prefix + name);

            if (value != values.end()) {
                fromText(value->second, field(mask), minValue, maxValue);
            }
        });

        for (;;) {
            const auto value = values.find(prefix + "stroke." + std::to_string(mask.strokes.size()));
            BrushStroke stroke;

            if (value == values.end() || !fromText(value->second, stroke)) {
                break;
            }

            mask.strokes.push_back(std::move(stroke));
        }
    }
}


std::string serializeRetouches(const std::vector<RetouchSpot>& spots)
{
    std::string text = "retouch.count = " + std::to_string(spots.size()) + "\n";

    for (size_t i = 0; i < spots.size(); ++i) {
        text += "retouch." + std::to_string(i) + " = " + toText(spots[i]) + "\n";
    }

    return text;
}


void parseRetouches(const std::unordered_map<std::string, std::string>& values, std::vector<RetouchSpot>& spots)
{
    const auto countText = values.find("retouch.count");
    int count = 0;

    if (countText == values.end() || !fromText(countText->second, count, 0, (int)RetouchSpotsMax)) {
        return;
    }

    spots.clear();

    for (int i = 0; i < count; ++i) {
        const auto value = values.find("retouch." + std::to_string(i));
        RetouchSpot spot;

        if (value != values.end() && fromText(value->second, spot)) {
            spots.push_back(std::move(spot));
        }
    }
}

} // namespace


bool sameGroup(SettingsGroup group, const ImageSettings& a, const ImageSettings& b)
{
    bool same = true;

    visitGroup(group, [&](auto member) { same &= a.*member == b.*member; });

    return same;
}


void copyGroup(SettingsGroup group, const ImageSettings& from, ImageSettings& to)
{
    visitGroup(group, [&](auto member) { to.*member = from.*member; });
}


const char* localMaskTypeName(LocalMaskType type)
{
    switch (type) {
        case LocalMaskType::Space:  return "Space";
        case LocalMaskType::Depth:  return "Depth Range";
        case LocalMaskType::Linear: return "Linear Gradient";
        case LocalMaskType::Radial: return "Radial Gradient";
        case LocalMaskType::Brush:  return "Brush";
        default:                    return "";
    }
}


ImageSettings ImageSettings::withAdjustmentsOf(const ImageSettings& other) const
{
    ImageSettings settings = other;

    settings.focusPoint = focusPoint;
    settings.crop = crop;
    settings.retouches = retouches;

    return settings;
}


ImageSettings ImageSettings::withLookOf(const ImageSettings& other) const
{
    ImageSettings settings = withAdjustmentsOf(other);

    copyGroup(SettingsGroup::DepthOfField, *this, settings);
    copyGroup(SettingsGroup::Fog, *this, settings);
    copyGroup(SettingsGroup::Cutout, *this, settings);

    settings.antialiasing = antialiasing;
    settings.masks = masks;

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

    return same && retouches == other.retouches && masks.size() == other.masks.size()
        && std::equal(masks.begin(), masks.end(), other.masks.begin(), [](const LocalMask& a, const LocalMask& b) {
            return changedMaskSettingName(a, b).empty();
        });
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

    if (name.empty()) {
        name = changedRetouchName(a.retouches, b.retouches);
    }

    if (name.empty() && a.masks.size() != b.masks.size()) {
        name = (a.masks.size() < b.masks.size()) ? "Add Mask" : "Delete Mask";
    }

    for (size_t i = 0; name.empty() && i < a.masks.size(); ++i) {
        const std::string setting = changedMaskSettingName(a.masks[i], b.masks[i]);

        if (!setting.empty()) {
            name = std::string(localMaskTypeName((LocalMaskType)b.masks[i].type)) + ": " + setting;
        }
    }

    return name;
}


std::string serializeSettings(const ImageSettings& settings, SettingsScope scope)
{
    std::string text = std::string(SettingsHeader) + "\n";

    auto write = [&](const char* name, const char*, auto field, const auto&, const auto&) {
        text += std::string(name) + " = " + toText(field(settings)) + "\n";
    };

    visitAdjustments(write);
    text += serializeMasks(settings.masks);

    if (scope == SettingsScope::All) {
        visitImageSettings(write);
        text += serializeRetouches(settings.retouches);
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
    parseMasks(values, settings.masks);
    parseRetouches(values, settings.retouches);

    return true;
}
