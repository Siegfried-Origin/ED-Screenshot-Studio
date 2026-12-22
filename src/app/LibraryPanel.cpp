#include <app/LibraryPanel.h>
#include <app/Translation.h>

#include <fonts/IconsMaterialDesign.h>
#include <io/DateTime.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>


namespace {

constexpr ImU32 STAR_COLOR = IM_COL32(235, 180, 60, 255);

std::string starsText(int rating)
{
    std::string text;

    for (int i = 0; i < rating; ++i) {
        text += ICON_MD_STAR;
    }

    return text;
}


// Text cut at the given width.
void addClippedText(ImDrawList* drawList, const ImVec2& pos, float width, ImU32 color, const std::string& text)
{
    const ImVec4 clip(pos.x, pos.y, pos.x + width, pos.y + 2.0f * ImGui::GetFontSize());

    drawList->AddText(ImGui::GetFont(), ImGui::GetFontSize(), pos, color, text.c_str(), nullptr, 0.0f, &clip);
}

} // namespace


LibraryPanel::Action LibraryPanel::draw(CaptureLibrary& library, ThumbnailCache& thumbnails, const std::filesystem::path& current)
{
    _action = Action::None;

    filters(library);
    captures(library, thumbnails, current);

    thumbnails.requestMissing();

    return _action;
}


void LibraryPanel::setAction(Action action, std::vector<Capture> targets)
{
    _action = action;
    _targets = std::move(targets);
}


void LibraryPanel::filters(CaptureLibrary& library)
{
    if (ImGui::Button(ICON_MD_FOLDER_OPEN)) {
        setAction(Action::OpenFolder, {});
    }

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
        const std::string folder = library.folder().u8string();
        ImGui::SetTooltip("%s%s%s", tr("Open the folder of your captures"), folder.empty() ? "" : "\n", folder.c_str());
    }

    ImGui::BeginDisabled(library.captures().empty());

    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);

    bool filterChanged = ImGui::InputTextWithHint("##Filter", (std::string(ICON_MD_SEARCH " ") + tr("System, body, station, date...")).c_str(), _filterText, sizeof(_filterText));

    // Stars: click on one to only show the captures with at least as many.
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, ImGui::GetStyle().ItemSpacing.y));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(1.0f, ImGui::GetStyle().FramePadding.y));
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(0, 0, 0, 0));

    ImGui::SameLine(0.0f, ImGui::GetFontSize());

    for (int stars = 1; stars <= Capture::MaxRating; ++stars) {
        const bool active = stars <= _filterRating;

        ImGui::PushID(stars);
        ImGui::PushStyleColor(ImGuiCol_Text, active ? STAR_COLOR : ImGui::GetColorU32(ImGuiCol_TextDisabled));

        if (ImGui::Button(active ? ICON_MD_STAR : ICON_MD_STAR_BORDER)) {
            _filterRating = (stars == _filterRating) ? 0 : stars;
            filterChanged = true;
        }

        ImGui::PopStyleColor();

        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
            ImGui::SetTooltip(tr(stars > 1 ? "Only show the captures with %d stars or more" : "Only show the captures with %d star or more"), stars);
        }

        ImGui::PopID();
        ImGui::SameLine();
    }

    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);

    if (filterChanged) {
        library.setFilter(_filterText, _filterRating);
    }

    const size_t selected = library.selectionCount();
    const size_t shown = library.shown().size();

    ImGui::SameLine(0.0f, ImGui::GetFontSize());
    ImGui::BeginDisabled(shown == 0);

    const std::string exportLabel = (selected > 0)
        ? std::string(ICON_MD_IOS_SHARE " ") + tr("Export ") + std::to_string(selected) + "...###Export"
        : std::string(ICON_MD_IOS_SHARE " ") + tr("Export All...") + "###Export";

    if (ImGui::Button(exportLabel.c_str())) {
        setAction(Action::Export, library.selectionOrShown());
    }

    ImGui::EndDisabled();
    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();

    if (library.isBusy() && library.captures().empty()) {
        ImGui::TextDisabled("%s", tr("Reading the folder..."));
    }
    else if (shown < library.captures().size()) {
        ImGui::TextDisabled(tr("%zu of %zu captures"), shown, library.captures().size());
    }
    else {
        ImGui::TextDisabled(tr(shown > 1 ? "%zu captures" : "%zu capture"), shown);
    }
}


