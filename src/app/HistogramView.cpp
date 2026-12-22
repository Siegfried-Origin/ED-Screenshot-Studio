#include <app/HistogramView.h>
#include <app/Translation.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>


float HistogramView::minHeight()
{
    return MinHeight * ImGui::GetFontSize() + ImGui::GetTextLineHeightWithSpacing();
}


float HistogramView::maxHeight(float width)
{
    return std::max(std::round(width * AspectRatio) + ImGui::GetTextLineHeightWithSpacing(), minHeight());
}


HistogramView::ToneZone HistogramView::draw(const HistogramData& histogram, const ToneControls* tones)
{
    const ImGuiStyle& style = ImGui::GetStyle();

    // Reduced to fit in a short panel, with the label below when it is shown.
    const ImVec2 available = ImGui::GetContentRegionAvail();
    const float labelHeight = tones ? ImGui::GetTextLineHeightWithSpacing() : 0.0f;
    const float minHeight = MinHeight * ImGui::GetFontSize();

    const float width = std::max(available.x, 1.0f);
    const float height = std::clamp(std::round(width * AspectRatio), 1.0f, std::max(available.y - labelHeight, minHeight));
    const ImVec2 size(width, height);

    const ImVec2 frameMin = ImGui::GetCursorScreenPos();
    const ImVec2 frameMax(frameMin.x + size.x, frameMin.y + size.y);

    ImGui::InvisibleButton("##Histogram", size);
    const bool hovered = ImGui::IsItemHovered();

    contextMenu();

    // Plot area, inside the frame border.
    const ImVec2 plotMin(frameMin.x + 1.0f, frameMin.y + 1.0f);
    const ImVec2 plotMax(frameMax.x - 1.0f, frameMax.y - 1.0f);
    const float plotWidth = plotMax.x - plotMin.x;
    const float plotHeight = plotMax.y - plotMin.y;

    // Tone zones
    ToneZone hoveredZone = ToneZoneCount;
    ToneZone editedZone = ToneZoneCount;

    if (tones) {
        if (hovered) {
            hoveredZone = toneZoneAt((ImGui::GetIO().MousePos.x - plotMin.x) / plotWidth);
        }

        editedZone = editTones(*tones, plotWidth, hoveredZone);
    }
    else {
        _draggedZone = ToneZoneCount;
    }

    // Zone shown: the dragged one, else the one under the mouse.
    const ToneZone shownZone = (_draggedZone != ToneZoneCount) ? _draggedZone : hoveredZone;

    ImDrawList* drawList = ImGui::GetWindowDrawList();

    drawList->AddRectFilled(frameMin, frameMax, ImGui::GetColorU32(ImGuiCol_FrameBg), style.FrameRounding);

    if (shownZone != ToneZoneCount) {
        drawList->AddRectFilled(
            ImVec2(plotMin.x + plotWidth * ToneZoneBounds[shownZone],     plotMin.y),
            ImVec2(plotMin.x + plotWidth * ToneZoneBounds[shownZone + 1], plotMax.y),
            ImGui::GetColorU32(ImGuiCol_HeaderHovered, 0.35f)
        );
    }

    // Quarter tones grid
    const ImU32 gridColor = ImGui::GetColorU32(ImGuiCol_Border, 0.5f);

    for (int i = 1; i < 4; ++i) {
        const float x = std::round(plotMin.x + plotWidth * (float)i / 4.0f);
        drawList->AddLine(ImVec2(x, plotMin.y), ImVec2(x, plotMax.y), gridColor);
    }

    if (histogram.valid && histogram.pixelCount > 0 && (_showRGB || _showLuminance)) {
        constexpr uint32_t nBins = HistogramData::BinCount;

        // Scale on the most populated bin, clipped values excepted: a black
        // sky or a blown out sun would flatten the rest of the histogram.
        // Their bars are cut and the clipping indicators show them.
        float maxCount = 1.0f;

        for (uint32_t c = 0; c < HistogramData::ChannelCount; ++c) {
            const bool shown = (c == HistogramData::Luminance) ? _showLuminance : _showRGB;

            if (!shown) {
                continue;
            }

            for (uint32_t i = 1; i < nBins - 1; ++i) {
                maxCount = std::max(maxCount, (float)histogram.bins[c][i]);
            }
        }

        const float binWidth = plotWidth / (float)nBins;

        auto barTop = [&](float height) {
            return plotMax.y - height * plotHeight;
        };

        drawList->PushClipRect(plotMin, plotMax, true);

        if (_showRGB) {
            for (uint32_t i = 0; i < nBins; ++i) {
                const float x0 = plotMin.x + binWidth * (float)i;
                const float x1 = x0 + binWidth;

                // Channels sorted by height: the lowest part of the bar is
                // shared by the 3 channels, the middle one by the 2 highest,
                // the top one belongs to the highest only.
                std::array<std::pair<float, unsigned int>, 3> heights = { {
                    { barHeight(histogram.bins[HistogramData::Red][i],   maxCount), 1u << HistogramData::Red },
                    { barHeight(histogram.bins[HistogramData::Green][i], maxCount), 1u << HistogramData::Green },
                    { barHeight(histogram.bins[HistogramData::Blue][i],  maxCount), 1u << HistogramData::Blue }
                } };

                std::sort(heights.begin(), heights.end());

                float bottom = 0.0f;
                unsigned int mask = 0x7;

                for (const auto& [height, channel] : heights) {
                    if (height > bottom) {
                        drawList->AddRectFilled(
                            ImVec2(x0, barTop(height)),
                            ImVec2(x1, barTop(bottom)),
                            channelMixColor(mask)
                        );

                        bottom = height;
                    }

                    mask &= ~channel;
                }
            }
        }

        if (_showLuminance) {
            const std::array<uint32_t, nBins>& luminance = histogram.bins[HistogramData::Luminance];

            if (_showRGB) {
                // Outline over the colors
                ImVec2 points[nBins];

                for (uint32_t i = 0; i < nBins; ++i) {
                    points[i] = ImVec2(
                        plotMin.x + binWidth * ((float)i + 0.5f),
                        barTop(barHeight(luminance[i], maxCount))
                    );
                }

                drawList->AddPolyline(points, (int)nBins, IM_COL32(240, 240, 240, 220), ImDrawFlags_None, 1.0f);
            }
            else {
                for (uint32_t i = 0; i < nBins; ++i) {
                    const float x0 = plotMin.x + binWidth * (float)i;

                    drawList->AddRectFilled(
                        ImVec2(x0, barTop(barHeight(luminance[i], maxCount))),
                        ImVec2(x0 + binWidth, plotMax.y),
                        channelMixColor(0x7)
                    );
                }
            }
        }

        drawList->PopClipRect();

        // Clipping indicators
        const float indicatorSize = std::round(ImGui::GetFontSize() * 0.5f);
        const ImVec2 indicatorMargin(style.FramePadding.x * 0.5f, style.FramePadding.x * 0.5f);

        drawClippingIndicator(
            drawList,
            ImVec2(plotMin.x + indicatorMargin.x, plotMin.y + indicatorMargin.y),
            indicatorSize,
            false,
            clippedChannels(histogram, 0)
        );

        drawClippingIndicator(
            drawList,
            ImVec2(plotMax.x - indicatorMargin.x, plotMin.y + indicatorMargin.y),
            indicatorSize,
            true,
            clippedChannels(histogram, nBins - 1)
        );

        if (hovered && _draggedZone == ToneZoneCount) {
            const float t = (ImGui::GetIO().MousePos.x - plotMin.x) / plotWidth;
            const uint32_t bin = (uint32_t)std::clamp((int)(t * (float)nBins), 0, (int)nBins - 1);

            tooltip(histogram, bin);
        }
    }

    if (tones) {
        toneLabel(tones, shownZone);
    }

    return editedZone;
}


