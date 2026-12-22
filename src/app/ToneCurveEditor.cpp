#include <app/ToneCurveEditor.h>
#include <app/Translation.h>

#include <algorithm>
#include <cmath>
#include <vector>


namespace {

// Contrast curves of Lightroom
const ToneCurve MEDIUM_CONTRAST(std::vector<ToneCurve::Point>{
    { 0.0f, 0.0f }, { 0.125f, 0.086f }, { 0.25f, 0.22f }, { 0.5f, 0.5f }, { 0.75f, 0.77f }, { 1.0f, 1.0f }
});

const ToneCurve STRONG_CONTRAST(std::vector<ToneCurve::Point>{
    { 0.0f, 0.0f }, { 0.125f, 0.063f }, { 0.25f, 0.196f }, { 0.5f, 0.5f }, { 0.75f, 0.792f }, { 1.0f, 1.0f }
});

// Lifted blacks and softened whites
const ToneCurve FADED(std::vector<ToneCurve::Point>{
    { 0.0f, 0.08f }, { 0.25f, 0.25f }, { 0.75f, 0.77f }, { 1.0f, 0.95f }
});

} // namespace


bool ToneCurveEditor::draw(Curves& curves, const HistogramData& histogram)
{
    const ImGuiStyle& style = ImGui::GetStyle();

    channelButtons(curves);

    const float width = std::max(ImGui::GetContentRegionAvail().x, 1.0f);
    const ImVec2 frameSize(width, std::round(width * AspectRatio));
    const ImVec2 frameMin = ImGui::GetCursorScreenPos();
    const ImVec2 frameMax(frameMin.x + frameSize.x, frameMin.y + frameSize.y);

    ImGui::InvisibleButton("##ToneCurve", frameSize);

    // Margin around the plot, to grab the points at its ends.
    const float margin = std::round(ImGui::GetFontSize() * 0.4f);
    const ImVec2 plotMin(frameMin.x + margin, frameMin.y + margin);
    const ImVec2 plotSize(std::max(frameSize.x - 2.0f * margin, 1.0f), std::max(frameSize.y - 2.0f * margin, 1.0f));

    bool changed = editPoints(curves[_channel], plotMin, plotSize);
    const int hovered = ImGui::IsItemHovered() ? hoveredPoint(curves[_channel], plotMin, plotSize) : -1;

    changed |= contextMenu(curves);

    ImDrawList* drawList = ImGui::GetWindowDrawList();

    drawList->AddRectFilled(frameMin, frameMax, ImGui::GetColorU32(ImGuiCol_FrameBg), style.FrameRounding);
    drawList->PushClipRect(frameMin, frameMax, true);

    drawHistogram(drawList, histogram, plotMin, plotSize);

    // Quarter tones grid, and the diagonal: the curve which changes nothing.
    const ImU32 gridColor = ImGui::GetColorU32(ImGuiCol_Border, 0.5f);

    for (int i = 0; i <= 4; ++i) {
        const float t = (float)i / 4.0f;

        drawList->AddLine(toScreen(t, 0.0f, plotMin, plotSize), toScreen(t, 1.0f, plotMin, plotSize), gridColor);
        drawList->AddLine(toScreen(0.0f, t, plotMin, plotSize), toScreen(1.0f, t, plotMin, plotSize), gridColor);
    }

    drawList->AddLine(toScreen(0.0f, 0.0f, plotMin, plotSize), toScreen(1.0f, 1.0f, plotMin, plotSize), gridColor);

    // The other curves are only shown when they are in use.
    const float lineWidth = std::max(ImGui::GetFontSize() / 12.0f, 1.0f);

    for (int channel = 0; channel < ImageSettings::CurveCount; ++channel) {
        if (channel != _channel && !curves[channel].isIdentity()) {
            drawCurve(drawList, curves[channel], plotMin, plotSize, ImGui::GetColorU32(channelColor(channel), 0.4f), lineWidth);
        }
    }

    const ImU32 color = ImGui::GetColorU32(channelColor(_channel));

    drawCurve(drawList, curves[_channel], plotMin, plotSize, color, 1.5f * lineWidth);

    const int activePoint = (_draggedPoint >= 0) ? _draggedPoint : hovered;
    const std::vector<ToneCurve::Point>& points = curves[_channel].points();

    for (size_t i = 0; i < points.size(); ++i) {
        const ImVec2 center = toScreen(points[i].x, points[i].y, plotMin, plotSize);
        const float radius = ImGui::GetFontSize() * ((int)i == activePoint ? 0.28f : 0.2f);

        drawList->AddCircleFilled(center, radius, ImGui::GetColorU32(ImGuiCol_WindowBg));
        drawList->AddCircle(center, radius, color, 0, lineWidth);
    }

    drawList->PopClipRect();

    valueLabel(curves[_channel], activePoint);

    return changed;
}