void LibraryPanel::captures(CaptureLibrary& library, ThumbnailCache& thumbnails, const std::filesystem::path& current)
{
    const ImGuiStyle& style = ImGui::GetStyle();
    const ImVec2 available = ImGui::GetContentRegionAvail();

    const float spacing = style.ItemInnerSpacing.x;

    // Below the image: the place, then the date.
    int textLines = 2;
    float textHeight = 2.0f * ImGui::GetTextLineHeight() + style.ItemInnerSpacing.y;

    // A single row as high as the window when a second one does not fit.
    ImVec2 imageSize(ImGui::GetFontSize() * 11.0f, 0.0f);
    imageSize.y = std::floor(imageSize.x * 9.0f / 16.0f);

    const bool filmstrip = available.y < 2.0f * (imageSize.y + textHeight + spacing);

    if (filmstrip) {
        // Only the place, or nothing in a very low window: the height goes to
        // the images.
        const float minImageHeight = 2.0f * ImGui::GetFontSize();

        textLines = 1;
        textHeight = ImGui::GetTextLineHeight() + style.ItemInnerSpacing.y;

        if (available.y - style.ScrollbarSize - textHeight < minImageHeight) {
            textLines = 0;
            textHeight = 0.0f;
        }

        const auto fitHeight = [&](float height) {
            imageSize.y = std::floor(std::max(height - textHeight, minImageHeight));
            imageSize.x = std::floor(imageSize.y * 16.0f / 9.0f);
        };

        fitHeight(available.y);

        if ((float)library.shown().size() * (imageSize.x + spacing) - spacing > available.x) {
            fitHeight(available.y - style.ScrollbarSize);
        }
    }

    const ImVec2 cellSize(imageSize.x, imageSize.y + textHeight);
    const ImVec2 step(cellSize.x + spacing, cellSize.y + spacing);

    const ImGuiWindowFlags flags = filmstrip ? (ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoScrollWithMouse) : ImGuiWindowFlags_None;

    if (ImGui::BeginChild("Captures", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, flags)) {
        const std::vector<size_t>& shown = library.shown();
        const size_t count = shown.size();

        if (count == 0) {
            if (library.folder().empty()) {
                ImGui::TextDisabled("%s", tr("Open the folder of your captures to see them here"));
            }
            else if (!library.captures().empty()) {
                ImGui::TextDisabled("%s", tr("No capture matches the filter"));
            }
            else if (!library.isBusy()) {
                ImGui::TextDisabled("%s", tr("No TIFF or EXR image in this folder"));
            }
        }

        const ImVec2 origin = ImGui::GetCursorPos();
        const ImVec2 view(ImGui::GetContentRegionAvail().x, ImGui::GetWindowHeight());

        const size_t columns = filmstrip ? std::max<size_t>(count, 1) : (size_t)std::max(1.0f, (view.x + spacing) / step.x);
        const size_t rows = (count + columns - 1) / columns;

        // Scroll to the current capture when it changes, or to the last one of
        // a new folder.
        if (count > 0 && (_scrolledCurrent != current || _scrolledFolder != library.folder())) {
            const auto it = std::find_if(shown.begin(), shown.end(), [&](size_t index) { return library.captures()[index].filepath == current; });
            const size_t position = (it != shown.end()) ? it - shown.begin() : count - 1;

            if (it != shown.end() || _scrolledFolder != library.folder()) {
                const ImVec2 center(
                    origin.x + (float)(position % columns) * step.x + 0.5f * cellSize.x,
                    origin.y + (float)(position / columns) * step.y + 0.5f * cellSize.y
                );

                if (filmstrip) {
                    ImGui::SetScrollFromPosX(center.x - ImGui::GetScrollX(), 0.5f);
                }
                else {
                    ImGui::SetScrollFromPosY(center.y - ImGui::GetScrollY(), 0.5f);
                }
            }

            _scrolledCurrent = current;
            _scrolledFolder = library.folder();
        }

        // The wheel scrolls the filmstrip sideways.
        if (filmstrip && ImGui::IsWindowHovered() && ImGui::GetIO().MouseWheel != 0.0f) {
            ImGui::SetScrollX(ImGui::GetScrollX() - ImGui::GetIO().MouseWheel * step.x);
        }

        // Only the captures on screen are submitted.
        const float scroll = filmstrip ? ImGui::GetScrollX() : ImGui::GetScrollY();
        const float viewSize = filmstrip ? view.x : view.y;
        const float stepSize = filmstrip ? step.x : step.y;
        const size_t perLine = filmstrip ? 1 : columns;

        const size_t begin = (size_t)std::max(0.0f, scroll / stepSize) * perLine;
        const size_t end = std::min(count, ((size_t)((scroll + viewSize) / stepSize) + 1) * perLine);

        for (size_t position = begin; position < end; ++position) {
            const Capture& capture = library.captures()[shown[position]];

            ImGui::SetCursorPos(ImVec2(
                origin.x + (float)(position % columns) * step.x,
                origin.y + (float)(position / columns) * step.y
            ));

            ImGui::PushID(capture.name.c_str());

            const bool clicked = ImGui::InvisibleButton("##Capture", cellSize);

            drawCapture(capture, thumbnails.get(capture.filepath, capture.modifyTime), thumbnails.texture(), thumbnails.isUnreadable(capture.filepath), imageSize, capture.filepath == current, textLines);
            contextMenu(library, capture);

            ImGui::PopID();

            if (clicked) {
                click(library, position, current);
            }
        }

        // Size of the whole content, for the scrollbar.
        if (count > 0) {
            ImGui::SetCursorPos(origin);
            ImGui::Dummy(ImVec2(
                filmstrip ? (float)columns * step.x - spacing : 1.0f,
                (float)rows * step.y - spacing
            ));
        }
    }

    ImGui::EndChild();
}