HistogramView::ToneZone HistogramView::toneZoneAt(float x)
{
    for (int zone = 0; zone < ToneZoneCount - 1; ++zone) {
        if (x < ToneZoneBounds[zone + 1]) {
            return static_cast<ToneZone>(zone);
        }
    }

    return static_cast<ToneZone>(ToneZoneCount - 1);
}


HistogramView::ToneZone HistogramView::editTones(const ToneControls& tones, float plotWidth, ToneZone hoveredZone)
{
    const ImGuiIO& io = ImGui::GetIO();

    // The zone is the one clicked for the whole drag, wherever the mouse goes.
    if (ImGui::IsItemActivated()) {
        _draggedZone = hoveredZone;
    }
    else if (!ImGui::IsItemActive()) {
        _draggedZone = ToneZoneCount;
    }

    if (hoveredZone != ToneZoneCount || _draggedZone != ToneZoneCount) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    }

    // Double click: back to the default value.
    if (hoveredZone != ToneZoneCount && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        const ToneControl& tone = tones[hoveredZone];

        if (*tone.value != tone.defaultValue) {
            *tone.value = tone.defaultValue;
            return hoveredZone;
        }

        return ToneZoneCount;
    }

    if (_draggedZone == ToneZoneCount || io.MouseDelta.x == 0.0f) {
        return ToneZoneCount;
    }

    const ToneControl& tone = tones[_draggedZone];
    const float value = std::clamp(
        *tone.value + io.MouseDelta.x / plotWidth * tone.dragRange,
        tone.minValue,
        tone.maxValue
    );

    if (value == *tone.value) {
        return ToneZoneCount;
    }

    *tone.value = value;

    return _draggedZone;
}


