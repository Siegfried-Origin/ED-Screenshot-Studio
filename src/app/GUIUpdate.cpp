#include <app/GUI.h>
#include <app/Translation.h>
#include <app/Widgets.h>
#include <config.h>

#include <fonts/IconsMaterialDesign.h>

#include <imgui.h>
#include <SDL3/SDL.h>

#include <cstdio>
#include <string>


void GUI::updateMenuItem()
{
    if (ImGui::MenuItem(trLabel(ICON_MD_UPDATE, "Check for Updates..."))) {
        updateChecker().check();
        _openUpdatePopup = true;
    }
}


void GUI::automaticUpdateMenuItem()
{
    if (ImGui::MenuItem(trLabel(ICON_MD_UPDATE, "Check for Updates Automatically"), nullptr, updateChecker().isAutomatic())) {
        updateChecker().setAutomatic(!updateChecker().isAutomatic());
    }

    itemTooltip(tr(
        "Asks GitHub for the latest version, once a day at most.\n"
        "Nothing is downloaded, and nothing about you or your images is sent."
    ));
}


void GUI::updateNotification(float right)
{
    if (!updateChecker().hasNotification()) {
        return;
    }

    char text[128];
    std::snprintf(text, sizeof(text), tr("Version %s is available"), updateChecker().latestVersion().c_str());

    const std::string label = std::string(ICON_MD_UPDATE " ") + text + "###Update";
    const float x = right - ImGui::CalcTextSize(label.c_str(), nullptr, true).x;

    ImGui::SameLine();

    // The state of the application comes first in a narrow window.
    if (x < ImGui::GetCursorPosX()) {
        ImGui::NewLine();
        return;
    }

    ImGui::SetCursorPosX(x);

    if (ImGui::TextLink(label.c_str())) {
        _openUpdatePopup = true;
    }
}


void GUI::updatePopup()
{
    if (_openUpdatePopup) {
        _openUpdatePopup = false;
        ImGui::OpenPopup(trLabel("Updates"));
    }

    // Always centered: its size changes at the end of the check.
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));

    if (!ImGui::BeginPopupModal(trLabel("Updates"), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        return;
    }

    const UpdateChecker::Status status = updateChecker().status();
    const bool isAvailable =
        updateChecker().isUpdateAvailable() &&
        status != UpdateChecker::Status::Checking &&
        status != UpdateChecker::Status::Failed;

    if (isAvailable) {
        ImGui::PushFont(nullptr, 1.25f * ImGui::GetStyle().FontSizeBase);
        ImGui::Text(tr("Version %s is available"), updateChecker().latestVersion().c_str());
        ImGui::PopFont();
    }
    else if (status == UpdateChecker::Status::Checking) {
        ImGui::TextUnformatted(tr("Looking for a new version..."));
    }
    else if (status == UpdateChecker::Status::Failed) {
        ImGui::TextUnformatted(tr("The latest version could not be found.\nCheck the Internet connection, then try again."));
    }
    else if (status == UpdateChecker::Status::NoRelease) {
        ImGui::TextUnformatted(tr("No version is published yet."));
    }
    else {
        ImGui::TextUnformatted(tr("The application is up to date."));
    }

    ImGui::TextDisabled(tr("Installed version: %s"), APP_VERSION_STR);
    ImGui::Spacing();

    bool close = false;

    if (isAvailable) {
        if (primaryButton(trLabel(ICON_MD_OPEN_IN_NEW, "Download Page"))) {
            if (!SDL_OpenURL(UpdateChecker::downloadPage())) {
                setErrorMessage(std::string(tr("Failed to open the page: ")) + UpdateChecker::downloadPage());
            }

            close = true;
        }

        ImGui::SameLine();

        if (ImGui::Button(trLabel("Ignore This Version"))) {
            updateChecker().ignoreLatestVersion();
            close = true;
        }

        ImGui::SameLine();
        close |= ImGui::Button(trLabel("Later"));
    }
    else {
        close |= primaryButton(trLabel("Close"));
    }

    if (close || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        ImGui::CloseCurrentPopup();
    }

    ImGui::EndPopup();
}