void LibraryPanel::drawCapture(
    const Capture& capture,
    const ThumbnailCache::Thumbnail* thumbnail,
    ImTextureID texture,
    bool unreadable,
    const ImVec2& imageSize,
    bool isCurrent,
    int textLines) const
{
    const ImGuiStyle& style = ImGui::GetStyle();
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max(min.x + imageSize.x, min.y + imageSize.y);
    const bool hovered = ImGui::IsItemHovered();

    ImDrawList* drawList = ImGui::GetWindowDrawList();

    drawList->AddRectFilled(min, max, ImGui::GetColorU32(ImGuiCol_FrameBg));

    if (thumbnail) {
        // Fitted in the frame
        const float scale = std::min(imageSize.x / thumbnail->aspectRatio, imageSize.y);
        const ImVec2 size(scale * thumbnail->aspectRatio, scale);
        const ImVec2 imageMin(min.x + 0.5f * (imageSize.x - size.x), min.y + 0.5f * (imageSize.y - size.y));

        drawList->AddImage(texture, imageMin, ImVec2(imageMin.x + size.x, imageMin.y + size.y), thumbnail->uvMin, thumbnail->uvMax);

        // Same icon as the one of the settings of the image.
        if (thumbnail->edited) {
            const float iconSize = ImGui::GetFontSize();
            const ImVec2 iconMin(max.x - iconSize - 2.0f * style.ItemInnerSpacing.x, min.y);

            drawList->AddRectFilled(iconMin, ImVec2(max.x, min.y + iconSize + style.ItemInnerSpacing.y), IM_COL32(0, 0, 0, 160));
            drawList->AddText(ImVec2(iconMin.x + style.ItemInnerSpacing.x, min.y + 0.5f * style.ItemInnerSpacing.y), IM_COL32_WHITE, ICON_MD_TUNE);
        }
    }
    else if (unreadable) {
        const ImVec2 iconSize = ImGui::CalcTextSize(ICON_MD_BROKEN_IMAGE);

        drawList->AddText(
            ImVec2(0.5f * (min.x + max.x - iconSize.x), 0.5f * (min.y + max.y - iconSize.y)),
            ImGui::GetColorU32(ImGuiCol_TextDisabled),
            ICON_MD_BROKEN_IMAGE
        );
    }

    if (capture.rating > 0) {
        const std::string stars = starsText(capture.rating);
        const float width = ImGui::CalcTextSize(stars.c_str()).x + style.ItemInnerSpacing.x;
        const ImVec2 starsMin(min.x, max.y - ImGui::GetFontSize() - style.ItemInnerSpacing.y);

        drawList->AddRectFilled(starsMin, ImVec2(std::min(min.x + width, max.x), max.y), IM_COL32(0, 0, 0, 160));
        addClippedText(drawList, ImVec2(min.x + 0.5f * style.ItemInnerSpacing.x, starsMin.y + 0.5f * style.ItemInnerSpacing.y), imageSize.x, STAR_COLOR, stars);
    }

    if (capture.selected || isCurrent || hovered) {
        const ImU32 color = ImGui::GetColorU32(
            isCurrent           ? ImGuiCol_Text :
            capture.selected    ? ImGuiCol_CheckMark :
                                  ImGuiCol_TextDisabled
        );

        if (capture.selected) {
            drawList->AddRectFilled(min, max, ImGui::GetColorU32(ImGuiCol_CheckMark, 0.25f));
        }

        const float thickness = std::max(1.0f, std::floor((capture.selected || isCurrent ? 2.0f : 1.0f) * style.FontScaleDpi));
        drawList->AddRect(min, max, color, 0.0f, 0, thickness);
    }

    // Place, or name of the file when it is unknown. The names of the captures
    // only differ by the date at their end: it is shown when they are cut.
    const std::string place = capture.location.name();
    const bool nameFits = ImGui::CalcTextSize(capture.name.c_str()).x <= imageSize.x;
    const float textY = max.y + 0.5f * style.ItemInnerSpacing.y;

    const std::string title =
        !place.empty()  ? place :
        nameFits        ? capture.name : io::formatLocalTime(capture.time, "%Y-%m-%d %H:%M");

    if (textLines > 0) {
        addClippedText(drawList, ImVec2(min.x, textY), imageSize.x, ImGui::GetColorU32(ImGuiCol_Text), title);
    }

    if (textLines > 1 && (!place.empty() || nameFits)) {
        const std::string date = io::formatLocalTime(capture.time, "%Y-%m-%d");
        addClippedText(drawList, ImVec2(min.x, textY + ImGui::GetTextLineHeight()), imageSize.x, ImGui::GetColorU32(ImGuiCol_TextDisabled), date);
    }

    if (hovered && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
        ImGui::SetTooltip(
            "%s\n%s%s%s",
            capture.name.c_str(),
            io::formatLocalTime(capture.time, "%Y-%m-%d %H:%M:%S").c_str(),
            place.empty() ? "" : "\n",
            place.c_str()
        );
    }
}


