#include <app/Widgets.h>

#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <string>


namespace {

// Width of the label column, relative to the one of the row.
constexpr float LabelWidthRatio = 0.36f;

// Width of the value column, in font sizes.
constexpr float ValueWidth = 3.4f;

// Size of the slider track and grab, in font sizes.
constexpr float TrackHeight = 0.22f;
constexpr float GradientTrackHeight = 0.36f;
constexpr float GrabRadius = 0.38f;


struct RowLayout
{
    ImRect row;
    ImRect label;
    ImRect widget;  // Between the label and the value
    ImRect value;
};


RowLayout nextRow()
{
    const ImGuiStyle& style = ImGui::GetStyle();

    const ImVec2 min = ImGui::GetCursorScreenPos();
    const float width = std::max(ImGui::GetContentRegionAvail().x, 1.0f);
    const float bottom = min.y + ImGui::GetFrameHeight();

    const float spacing = style.ItemInnerSpacing.x;
    const float labelEnd = min.x + std::floor(LabelWidthRatio * width);
    const float valueStart = min.x + width - std::floor(ValueWidth * ImGui::GetFontSize());

    RowLayout layout;
    layout.row      = ImRect(min.x, min.y, min.x + width, bottom);
    layout.label    = ImRect(min.x, min.y, labelEnd, bottom);
    layout.widget   = ImRect(labelEnd + spacing, min.y, std::max(valueStart - 0.5f * spacing, labelEnd + spacing + 1.0f), bottom);
    layout.value    = ImRect(valueStart, min.y, min.x + width, bottom);

    return layout;
}


// Draws the label of a row, cut with an ellipsis when it is too long. Returns
// true when it is cut.
bool renderRowLabel(const char* label, const ImRect& bounds)
{
    const char* labelEnd = ImGui::FindRenderedTextEnd(label);
    const ImVec2 size = ImGui::CalcTextSize(label, labelEnd);
    const ImVec2 position(bounds.Min.x, bounds.Min.y + ImGui::GetStyle().FramePadding.y);

    ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(), position, bounds.Max, bounds.Max.x, label, labelEnd, &size);

    return size.x > bounds.GetWidth();
}


// Label of the widget of a row: it has the same ID suffix, but is not shown.
std::string hiddenLabel(const char* label)
{
    return std::string("##") + label;
}


void renderTrack(const RowLayout& layout, const ImRect& grab, float origin, const SliderGradient* gradient, bool highlighted)
{
    ImDrawList* drawList = ImGui::GetWindowDrawList();

    const float fontSize = ImGui::GetFontSize();
    const float height = std::max(std::round(fontSize * (gradient ? GradientTrackHeight : TrackHeight)), 2.0f);
    const float centerY = std::floor(layout.widget.GetCenter().y);
    const float rounding = 0.5f * height;

    const ImVec2 min(layout.widget.Min.x, centerY - std::floor(0.5f * height));
    const ImVec2 max(layout.widget.Max.x, min.y + height);
    const float grabX = grab.GetCenter().x;

    if (gradient) {
        // GetColorU32() applies the style alpha, so the gradient fades when
        // the slider is disabled.
        const int vtxBegin = drawList->VtxBuffer.Size;
        drawList->AddRectFilled(min, max, IM_COL32_WHITE, rounding);
        const int vtxEnd = drawList->VtxBuffer.Size;

        ImGui::ShadeVertsLinearColorGradientKeepAlpha(
            drawList, vtxBegin, vtxEnd,
            min, ImVec2(max.x, min.y),
            ImGui::GetColorU32(gradient->left),
            ImGui::GetColorU32(gradient->right)
        );
    }
    else {
        drawList->AddRectFilled(min, max, ImGui::GetColorU32(highlighted ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg), rounding);

        // Same margins as the ones of ImGui::SliderBehavior().
        const float margin = 2.0f + 0.5f * grab.GetWidth();
        const float originX = ImLerp(min.x + margin, max.x - margin, origin);

        // The fill starts at the end of the track when the origin is there.
        const float fillStart = (origin <= 0.0f) ? min.x : originX;

        if (std::abs(grabX - originX) >= 1.0f) {
            drawList->AddRectFilled(
                ImVec2(std::min(fillStart, grabX), min.y),
                ImVec2(std::max(fillStart, grabX), max.y),
                ImGui::GetColorU32(ImGuiCol_SliderGrab),
                rounding
            );
        }
    }

    // The ring separates the grab from the track.
    const float radius = std::max(std::round(fontSize * GrabRadius), 3.0f);
    const ImVec2 center(grabX, 0.5f * (min.y + max.y));

    drawList->AddCircleFilled(center, radius + std::max(fontSize / 12.0f, 1.0f), ImGui::GetColorU32(ImGuiCol_WindowBg));
    drawList->AddCircleFilled(center, radius, ImGui::GetColorU32(highlighted ? ImGuiCol_Text : ImGuiCol_CheckMark));
}


