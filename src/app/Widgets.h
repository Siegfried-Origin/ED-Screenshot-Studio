#pragma once

#include <imgui.h>
#include <imgui_internal.h>


// Widgets shared by the panels.
//
// The settings are laid out as the rows of a table: the label on the left, the
// widget in the middle, the value of the sliders on the right. The columns
// follow the width of the panel.

// Background of an adjustment slider, from its color at -100 to its color at
// +100, as the white balance sliders of Lightroom.
struct SliderGradient
{
    ImVec4 left;
    ImVec4 right;
};

// Slider whose double click, on its label too, restores the default value. A
// click on the value edits it as text. The track is filled from the default
// value to the current one.
bool sliderWithDefault(const char* label, float* value, float defaultValue, float minValue, float maxValue, const char* format = "%.2f");
bool sliderWithDefault(const char* label, int* value, int defaultValue, int minValue, int maxValue);

// Slider of a Lightroom style adjustment: the value, in [-1, 1], is shown and
// edited from -100 to +100, optionally over a color gradient.
bool adjustmentSlider(const char* label, float* value, const SliderGradient* gradient = nullptr);

// Slider of the strength of an effect: the value, in [0, maxValue], is shown
// and edited from 0 to 100. With an exponent above 1, the shown value is
// 100 * (value / maxValue) ^ (1 / exponent): the slider has more room for the
// small values, for an effect which is strong well before its maximum.
bool amountSlider(const char* label, float* value, float defaultValue = 0.0f, float maxValue = 1.0f, float exponent = 1.0f);

// The other widgets, aligned with the sliders.
bool comboRow(const char* label, int* value, const char* items);
bool checkboxRow(const char* label, bool* value);
bool colorRow(const char* label, float color[3]);

// Label of a row whose widget, drawn next, fills the rest of the line. It is
// the caller who gives this widget an empty label.
void rowLabel(const char* label);

// Dimmed help text, on as many lines as needed.
void hintText(const char* text);

// Puts a button next to the last item when it fits in the window, otherwise
// below it.
void sameLineIfFits(const char* buttonLabel);

// Hides the close button at the right of the tabs of the next window: its own tab
// already has one.
void hideDockCloseButton();

// Tooltip of the last item, also shown when it is disabled.
void itemTooltip(const char* text);

// Button of the main action of a dialog, in the accent color.
bool primaryButton(const char* label, const ImVec2& size = ImVec2(0.0f, 0.0f));

// Button which stays highlighted while what it shows or edits is active.
bool toggleButton(const char* label, bool active, const ImVec2& size = ImVec2(0.0f, 0.0f));

// True when the last item, a slider, was double clicked: its value must go
// back to its default. The slider is released, otherwise it would follow the
// mouse until the button is up.
bool sliderDoubleClicked();