void LibraryPanel::contextMenu(const CaptureLibrary& library, const Capture& capture)
{
    if (!ImGui::BeginPopupContextItem("Capture menu")) {
        return;
    }

    // The selection when the capture is part of it, otherwise this one only.
    const auto targets = [&]() {
        return capture.selected ? library.selectionOrShown() : std::vector<Capture>{ capture };
    };

    if (capture.selected && library.selectionCount() > 1) {
        ImGui::TextDisabled(tr("%zu captures"), library.selectionCount());
        ImGui::Separator();
    }

    for (int rating = Capture::MaxRating; rating >= 0; --rating) {
        const std::string label = (rating > 0) ? starsText(rating) : trLabel("No Rating");

        if (ImGui::MenuItem(label.c_str(), std::to_string(rating).c_str(), capture.rating == rating)) {
            setAction(Action::Rate, targets());
            _rating = rating;
        }
    }

    ImGui::Separator();

    if (ImGui::MenuItem(trLabel(ICON_MD_DRIVE_FILE_RENAME_OUTLINE, "Rename with Date and Place..."))) { setAction(Action::Rename, targets()); }
    if (ImGui::MenuItem(trLabel(ICON_MD_IOS_SHARE, "Export...")))                                     { setAction(Action::Export, targets()); }
    if (ImGui::MenuItem(trLabel(ICON_MD_FOLDER_OPEN, "Show in Explorer")))                            { setAction(Action::ShowInFolder, targets()); }

    ImGui::EndPopup();
}


void LibraryPanel::click(CaptureLibrary& library, size_t position, const std::filesystem::path& current)
{
    const std::vector<size_t>& shown = library.shown();
    const Capture& capture = library.captures()[shown[position]];
    const ImGuiIO& io = ImGui::GetIO();

    const auto positionOf = [&](const std::filesystem::path& filepath) {
        const auto it = std::find_if(shown.begin(), shown.end(), [&](size_t index) { return library.captures()[index].filepath == filepath; });
        return (size_t)(it - shown.begin());
    };

    if (io.KeyShift) {
        size_t first = positionOf(_anchor.empty() ? current : _anchor);

        if (first == shown.size()) {
            first = position;
        }

        library.clearSelection();

        for (size_t i = std::min(first, position); i <= std::max(first, position); ++i) {
            library.setSelected(shown[i], true);
        }
    }
    else if (io.KeyCtrl) {
        // The current capture is the first one of the selection.
        const size_t currentPosition = positionOf(current);

        if (library.selectionCount() == 0 && currentPosition < shown.size() && currentPosition != position) {
            library.setSelected(shown[currentPosition], true);
        }

        library.setSelected(shown[position], !capture.selected);
        _anchor = capture.filepath;
    }
    else {
        library.clearSelection();
        _anchor = capture.filepath;

        setAction(Action::OpenCapture, { capture });
    }
}
