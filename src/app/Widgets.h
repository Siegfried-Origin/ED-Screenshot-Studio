#pragma once

#include <imgui.h>
#include <imgui_internal.h>


// True when the last item, a slider, was double clicked: its value must go
// back to its default. The slider is released, otherwise it would follow the
// mouse until the button is up.
inline bool sliderDoubleClicked()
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