void ToneCurveEditor::channelButtons(const Curves& curves)
{
    const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
    const float count = (float)ImageSettings::CurveCount;
    const float width = std::max((ImGui::GetContentRegionAvail().x - (count - 1.0f) * spacing) / count, 1.0f);

    for (int channel = 0; channel < ImageSettings::CurveCount; ++channel) {
        const bool selected = channel == _channel;

        if (channel > 0) {
            ImGui::SameLine(0.0f, spacing);
        }

        if (selected) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        }

        ImGui::PushStyleColor(ImGuiCol_Text, channelColor(channel));

        if (ImGui::Button(trLabel(ChannelNames[channel]), ImVec2(width, 0.0f))) {
            _channel = channel;
            _draggedPoint = -1;
        }

        ImGui::PopStyleColor(selected ? 2 : 1);

        // Mark of the curves in use
        if (!curves[channel].isIdentity()) {
            const ImVec2 min = ImGui::GetItemRectMin();
            const ImVec2 max = ImGui::GetItemRectMax();
            const float height = std::max(ImGui::GetFontSize() / 8.0f, 1.0f);

            ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(min.x, max.y - height), max, ImGui::GetColorU32(channelColor(channel)));
        }
    }
}


bool ToneCurveEditor::editPoints(ToneCurve& curve, const ImVec2& plotMin, const ImVec2& plotSize)
{
    const ImVec2 mouse = ImGui::GetIO().MousePos;

    if (!ImGui::IsItemActive()) {
        _draggedPoint = -1;
    }

    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        const int point = hoveredPoint(curve, plotMin, plotSize);

        if (point >= 0) {
            _draggedPoint = -1;

            const size_t count = curve.points().size();
            curve.removePoint(point);

            return curve.points().size() != count;
        }
    }

    bool changed = false;

    if (ImGui::IsItemActivated()) {
        _draggedPoint = hoveredPoint(curve, plotMin, plotSize);

        if (_draggedPoint < 0) {
            _draggedPoint = curve.addPoint((mouse.x - plotMin.x) / plotSize.x);
            changed = _draggedPoint >= 0;
        }

        if (_draggedPoint >= 0) {
            const ToneCurve::Point& point = curve.points()[_draggedPoint];
            const ImVec2 position = toScreen(point.x, point.y, plotMin, plotSize);

            _dragOffset = ImVec2(position.x - mouse.x, position.y - mouse.y);
        }
    }

    // The settings may change during a drag (e.g. the point is removed by a
    // paste): the index is checked again.
    if (_draggedPoint < 0 || _draggedPoint >= (int)curve.points().size() || !ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
        return changed;
    }

    const ToneCurve::Point before = curve.points()[_draggedPoint];

    curve.movePoint(
        _draggedPoint,
        (mouse.x + _dragOffset.x - plotMin.x) / plotSize.x,
        1.0f - (mouse.y + _dragOffset.y - plotMin.y) / plotSize.y
    );

    return changed || !(curve.points()[_draggedPoint] == before);
}


bool ToneCurveEditor::contextMenu(Curves& curves)
{
    bool changed = false;

    if (ImGui::BeginPopupContextItem("ToneCurveOptions")) {
        const auto curveItem = [&](const char* label, const ToneCurve& curve) {
            if (ImGui::MenuItem(trLabel(label), nullptr, curves[_channel] == curve)) {
                curves[_channel] = curve;
                changed = true;
            }
        };

        curveItem("Linear",             ToneCurve());
        curveItem("Medium Contrast",    MEDIUM_CONTRAST);
        curveItem("Strong Contrast",    STRONG_CONTRAST);
        curveItem("Faded",              FADED);

        ImGui::Separator();

        if (ImGui::MenuItem(trLabel("Reset All Curves"))) {
            curves = Curves();
            changed = true;
        }

        ImGui::EndPopup();
    }

    return changed;
}


