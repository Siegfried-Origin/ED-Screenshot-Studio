#pragma once

#include <imgui.h>

#include <unordered_map>


// Collapsible sections of a panel. The user opens the ones they need: this is
// remembered in the ImGui settings, from one session to the next.
class PanelSections
{
public:
    // Adds the state of the sections to the ImGui settings. Must be called
    // before the first frame; this object must then outlive the ImGui context
    // or its last frame.
    void registerSettingsHandler();

    // Title above a group of sections.
    static void groupTitle(const char* title);

    // Header of a section. A click opens or closes it. When the section is
    // modified, its header has a button to reset it: reset is then set to true
    // once clicked. Returns true when the content must be drawn.
    bool header(const char* icon, const char* label, bool openByDefault, bool modified, bool& reset);

private:
    // Opens or closes all the sections already drawn.
    void setAllOpen(bool open);

    // Indexed by the ID of the label, the same in all the panels.
    std::unordered_map<ImGuiID, bool> _open;
};