void HistogramView::toneLabel(const ToneControls* tones, ToneZone zone) const
{
    // The line is always there so that the layout does not move.
    if (zone == ToneZoneCount) {
        ImGui::TextDisabled("%s", tr("Drag on the histogram to adjust the tones"));
        return;
    }

    const ToneControl& tone = (*tones)[zone];

    char value[32];
    snprintf(value, sizeof(value), tone.format, *tone.value * tone.displayScale);

    ImGui::Text("%s", tr(ToneZoneNames[zone]));
    ImGui::SameLine();
    ImGui::TextDisabled("%s", value);
}


void HistogramView::contextMenu()
{
    if (ImGui::BeginPopupContextItem("HistogramOptions")) {
        ImGui::MenuItem(trLabel("RGB Channels"), nullptr, &_showRGB);
        ImGui::MenuItem(trLabel("Luminance"), nullptr, &_showLuminance);
        ImGui::Separator();
        ImGui::MenuItem(trLabel("Logarithmic Scale"), nullptr, &_logarithmic);
        ImGui::EndPopup();
    }
}


void HistogramView::drawClippingIndicator(
    ImDrawList* drawList,
    const ImVec2& corner,
    float size,
    bool right,
    unsigned int channelMask) const
{
    // Right triangle in the corner, pointing outward.
    const float direction = right ? -1.0f : 1.0f;

    const ImVec2 a = corner;
    const ImVec2 b(corner.x + direction * size, corner.y);
    const ImVec2 c(corner.x, corner.y + size);

    if (channelMask != 0) {
        drawList->AddTriangleFilled(a, b, c, channelMixColor(channelMask));
    }
    else {
        drawList->AddTriangle(a, b, c, ImGui::GetColorU32(ImGuiCol_TextDisabled));
    }
}


void HistogramView::tooltip(const HistogramData& histogram, uint32_t bin) const
{
    const float toPercent = 100.0f / (float)histogram.pixelCount;

    ImGui::BeginTooltip();

    ImGui::Text(tr("Value: %u"), bin);

    if (_showRGB) {
        ImGui::Text(tr("R: %.2f%%  G: %.2f%%  B: %.2f%%"),
            (float)histogram.bins[HistogramData::Red][bin]   * toPercent,
            (float)histogram.bins[HistogramData::Green][bin] * toPercent,
            (float)histogram.bins[HistogramData::Blue][bin]  * toPercent
        );
    }

    if (_showLuminance) {
        ImGui::Text(tr("Luminance: %.2f%%"), (float)histogram.bins[HistogramData::Luminance][bin] * toPercent);
    }

    ImGui::TextDisabled(tr("%llu pixels"), (unsigned long long)histogram.pixelCount);

    ImGui::EndTooltip();
}


float HistogramView::barHeight(uint32_t count, float maxCount) const
{
    if (_logarithmic) {
        return std::min(std::log1p((float)count) / std::log1p(maxCount), 1.0f);
    }

    return std::min((float)count / maxCount, 1.0f);
}


unsigned int HistogramView::clippedChannels(const HistogramData& histogram, uint32_t bin)
{
    unsigned int mask = 0;

    for (uint32_t c : { HistogramData::Red, HistogramData::Green, HistogramData::Blue }) {
        if (histogram.bins[c][bin] > 0) {
            mask |= 1u << c;
        }
    }

    return mask;
}


ImU32 HistogramView::channelMixColor(unsigned int channelMask)
{
    // Indexed by the channel mask: bit 0 red, bit 1 green, bit 2 blue.
    static constexpr ImU32 colors[8] = {
        IM_COL32(  0,   0,   0,   0),   // None
        IM_COL32(220,  70,  70, 220),   // Red
        IM_COL32( 80, 190,  80, 220),   // Green
        IM_COL32(210, 200,  70, 220),   // Red + Green: yellow
        IM_COL32( 70, 110, 230, 220),   // Blue
        IM_COL32(200,  80, 200, 220),   // Red + Blue: magenta
        IM_COL32( 70, 190, 200, 220),   // Green + Blue: cyan
        IM_COL32(170, 170, 170, 220)    // All: gray
    };

    return colors[channelMask & 0x7];
}