// Slider of a row. origin is the position of the default value on the track,
// in [0, 1], and isDefault tells if the current value is this one. Follows ImGui::SliderScalar(), with another layout.
bool sliderRow(
    const char* label,
    ImGuiDataType dataType,
    void* value,
    const void* minValue,
    const void* maxValue,
    float origin,
    bool isDefault,
    const char* format,
    const SliderGradient* gradient = nullptr)
{
    ImGuiWindow* window = ImGui::GetCurrentWindow();

    if (window->SkipItems) {
        return false;
    }

    ImGuiContext& g = *ImGui::GetCurrentContext();

    // The text input below draws its label, which must have the same ID.
    const std::string inputLabel = hiddenLabel(label);
    const ImGuiID id = window->GetID(inputLabel.c_str());
    const RowLayout layout = nextRow();

    ImGui::ItemSize(layout.row, ImGui::GetStyle().FramePadding.y);

    if (!ImGui::ItemAdd(layout.row, id, nullptr, ImGuiItemFlags_Inputable)) {
        return false;
    }

    // The label only reacts to the double click, see sliderDoubleClicked().
    const bool rowHovered = ImGui::ItemHoverable(layout.row, id, g.LastItemData.ItemFlags);
    const bool hovered = rowHovered && g.IO.MousePos.x >= layout.widget.Min.x;
    const bool valueHovered = hovered && g.IO.MousePos.x >= layout.value.Min.x;

    bool typing = ImGui::TempInputIsActive(id);

    if (!typing) {
        const bool clicked = hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left, ImGuiInputFlags_None, id);
        const bool activated = clicked || g.NavActivateId == id;

        if (clicked) {
            ImGui::SetKeyOwner(ImGuiKey_MouseLeft, id);
        }

        typing =
            (clicked && (valueHovered || g.IO.KeyCtrl)) ||
            (g.NavActivateId == id && (g.NavActivateFlags & ImGuiActivateFlags_PreferInput));

        if (activated && !typing) {
            ImGui::SetActiveID(id, window);
            ImGui::SetFocusID(id, window);
            ImGui::FocusWindow(window);
            g.ActiveIdUsingNavDirMask |= (1 << ImGuiDir_Left) | (1 << ImGuiDir_Right);
        }
    }

    // While typing, the slider is only drawn: it must not take the mouse.
    ImRect grab;
    bool changed = false;

    ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, 2.0f * std::round(ImGui::GetFontSize() * GrabRadius));

    if (typing) {
        const ImGuiID inactiveId = window->GetID("##Inactive");
        ImGui::SliderBehavior(layout.widget, inactiveId, dataType, value, minValue, maxValue, format, ImGuiSliderFlags_None, &grab);
    }
    else {
        changed = ImGui::SliderBehavior(layout.widget, id, dataType, value, minValue, maxValue, format, ImGuiSliderFlags_None, &grab);
    }

    ImGui::PopStyleVar();

    if (changed) {
        ImGui::MarkItemEdited(id);
    }

    ImGui::RenderNavCursor(layout.row, id);

    const bool labelCut = renderRowLabel(label, layout.label);

    renderTrack(layout, grab, origin, gradient, !typing && (g.ActiveId == id || (hovered && !valueHovered)));

    if (typing) {
        return ImGui::TempInputScalar(layout.value, id, inputLabel.c_str(), dataType, value, format, minValue, maxValue);
    }

    if (valueHovered && g.ActiveId != id) {
        ImGui::GetWindowDrawList()->AddRectFilled(
            layout.value.Min, layout.value.Max, ImGui::GetColorU32(ImGuiCol_FrameBgHovered), ImGui::GetStyle().FrameRounding
        );

        ImGui::SetMouseCursor(ImGuiMouseCursor_TextInput);
    }

    char text[64];
    const char* textEnd = text + ImGui::DataTypeFormatString(text, IM_COUNTOF(text), dataType, value, format);
    const float paddingX = ImGui::GetStyle().FramePadding.x;

    // The settings left to their default value are dimmed.
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(isDefault ? ImGuiCol_TextDisabled : ImGuiCol_Text));

    ImGui::RenderTextClipped(
        ImVec2(layout.value.Min.x, layout.value.Min.y),
        ImVec2(layout.value.Max.x - paddingX, layout.value.Max.y),
        text, textEnd, nullptr, ImVec2(1.0f, 0.5f)
    );

    ImGui::PopStyleColor();

    if (labelCut && rowHovered && g.IO.MousePos.x < layout.label.Max.x) {
        ImGui::SetItemTooltip("%.*s", (int)(ImGui::FindRenderedTextEnd(label) - label), label);
    }

    return changed;
}


