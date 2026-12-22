#pragma once

#include <renderpass/Histogram.h>

#include <imgui.h>

#include <array>


// Lightroom-like display of an RGB histogram: the channels are overlaid, the
// areas where they overlap take the color of their mix (yellow for red and
// green, gray for all three...). Triangles in the top corners light up when
// shadows or highlights are clipped, in the color of the clipped channels.
//
// As in Lightroom, the histogram is split in tone zones: dragging a zone
// horizontally adjusts its tone (blacks, shadows, exposure, highlights or
// whites), a double click resets it.
//
// A right click on the histogram opens its display options.
class HistogramView
{
public:
    enum ToneZone
    {
        Blacks = 0,
        Shadows,
        Exposure,
        Highlights,
        Whites,
        ToneZoneCount
    };

    // Tone adjusted by a zone.
    struct ToneControl
    {
        float* value = nullptr;

        // Range of the value, and its default (restored by a double click).
        float minValue = -1.0f;
        float maxValue = 1.0f;
        float defaultValue = 0.0f;

        // Change of the value for a drag over the whole width.
        float dragRange = 1.0f;

        // Display of the value: value * displayScale, with the printf format.
        float displayScale = 100.0f;
        const char* format = "%+.0f";
    };

    using ToneControls = std::array<ToneControl, ToneZoneCount>;

    // Renders the histogram, filling the available width. With tone
    // controls, the zones can be dragged: returns the zone whose value
    // changed, ToneZoneCount when none did.
    ToneZone draw(const HistogramData& histogram, const ToneControls* tones = nullptr);

    // Bounds of the height drawn with tone controls: below the minimum, the
    // content is cut. The maximum depends on the available width.
    static float minHeight();
    static float maxHeight(float width);

private:
    void contextMenu();

    // Tone zone under a horizontal position in [0, 1].
    static ToneZone toneZoneAt(float x);

    // Edits the tone of the dragged zone. Returns the zone whose value
    // changed, ToneZoneCount when none did.
    ToneZone editTones(const ToneControls& tones, float plotWidth, ToneZone hoveredZone);

    // Line below the histogram: the tone zone under the mouse and its value.
    void toneLabel(const ToneControls* tones, ToneZone zone) const;

    void drawClippingIndicator(
        ImDrawList* drawList,
        const ImVec2& corner,
        float size,
        bool right,
        unsigned int channelMask
    ) const;

    void tooltip(const HistogramData& histogram, uint32_t bin) const;

    // Display height of a bin count, in [0, 1].
    float barHeight(uint32_t count, float maxCount) const;

    // Bit mask of the channels with clipped pixels, in the given bin.
    static unsigned int clippedChannels(const HistogramData& histogram, uint32_t bin);

    // Color of a mix of channels (bit mask of the RGB channels).
    static ImU32 channelMixColor(unsigned int channelMask);

    bool _showRGB = true;
    bool _showLuminance = false;
    bool _logarithmic = false;

    // Zone being dragged, ToneZoneCount when none.
    ToneZone _draggedZone = ToneZoneCount;

    // Bounds of the tone zones, in [0, 1] (Lightroom's).
    static constexpr std::array<float, ToneZoneCount + 1> ToneZoneBounds = {
        0.0f, 0.13f, 0.35f, 0.65f, 0.87f, 1.0f
    };

    static constexpr std::array<const char*, ToneZoneCount> ToneZoneNames = {
        "Blacks", "Shadows", "Exposure", "Highlights", "Whites"
    };

    // Height of the histogram relative to its width.
    static constexpr float AspectRatio = 0.45f;

    // Height below which the histogram is not reduced, in font sizes.
    static constexpr float MinHeight = 4.0f;
};
