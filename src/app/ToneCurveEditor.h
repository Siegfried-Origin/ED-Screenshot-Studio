#pragma once

#include <app/ImageSettings.h>

#include <renderpass/Histogram.h>

#include <imgui.h>

#include <array>


// Lightroom-like editor of the tone curves: a curve for all the channels, and
// one for each of the red, green and blue channels, over the histogram.
//
// A click on the plot adds a point to the curve, which can be dragged right
// away. A double click on a point removes it. A right click opens a menu with
// the usual curves.
class ToneCurveEditor
{
public:
    using Curves = std::array<ToneCurve, ImageSettings::CurveCount>;

    // Renders the editor, filling the available width. Returns true when a
    // curve changed.
    bool draw(Curves& curves, const HistogramData& histogram);

private:
    void channelButtons(const Curves& curves);

    // Edits the curve with the mouse. Returns true when it changed.
    bool editPoints(ToneCurve& curve, const ImVec2& plotMin, const ImVec2& plotSize);

    bool contextMenu(Curves& curves);

    // Line below the plot: input and output of the point under the mouse.
    void valueLabel(const ToneCurve& curve, int point) const;

    void drawHistogram(ImDrawList* drawList, const HistogramData& histogram, const ImVec2& plotMin, const ImVec2& plotSize) const;
    void drawCurve(ImDrawList* drawList, const ToneCurve& curve, const ImVec2& plotMin, const ImVec2& plotSize, ImU32 color, float thickness) const;

    // Point of the curve under the mouse, -1 when none.
    int hoveredPoint(const ToneCurve& curve, const ImVec2& plotMin, const ImVec2& plotSize) const;

    // Position on the screen of a point of the plot.
    static ImVec2 toScreen(float x, float y, const ImVec2& plotMin, const ImVec2& plotSize);

    static ImU32 channelColor(int channel);

    int _channel = ImageSettings::CurveRGB;

    // Point being dragged, -1 when none, and its position relative to the
    // mouse when the drag started.
    int _draggedPoint = -1;
    ImVec2 _dragOffset = ImVec2(0.0f, 0.0f);

    static constexpr std::array<const char*, ImageSettings::CurveCount> ChannelNames = {
        "RGB", "Red", "Green", "Blue"
    };

    // Height of the plot relative to its width.
    static constexpr float AspectRatio = 0.75f;
};