// Position of the default value on the track.
float sliderOrigin(float defaultValue, float minValue, float maxValue)
{
    return (defaultValue - minValue) / (maxValue - minValue);
}


// Slider of a value shown with another scale, whole numbers only.
bool scaledSlider(
    const char* label,
    float* value,
    float defaultValue,
    float scale,
    float minShown,
    float maxShown,
    const SliderGradient* gradient = nullptr)
{
    float shown = *value * scale;

    // No "-0" for the values which are rounded to 0.
    if (std::abs(shown) < 0.5f) {
        shown = 0.0f;
    }

    const bool changed = sliderRow(
        label, ImGuiDataType_Float, &shown, &minShown, &maxShown,
        sliderOrigin(defaultValue * scale, minShown, maxShown), *value == defaultValue, "%.0f", gradient
    );

    if (sliderDoubleClicked()) {
        *value = defaultValue;
        return true;
    }

    if (changed) {
        *value = shown / scale;
    }

    return changed;
}

} // namespace


bool sliderWithDefault(const char* label, float* value, float defaultValue, float minValue, float maxValue, const char* format)
{
    const bool changed = sliderRow(
        label, ImGuiDataType_Float, value, &minValue, &maxValue,
        sliderOrigin(defaultValue, minValue, maxValue), *value == defaultValue, format
    );

    if (sliderDoubleClicked()) {
        *value = defaultValue;
        return true;
    }

    return changed;
}


bool sliderWithDefault(const char* label, int* value, int defaultValue, int minValue, int maxValue)
{
    const bool changed = sliderRow(
        label, ImGuiDataType_S32, value, &minValue, &maxValue,
        sliderOrigin((float)defaultValue, (float)minValue, (float)maxValue), *value == defaultValue, "%d"
    );

    if (sliderDoubleClicked()) {
        *value = defaultValue;
        return true;
    }

    return changed;
}


bool adjustmentSlider(const char* label, float* value, const SliderGradient* gradient)
{
    return scaledSlider(label, value, 0.0f, 100.0f, -100.0f, 100.0f, gradient);
}