void ToneCurveEditor::valueLabel(const ToneCurve& curve, int point) const
{
    // The line is always there so that the layout does not move.
    if (point < 0 || point >= (int)curve.points().size()) {
        ImGui::TextDisabled("%s", tr("Click to add a point"));
        return;
    }

    const ToneCurve::Point& p = curve.points()[point];

    ImGui::Text(tr("Input %.0f"), p.x * 255.0f);
    ImGui::SameLine();
    ImGui::Text(tr("Output %.0f"), p.y * 255.0f);
}


void ToneCurveEditor::drawHistogram(
    ImDrawList* drawList,
    const HistogramData& histogram,
    const ImVec2& plotMin,
    const ImVec2& plotSize) const
{
    if (!histogram.valid) {
        return;
    }

    constexpr uint32_t nBins = HistogramData::BinCount;

    static constexpr std::array<uint32_t, ImageSettings::CurveCount> channels = {
        HistogramData::Luminance, HistogramData::Red, HistogramData::Green, HistogramData::Blue
    };

    const auto& bins = histogram.bins[channels[_channel]];

    // Scale without the clipped values, as HistogramView.
    const float maxCount = (float)std::max(*std::max_element(bins.begin() + 1, bins.end() - 1), 1u);
    const ImU32 color = ImGui::GetColorU32(channelColor(_channel), 0.15f);

    for (uint32_t i = 0; i < nBins; ++i) {
        const float height = std::min((float)bins[i] / maxCount, 1.0f);

        drawList->AddRectFilled(
            toScreen((float)i / (float)nBins, height, plotMin, plotSize),
            toScreen((float)(i + 1) / (float)nBins, 0.0f, plotMin, plotSize),
            color
        );
    }
}


void ToneCurveEditor::drawCurve(
    ImDrawList* drawList,
    const ToneCurve& curve,
    const ImVec2& plotMin,
    const ImVec2& plotSize,
    ImU32 color,
    float thickness) const
{
    constexpr int N_POINTS = 129;

    const std::vector<float> values = curve.sample(N_POINTS);
    ImVec2 points[N_POINTS];

    for (int i = 0; i < N_POINTS; ++i) {
        points[i] = toScreen((float)i / (float)(N_POINTS - 1), values[i], plotMin, plotSize);
    }

    drawList->AddPolyline(points, N_POINTS, color, ImDrawFlags_None, thickness);
}


int ToneCurveEditor::hoveredPoint(const ToneCurve& curve, const ImVec2& plotMin, const ImVec2& plotSize) const
{
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const float maxDistance = ImGui::GetFontSize() * 0.6f;

    int hovered = -1;
    float hoveredDistance = maxDistance;

    for (size_t i = 0; i < curve.points().size(); ++i) {
        const ImVec2 position = toScreen(curve.points()[i].x, curve.points()[i].y, plotMin, plotSize);
        const float distance = std::hypot(position.x - mouse.x, position.y - mouse.y);

        if (distance < hoveredDistance) {
            hovered = (int)i;
            hoveredDistance = distance;
        }
    }

    return hovered;
}


ImVec2 ToneCurveEditor::toScreen(float x, float y, const ImVec2& plotMin, const ImVec2& plotSize)
{
    return ImVec2(plotMin.x + x * plotSize.x, plotMin.y + (1.0f - y) * plotSize.y);
}


ImU32 ToneCurveEditor::channelColor(int channel)
{
    static constexpr std::array<ImU32, ImageSettings::CurveCount> colors = {
        IM_COL32(230, 230, 230, 255),
        IM_COL32(235,  95,  95, 255),
        IM_COL32(100, 205, 100, 255),
        IM_COL32(105, 145, 250, 255)
    };

    return colors[channel];
}
