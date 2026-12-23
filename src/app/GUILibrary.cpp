// Library, batch export and names of the exported files: part of GUI.

#include <app/GUI.h>
#include <app/Translation.h>
#include <app/Widgets.h>

#include <fonts/IconsMaterialDesign.h>

#include <io/DateTime.h>

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <utility>


namespace {

// Part of the height of the viewer which the library takes by default, and its
// limits in font sizes.
constexpr float LibraryRatio     = 0.28f;
constexpr float LibraryMaxHeight = 16.0f;
constexpr float LibraryMinHeight = 7.0f;

// Width of the texts of the menu of the journal, in font sizes.
constexpr float JournalMenuWidth = 26.0f;


// Translated text with a number: whole sentences, as the plural differs between
// the languages.
std::string countText(size_t count, const char* singular, const char* plural)
{
    char text[256];
    std::snprintf(text, sizeof(text), tr(count > 1 ? plural : singular), count);

    return text;
}


// First errors of a list, for the error popup.
std::string errorSummary(const std::string& title, const std::vector<std::string>& errors)
{
    constexpr size_t MAX_ERRORS = 10;

    std::string message = title;

    for (size_t i = 0; i < std::min(errors.size(), MAX_ERRORS); ++i) {
        message += "\n" + errors[i];
    }

    if (errors.size() > MAX_ERRORS) {
        message += "\n" + countText(errors.size() - MAX_ERRORS, "... and %zu more", "... and %zu more");
    }

    return message;
}

} // namespace


// ----------------------------------------------------------------------------
// Library
// ----------------------------------------------------------------------------

void GUI::libraryPanel()
{
    if (!_showLibrary) {
        return;
    }

    LibraryPanel::Action action = LibraryPanel::Action::None;

    hideDockCloseButton();

    const bool open = ImGui::Begin(trLabel("Library"), &_showLibrary);

    // At startup, and when the panel is shown again
    if (ImGui::IsWindowAppearing()) {
        restoreLibraryHeight();
    }

    if (open) {
        updateThumbnailSettings();
        action = _libraryPanel.draw(_library, *_thumbnails, _documentPath);
    }

    ImGui::End();

    switch (action) {
        case LibraryPanel::Action::None:
            break;

        case LibraryPanel::Action::OpenFolder: {
            const std::string folder = _library.folder().u8string();
            SDL_ShowOpenFolderDialog(GUI::onLibraryFolder, this, window(), folder.empty() ? nullptr : folder.c_str(), false);
            break;
        }

        case LibraryPanel::Action::OpenCapture:
            // Opened before the next frame, see eventBeforeFrame()
            if (_libraryPanel.targets().front().filepath != _documentPath) {
                _pendingOpenPath = _libraryPanel.targets().front().filepath;
            }
            break;

        case LibraryPanel::Action::Rate:
            rateCaptures(_libraryPanel.targets(), _libraryPanel.rating());
            break;

        case LibraryPanel::Action::Rename:
            _renamedCaptures = _libraryPanel.targets();
            _openRenamePopup = true;
            break;

        case LibraryPanel::Action::Export:
            requestBatchExport(_libraryPanel.targets());
            break;

        case LibraryPanel::Action::ShowInFolder: {
            std::vector<std::filesystem::path> filepaths;

            for (const Capture& capture : _libraryPanel.targets()) {
                filepaths.push_back(capture.filepath);
            }

            showInFolder(filepaths);
            break;
        }
    }
}


void GUI::updateThumbnailSettings()
{
    if (!hasUnsavedChanges()) {
        _thumbnailSettings.reset();
    }
    else if (!ImGui::IsAnyItemActive() && (!_thumbnailSettings || *_thumbnailSettings != _settings)) {
        // Once a slider is released: the image itself follows it.
        _thumbnailSettings = std::make_shared<const ImageSettings>(_settings);
    }

    _thumbnails->setUnsavedSettings(_documentPath, _thumbnailSettings);
}


void GUI::dockLibraryPanel()
{
    if (ImGui::FindWindowSettingsByID(ImHashStr(trLabel("Library"))) != nullptr) {
        return;
    }

    const ImGuiWindowSettings* viewer = ImGui::FindWindowSettingsByID(ImHashStr(trLabel("Viewer")));

    if (viewer == nullptr || viewer->DockId == 0 || ImGui::DockBuilderGetNode(viewer->DockId) == nullptr) {
        return;
    }

    // Split the node of the viewer: the viewer moves to the top part.
    const ImGuiID parentNode = viewer->DockId;
    const ImGuiID libraryNode = ImGui::DockBuilderSplitNode(
        parentNode, ImGuiDir_Down, LibraryRatio, nullptr, nullptr);

    ImGui::DockBuilderDockWindow(trLabel("Library"), libraryNode);
    ImGui::DockBuilderFinish(parentNode);
}


