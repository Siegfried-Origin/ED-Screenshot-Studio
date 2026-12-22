#include <app/PanelSections.h>
#include <app/Translation.h>
#include <app/Widgets.h>

#include <fonts/IconsMaterialDesign.h>

#include <imgui_internal.h>

#include <cstdio>


void PanelSections::registerSettingsHandler()
{
    ImGuiSettingsHandler handler;
    handler.TypeName = "Sections";
    handler.TypeHash = ImHashStr("Sections");
    handler.UserData = this;

    handler.ReadOpenFn = [](ImGuiContext*, ImGuiSettingsHandler* handler, const char*) {
        return handler->UserData;
    };

    handler.ReadLineFn = [](ImGuiContext*, ImGuiSettingsHandler*, void* entry, const char* line) {
        ImGuiID id = 0;
        int open = 0;

        if (std::sscanf(line, "0x%08X=%d", &id, &open) == 2) {
            static_cast<PanelSections*>(entry)->_open[id] = open != 0;
        }
    };

    handler.WriteAllFn = [](ImGuiContext*, ImGuiSettingsHandler* handler, ImGuiTextBuffer* buffer) {
        buffer->appendf("[%s][Main]\n", handler->TypeName);

        for (const auto& [id, open] : static_cast<const PanelSections*>(handler->UserData)->_open) {
            buffer->appendf("0x%08X=%d\n", id, open ? 1 : 0);
        }

        buffer->append("\n");
    };

    ImGui::AddSettingsHandler(&handler);
}


void PanelSections::groupTitle(const char* title)
{
    const ImGuiStyle& style = ImGui::GetStyle();

    ImGui::Dummy(ImVec2(0.0f, 0.5f * style.ItemSpacing.y));
    ImGui::PushFont(nullptr, 0.85f * style.FontSizeBase);
    ImGui::TextDisabled("%s", title);
    ImGui::PopFont();
}


bool PanelSections::header(const char* icon, const char* label, bool openByDefault, bool modified, bool& reset)
{
    const ImGuiStyle& style = ImGui::GetStyle();

    bool& open = _open.try_emplace(ImHashStr(label), openByDefault).first->second;

    ImGui::PushID(label);
    ImGui::Dummy(ImVec2(0.0f, 0.0f));

    const ImVec2 min = ImGui::GetCursorScreenPos();
    const float height = ImGui::GetFrameHeight() + style.FramePadding.y;
    const ImVec2 max(min.x + ImMax(ImGui::GetContentRegionAvail().x, 1.0f), min.y + height);

    // The reset button is on top of the header.
    ImGui::SetNextItemAllowOverlap();

    if (ImGui::InvisibleButton("##Header", ImVec2(max.x - min.x, height), ImGuiButtonFlags_EnableNav)) {
        open = !open;
        ImGui::MarkIniSettingsDirty();
    }

    const bool hovered = ImGui::IsItemHovered();

    if (ImGui::BeginPopupContextItem("##SectionMenu")) {
        if (ImGui::MenuItem(trLabel("Reset"), nullptr, false, modified)) { reset = true; }
        ImGui::Separator();
        if (ImGui::MenuItem(trLabel("Expand All")))     { setAllOpen(true); }
        if (ImGui::MenuItem(trLabel("Collapse All")))   { setAllOpen(false); }
        ImGui::EndPopup();
    }

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const float textY = min.y + 0.5f * (height - ImGui::GetFontSize());
    const float iconWidth = 1.6f * ImGui::GetFontSize();
    const ImU32 textColor = ImGui::GetColorU32(ImGuiCol_Text);

    drawList->AddRectFilled(min, max, ImGui::GetColorU32(hovered ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg), style.FrameRounding);

    const float iconX = min.x + 2.0f * style.FramePadding.x;

    drawList->AddText(ImVec2(iconX, textY), ImGui::GetColorU32(open ? ImGuiCol_CheckMark : ImGuiCol_TextDisabled), icon);
    drawList->AddText(ImVec2(iconX + iconWidth, textY), textColor, label, ImGui::FindRenderedTextEnd(label));

    // Chevron at the end of the header, preceded by the reset button.
    const char* chevron = open ? ICON_MD_EXPAND_MORE : ICON_MD_CHEVRON_RIGHT;
    const float chevronX = max.x - style.FramePadding.x - iconWidth;

    drawList->AddText(ImVec2(chevronX, textY), ImGui::GetColorU32(ImGuiCol_TextDisabled), chevron);

    if (modified) {
        const ImVec2 cursor = ImGui::GetCursorScreenPos();
        const ImVec2 size(iconWidth, height);

        ImGui::SetCursorScreenPos(ImVec2(chevronX - iconWidth, min.y));

        if (ImGui::InvisibleButton("##Reset", size)) {
            reset = true;
        }

        const ImGuiCol color = ImGui::IsItemHovered() ? ImGuiCol_Text : ImGuiCol_CheckMark;
        drawList->AddText(ImVec2(chevronX - iconWidth, textY), ImGui::GetColorU32(color), ICON_MD_RESTART_ALT);
        itemTooltip(tr("Reset this section"));

        ImGui::SetCursorScreenPos(cursor);
        ImGui::Dummy(ImVec2(0.0f, 0.0f));
        ImGui::SetCursorScreenPos(cursor);
    }

    ImGui::PopID();

    return open;
}


void PanelSections::setAllOpen(bool open)
{
    for (auto& section : _open) {
        section.second = open;
    }

    ImGui::MarkIniSettingsDirty();
}