bool amountSlider(const char* label, float* value, float defaultValue, float maxValue, float exponent)
{
    if (exponent == 1.0f) {
        return scaledSlider(label, value, defaultValue, 100.0f / maxValue, 0.0f, 100.0f);
    }

    // A value above the maximum (from an older scale) shows above 100 and
    // stays as it is until the slider is moved.
    const auto shownValue = [&](float v) {
        return 100.0f * std::pow(std::max(v / maxValue, 0.0f), 1.0f / exponent);
    };

    float shown = shownValue(*value);
    const float minShown = 0.0f;
    const float maxShown = 100.0f;

    const bool changed = sliderRow(
        label, ImGuiDataType_Float, &shown, &minShown, &maxShown,
        sliderOrigin(shownValue(defaultValue), minShown, maxShown), *value == defaultValue, "%.0f"
    );

    if (sliderDoubleClicked()) {
        *value = defaultValue;
        return true;
    }

    if (changed) {
        *value = maxValue * std::pow(shown / 100.0f, exponent);
    }

    return changed;
}


void rowLabel(const char* label)
{
    const RowLayout layout = nextRow();

    if (renderRowLabel(label, layout.label) && ImGui::IsMouseHoveringRect(layout.label.Min, layout.label.Max) && ImGui::IsWindowHovered()) {
        ImGui::SetTooltip("%.*s", (int)(ImGui::FindRenderedTextEnd(label) - label), label);
    }

    ImGui::SetCursorScreenPos(ImVec2(layout.widget.Min.x, layout.row.Min.y));
    ImGui::SetNextItemWidth(layout.row.Max.x - layout.widget.Min.x);
}


bool comboRow(const char* label, int* value, const char* items)
{
    rowLabel(label);

    return ImGui::Combo(hiddenLabel(label).c_str(), value, items);
}


bool checkboxRow(const char* label, bool* value)
{
    rowLabel(label);

    return ImGui::Checkbox(hiddenLabel(label).c_str(), value);
}


bool colorRow(const char* label, float color[3])
{
    rowLabel(label);

    return ImGui::ColorEdit3(hiddenLabel(label).c_str(), color, ImGuiColorEditFlags_NoInputs);
}


void hintText(const char* text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}


void sameLineIfFits(const char* buttonLabel)
{
    const ImGuiStyle& style = ImGui::GetStyle();
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    const float width = ImGui::CalcTextSize(buttonLabel, nullptr, true).x + 2.0f * style.FramePadding.x;

    if (ImGui::GetItemRectMax().x + style.ItemSpacing.x + width <= right) {
        ImGui::SameLine();
    }
}


void hideDockCloseButton()
{
    ImGuiWindowClass windowClass;
    windowClass.DockNodeFlagsOverrideSet = ImGuiDockNodeFlags_NoCloseButton;

    ImGui::SetNextWindowClass(&windowClass);
}


void itemTooltip(const char* text)
{
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("%s", text);
    }
}


bool primaryButton(const char* label, const ImVec2& size)
{
    ImGui::PushStyleColor(ImGuiCol_Button,          ImGui::GetStyleColorVec4(ImGuiCol_SliderGrab));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,   ImGui::GetStyleColorVec4(ImGuiCol_SliderGrabActive));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,    ImGui::GetStyleColorVec4(ImGuiCol_HeaderActive));
    ImGui::PushStyleColor(ImGuiCol_Text,            IM_COL32_WHITE);

    const bool pressed = ImGui::Button(label, size);

    ImGui::PopStyleColor(4);

    return pressed;
}


bool toggleButton(const char* label, bool active, const ImVec2& size)
{
    return active ? primaryButton(label, size) : ImGui::Button(label, size);
}


bool sliderDoubleClicked()
{
    // Not while typing a value in the slider: a double click selects a word.
    if (ImGui::GetIO().WantTextInput ||
        !ImGui::IsItemHovered() ||
        !ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        return false;
    }

    ImGui::ClearActiveID();

    return true;
}