void GUI::restoreLibraryHeight()
{
    // The height is wrong when the library was added to a layout saved without
    // it, whose nodes had no size yet.
    const ImGuiDockNode* node = ImGui::GetWindowDockNode();
    const ImGuiDockNode* parent = node ? node->ParentNode : nullptr;
    const float fontSize = ImGui::GetFontSize();

    if (parent == nullptr || parent->SplitAxis != ImGuiAxis_Y || node->Size.y >= LibraryMinHeight * fontSize) {
        return;
    }

    const float height = std::floor(std::min(LibraryRatio * parent->Size.y, LibraryMaxHeight * fontSize));

    if (height > node->Size.y) {
        ImGui::DockBuilderSetNodeSize(node->ID, ImVec2(node->Size.x, height));
    }
}


void GUI::libraryShortcuts()
{
    const ImGuiIO& io = ImGui::GetIO();

    // The arrows also move in the menus and between the widgets, and change
    // the value of the active one.
    if (io.WantTextInput || io.NavVisible || ImGui::IsAnyItemActive() ||
        ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
        return;
    }

    const ImGuiInputFlags global = ImGuiInputFlags_RouteGlobal;
    const ImGuiInputFlags repeat = ImGuiInputFlags_RouteGlobal | ImGuiInputFlags_Repeat;

    if (ImGui::Shortcut(ImGuiKey_LeftArrow,  repeat)) { openNeighbour(-1); }
    if (ImGui::Shortcut(ImGuiKey_RightArrow, repeat)) { openNeighbour(1); }

    // Ratings of the current image
    for (int rating = 0; rating <= Capture::MaxRating; ++rating) {
        if (ImGui::Shortcut((ImGuiKey)(ImGuiKey_0 + rating), global) || ImGui::Shortcut((ImGuiKey)(ImGuiKey_Keypad0 + rating), global)) {
            rateCaptures({ documentCapture() }, rating);
        }
    }
}


void GUI::openNeighbour(int offset)
{
    // The image may still be waiting for the previous one to be loaded.
    const std::filesystem::path& current = _pendingOpenPath.empty() ? _documentPath : _pendingOpenPath;

    if (const Capture* capture = _library.neighbour(current, offset)) {
        _pendingOpenPath = capture->filepath;
    }
}


void GUI::rateCaptures(const std::vector<Capture>& captures, int rating)
{
    try {
        _library.setRating(captures, rating);
    }
    catch (const std::exception& e) {
        setErrorMessage(tr("Failed to save the ratings: ") + trPrefix(e.what()));
    }
}


