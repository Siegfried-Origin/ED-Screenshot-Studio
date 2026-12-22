#pragma once

#include <app/CaptureLibrary.h>
#include <app/ThumbnailCache.h>

#include <imgui.h>

#include <cstddef>
#include <filesystem>
#include <vector>


// Content of the library window: filters, then the thumbnails of the captures,
// as a filmstrip or as a grid depending on the height of the window.
//
// A click opens a capture. Ctrl + click and Shift + click select several ones,
// to rate, rename or export them together.
class LibraryPanel
{
public:
    // What the user asked for, left to the caller.
    enum class Action
    {
        None,
        OpenFolder,
        OpenCapture,    // The only target
        Rate,           // Gives rating() to the targets
        Rename,
        Export,
        ShowInFolder
    };

    // Renders the panel in the current window. current is the file opened in
    // the viewer: the panel scrolls to it when it changes.
    Action draw(CaptureLibrary& library, ThumbnailCache& thumbnails, const std::filesystem::path& current);

    // Captures of the last action.
    const std::vector<Capture>& targets() const { return _targets; }
    int rating() const { return _rating; }

private:
    void filters(CaptureLibrary& library);

    void captures(CaptureLibrary& library, ThumbnailCache& thumbnails, const std::filesystem::path& current);

    // Renders a capture in the item which was just submitted.
    void drawCapture(
        const Capture& capture,
        const ThumbnailCache::Thumbnail* thumbnail,
        ImTextureID texture,
        bool unreadable,
        const ImVec2& imageSize,
        bool isCurrent,
        int textLines) const;

    void contextMenu(const CaptureLibrary& library, const Capture& capture);

    // Handles a click on a capture, by its position in the ones shown.
    void click(CaptureLibrary& library, size_t position, const std::filesystem::path& current);

    void setAction(Action action, std::vector<Capture> targets);

    Action _action = Action::None;
    std::vector<Capture> _targets;
    int _rating = 0;

    char _filterText[128] = "";
    int _filterRating = 0;

    // First capture of a Shift + click selection
    std::filesystem::path _anchor;

    // Capture and folder last scrolled to
    std::filesystem::path _scrolledCurrent;
    std::filesystem::path _scrolledFolder;
};