void GUI::renamePopup()
{
    if (_openRenamePopup) {
        _openRenamePopup = false;
        ImGui::OpenPopup(trLabel("Rename"));
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    if (ImGui::BeginPopupModal(trLabel("Rename"), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const size_t count = _renamedCaptures.size();

        const size_t located = std::count_if(_renamedCaptures.begin(), _renamedCaptures.end(), [](const Capture& capture) {
            return !capture.location.empty();
        });

        ImGui::TextUnformatted(countText(count, "Rename %zu file on the disk?", "Rename %zu files on the disk?").c_str());
        ImGui::Spacing();

        // Example
        const Capture& example = _renamedCaptures.front();
        ImGui::TextDisabled("%s", example.name.c_str());
        ImGui::Text("%s%s", CaptureLibrary::descriptiveName(example).c_str(), example.filepath.extension().u8string().c_str());
        ImGui::Spacing();

        if (located < count) {
            ImGui::TextDisabled("%s", countText(
                count - located,
                "The place of %zu capture is not in the journal of the game: only the date is used.",
                "The place of %zu captures is not in the journal of the game: only the date is used."
            ).c_str());
        }

        // The files are being written or read.
        const bool busy = _saving || _batchExporter->isRunning();

        ImGui::BeginDisabled(busy);

        if (primaryButton(trLabel("Rename"))) {
            renameCaptures();
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndDisabled();
        ImGui::SameLine();

        if (ImGui::Button(trLabel("Cancel")) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}


void GUI::renameCaptures()
{
    std::vector<std::string> errors;

    for (const Capture& capture : _renamedCaptures) {
        try {
            const std::filesystem::path renamed = _library.rename(capture.filepath);
            _recentFiles.rename(capture.filepath, renamed);

            // The current image follows its file.
            if (_documentPath == capture.filepath) {
                _documentPath = renamed;
            }
        }
        catch (const std::exception& e) {
            errors.push_back(trPrefix(e.what()));
        }
    }

    if (!errors.empty()) {
        setErrorMessage(errorSummary(tr("Some files could not be renamed:"), errors));
    }
}


Capture GUI::documentCapture() const
{
    if (const Capture* capture = _library.find(_documentPath)) {
        return *capture;
    }

    Capture capture;
    capture.filepath = _documentPath;
    capture.name = _documentPath.filename().u8string();

    return capture;
}


// ----------------------------------------------------------------------------
// Journal of the game
// ----------------------------------------------------------------------------

void GUI::journalMenu()
{
    if (!ImGui::BeginMenu(trLabel(ICON_MD_MENU_BOOK, "Commander's Journal"))) {
        return;
    }

    const std::filesystem::path& folder = _library.journalFolder();

    if (ImGui::IsWindowAppearing()) {
        _journalFound = io::GameJournal::isJournalDirectory(folder);
    }

    // The path is long, above all on Linux: the menu would hide the other ones.
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + JournalMenuWidth * ImGui::GetFontSize());

    if (!folder.empty()) {
        ImGui::TextUnformatted(folder.u8string().c_str());
    }

    if (!_journalFound) {
        ImGui::TextDisabled("%s", tr("No journal found: the places of the captures are unknown"));
    }

    ImGui::PopTextWrapPos();
    ImGui::Separator();

    // Also looks for the folder again
    if (ImGui::MenuItem(trLabel(ICON_MD_SEARCH, "Find the Folder Automatically"), nullptr, _library.isJournalFolderAutomatic())) {
        _library.setJournalFolder({});
    }

    if (ImGui::MenuItem(trLabel(ICON_MD_FOLDER_OPEN, "Choose the Folder..."))) {
        std::error_code error;
        const std::string start = std::filesystem::is_directory(folder, error) ? folder.u8string() : std::string();

        SDL_ShowOpenFolderDialog(GUI::onJournalFolder, this, window(), start.empty() ? nullptr : start.c_str(), false);
    }

    ImGui::EndMenu();
}


// ----------------------------------------------------------------------------
// Exported files
// ----------------------------------------------------------------------------

io::ImageMetadata GUI::captureMetadata(const Capture& capture)
{
    io::ImageMetadata metadata;

    // Without a place, the date may only be the one of the last change.
    if (!capture.location.empty()) {
        metadata.title = capture.location.name();
        metadata.keywords = capture.location.tags();
        metadata.keywords.push_back("Elite Dangerous");
        metadata.dateTime = io::formatLocalTime(capture.time, "%Y-%m-%dT%H:%M:%S");
    }

    return metadata;
}


std::string GUI::exportName(const Capture& capture) const
{
    // Without a date, the capture is not in the library.
    if (_exportNaming == NamingPlace && capture.time != 0) {
        return CaptureLibrary::descriptiveName(capture);
    }

    return capture.filepath.stem().u8string();
}


void GUI::exportNamingCombo()
{
    comboRow(trLabel("File Name"), &_exportNaming, trItems("Name of the capture\0Date and place\0"));

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
        ImGui::SetTooltip("%s", tr("The place (system, body, station) comes from the journal of Elite Dangerous"));
    }
}


// ----------------------------------------------------------------------------
// Batch export
// ----------------------------------------------------------------------------

void GUI::requestBatchExport(std::vector<Capture> captures)
{
    if (_batchExporter->isRunning() || captures.empty()) {
        return;
    }

    _batchCaptures = std::move(captures);
    _openBatchPopup = true;
}


std::filesystem::path GUI::batchExportFolder() const
{
    return _batchFolder.empty() ? _library.folder() / "Export" : _batchFolder;
}


void GUI::batchExportPopup()
{
    if (_openBatchPopup) {
        _openBatchPopup = false;
        ImGui::OpenPopup(trLabel("Batch Export"));
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    if (ImGui::BeginPopupModal(trLabel("Batch Export"), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(countText(_batchCaptures.size(), "%zu image", "%zu images").c_str());

        ImGui::PushItemWidth(ImGui::GetFontSize() * 14.0f);

        // The preset may have been deleted since the last export.
        if (!_presets.contains(_batchPreset)) {
            _batchPreset.clear();
        }

        const char* ownSettings = tr("Settings of each image");
        const bool usesOwnSettings = _batchBuiltInPreset == nullptr && _batchPreset.empty();
        const char* batchPresetName = _batchBuiltInPreset != nullptr ? tr(_batchBuiltInPreset->name) : _batchPreset.c_str();

        rowLabel(trLabel("Preset"));

        if (ImGui::BeginCombo("##BatchPreset", usesOwnSettings ? ownSettings : batchPresetName)) {
            if (ImGui::Selectable(ownSettings, usesOwnSettings)) {
                _batchBuiltInPreset = nullptr;
                _batchPreset.clear();
            }

            ImGui::SeparatorText(tr("Built-in Presets"));

            // Not the same IDs as the presets of the user, which can have these
            // names.
            ImGui::PushID("BuiltIn");

            for (const BuiltInPreset& preset : builtInPresets()) {
                if (ImGui::Selectable(trLabel(preset.name), &preset == _batchBuiltInPreset)) {
                    _batchBuiltInPreset = &preset;
                    _batchPreset.clear();
                }
            }

            ImGui::PopID();

            if (!_presets.names().empty()) {
                ImGui::SeparatorText(tr("My Presets"));
            }

            for (const std::string& name : _presets.names()) {
                // The names are free text: "##" must not be cut from the label.
                ImGui::PushID(name.c_str());

                if (ImGui::Selectable("##Preset", name == _batchPreset)) {
                    _batchBuiltInPreset = nullptr;
                    _batchPreset = name;
                }

                ImGui::SameLine(0.0f, 0.0f);
                ImGui::TextUnformatted(name.c_str());
                ImGui::PopID();
            }

            ImGui::EndCombo();
        }

        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
            ImGui::SetTooltip("%s", tr("A preset replaces the adjustments of the images, which keep their crop.\nThe captures themselves are not changed."));
        }

        ImGui::Separator();

        exportNamingCombo();
        _exportSettings.controls();

        ImGui::PopItemWidth();
        ImGui::Separator();

        const std::string folder = batchExportFolder().u8string();

        if (ImGui::Button(trLabel(ICON_MD_FOLDER_OPEN, "Folder..."))) {
            // The dialog needs an existing folder to start from.
            std::error_code error;
            const bool exists = std::filesystem::is_directory(batchExportFolder(), error);
            const std::string start = exists ? folder : _library.folder().u8string();

            SDL_ShowOpenFolderDialog(GUI::onBatchFolder, this, window(), start.c_str(), false);
        }

        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(folder.c_str());

        // The settings are read from the files.
        const bool unsaved = _batchBuiltInPreset == nullptr && _batchPreset.empty() && hasUnsavedChanges() &&
            std::any_of(_batchCaptures.begin(), _batchCaptures.end(), [&](const Capture& capture) { return capture.filepath == _documentPath; });

        // Again after a save which was already running, with older settings.
        const bool autoSaving = unsaved && isAutoSaving();

        if (autoSaving) {
            saveDocument(_documentPath);
        }
        else if (unsaved) {
            ImGui::TextDisabled("%s", tr("Save the current image first to export it with its last changes"));
        }

        ImGui::Separator();

        ImGui::BeginDisabled(_saving || autoSaving);

        if (primaryButton(trLabel("Export"))) {
            startBatchExport();
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndDisabled();

        ImGui::SameLine();

        if (ImGui::Button(trLabel("Cancel")) || ImGui::Shortcut(ImGuiKey_Escape)) {
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}


void GUI::startBatchExport()
{
    try {
        BatchExporter::Job job;

        if (_batchBuiltInPreset != nullptr) {
            job.preset = _batchBuiltInPreset->settings;
            job.presetIsLook = true;
        }
        else if (!_batchPreset.empty()) {
            job.preset = _presets.load(_batchPreset);
        }

        for (const Capture& capture : _batchCaptures) {
            job.items.push_back({ capture.filepath, exportName(capture), captureMetadata(capture) });
        }

        job.folder = batchExportFolder();
        job.settings = _exportSettings;

        // Option of the export of a single image: a batch keeps the frames.
        job.settings.options.trim = false;

        _batchMessage.clear();
        _batchExporter->start(std::move(job));
    }
    catch (const std::exception& e) {
        setErrorMessage(tr("Failed to start the export: ") + trPrefix(e.what()));
    }
}


void GUI::batchExportProgress()
{
    if (const std::optional<BatchExporter::Report> report = _batchExporter->takeReport()) {
        constexpr Uint64 MESSAGE_DURATION = 10000;

        _batchMessage = countText(report->exported, "%zu image exported", "%zu images exported");

        if (report->cancelled) {
            _batchMessage += tr(", then stopped");
        }

        _batchMessageEnd = SDL_GetTicks() + MESSAGE_DURATION;

        if (!report->errors.empty()) {
            setErrorMessage(errorSummary(tr("Some images could not be exported:"), report->errors));
        }
    }

    const float spacing = ImGui::GetFontSize();

    if (_batchExporter->isRunning()) {
        const size_t done = _batchExporter->done();
        const size_t total = _batchExporter->total();
        const std::string text = tr("Exporting ") + std::to_string(std::min(done + 1, total)) + " / " + std::to_string(total);

        ImGui::SameLine(0.0f, spacing);
        ImGui::ProgressBar((float)done / (float)total, ImVec2(ImGui::GetFontSize() * 12.0f, ImGui::GetTextLineHeight()), text.c_str());
        ImGui::SameLine(0.0f, spacing);

        if (ImGui::SmallButton(trLabel("Stop"))) {
            _batchExporter->cancel();
        }
    }
    else if (!_batchMessage.empty() && SDL_GetTicks() < _batchMessageEnd) {
        ImGui::SameLine(0.0f, spacing);
        ImGui::TextUnformatted(_batchMessage.c_str());
    }
}


bool GUI::confirmStopBatchExport()
{
    if (!_batchExporter->isRunning()) {
        return true;
    }

    _openStopBatchPopup = true;

    return false;
}


void GUI::stopBatchExportPopup()
{
    const char* title = trLabel("Export Running");

    if (std::exchange(_openStopBatchPopup, false) && !ImGui::IsPopupOpen(title)) {
        ImGui::OpenPopup(title);
        showWindow();
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    if (ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(countText(_batchExporter->total() - _batchExporter->done(), "%zu image still to export.", "%zu images still to export.").c_str());
        ImGui::TextUnformatted(tr("The application closes at the end of the export."));
        ImGui::Spacing();

        if (ImGui::Button(trLabel("Stop and Exit"))) {
            // Closes once the current image is written.
            _batchExporter->cancel();
        }

        ImGui::SameLine();

        // The export may have ended in the meantime.
        if (ImGui::Button(trLabel("Don't Exit")) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            cancelClose();
        }

        if (!_quitRequested) {
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}


// ----------------------------------------------------------------------------
// Folder dialogs
// ----------------------------------------------------------------------------

void SDLCALL GUI::onLibraryFolder(
    void* userdata,
    const char* const* filelist,
    int filter)
{
    if (!userdata || !filelist || !filelist[0]) {
        return;
    }

    GUI* pGUI = static_cast<GUI*>(userdata);

    // SDL strings are UTF-8
    std::scoped_lock lock(pGUI->_dialogMutex);
    pGUI->_dialogLibraryFolder = std::filesystem::u8path(filelist[0]);
    pGUI->wakeUp();
}


void SDLCALL GUI::onJournalFolder(
    void* userdata,
    const char* const* filelist,
    int filter)
{
    if (!userdata || !filelist || !filelist[0]) {
        return;
    }

    GUI* pGUI = static_cast<GUI*>(userdata);

    // SDL strings are UTF-8
    std::scoped_lock lock(pGUI->_dialogMutex);
    pGUI->_dialogJournalFolder = std::filesystem::u8path(filelist[0]);
    pGUI->wakeUp();
}


void SDLCALL GUI::onBatchFolder(
    void* userdata,
    const char* const* filelist,
    int filter)
{
    if (!userdata || !filelist || !filelist[0]) {
        return;
    }

    GUI* pGUI = static_cast<GUI*>(userdata);

    // SDL strings are UTF-8
    std::scoped_lock lock(pGUI->_dialogMutex);
    pGUI->_dialogBatchFolder = std::filesystem::u8path(filelist[0]);
    pGUI->wakeUp();
}
