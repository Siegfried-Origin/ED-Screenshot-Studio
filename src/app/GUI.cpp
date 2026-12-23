#include <app/GUI.h>
#include <app/AppIcon.h>
#include <app/FileManager.h>
#include <app/LanguageMenu.h>
#include <app/Preferences.h>
#include <app/RenderSettings.h>
#include <app/Translation.h>
#include <app/Widgets.h>
#include <config.h>

#include <fonts/icons.h>
#include <fonts/IconsMaterialDesign.h>

#include <io/FileName.h>
#include <io/Image.h>

#include <vkutils/util.h>

#include <imgui.h>
#include <imgui_internal.h>
#include <backends/imgui_impl_sdl3.h>
#include <backends/imgui_impl_vulkan.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <thread>
#include <utility>


namespace {

// Decrements the background task counter when a task ends, whichever way.
struct BackgroundTaskGuard
{
    std::atomic<int>& count;

    ~BackgroundTaskGuard() { --count; }
};


// Flat, square toolbar button with a tooltip (also shown when disabled).
// Stays on the same line for the next toolbar item.
bool toolbarButton(
    const char* icon,
    const char* tooltip,
    const char* shortcut,
    float size,
    bool enabled = true,
    bool selected = false)
{
    ImGui::BeginDisabled(!enabled);

    if (selected) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_Header));
    }

    const bool pressed = ImGui::Button(icon, ImVec2(size, size));

    if (selected) {
        ImGui::PopStyleColor();
    }

    ImGui::EndDisabled();

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
        // Tooltips use the regular font size, not the toolbar's.
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase);

        if (shortcut) {
            ImGui::SetTooltip("%s (%s)", tr(tooltip), shortcut);
        }
        else {
            ImGui::SetTooltip("%s", tr(tooltip));
        }

        ImGui::PopFont();
    }

    ImGui::SameLine();

    return pressed;
}


void toolbarSeparator()
{
    ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
    ImGui::SameLine();
}


// Begins a menu of the menu bar whose highlight fills the bar from top to
// bottom, so it joins the menu opened below without any gap.
bool beginBarMenu(const char* label)
{
    // The highlight is as tall as the label plus the vertical item spacing,
    // while the bar is as tall as the label plus twice the frame padding.
    const float spacingY = 2.0f * ImGui::GetStyle().FramePadding.y;

    ImGui::PushStyleVarY(ImGuiStyleVar_ItemSpacing, spacingY);
    const bool open = ImGui::BeginMenu(label);
    ImGui::PopStyleVar();

    return open;
}


// Blue (cold) to yellow (warm), green to magenta.
constexpr SliderGradient TEMPERATURE_GRADIENT   = { ImVec4(0.20f, 0.40f, 0.75f, 1.0f), ImVec4(0.78f, 0.64f, 0.18f, 1.0f) };
constexpr SliderGradient TINT_GRADIENT          = { ImVec4(0.24f, 0.58f, 0.26f, 1.0f), ImVec4(0.66f, 0.26f, 0.62f, 1.0f) };

// Color ranges of the mixer, indexed by COLOR_MIXER_*.
constexpr const char* MIXER_COLOR_LABELS[COLOR_MIXER_COLORS] = {
    "Red", "Orange", "Yellow", "Green", "Aqua", "Blue", "Purple", "Magenta"
};

constexpr ImVec4 MIXER_COLORS[COLOR_MIXER_COLORS] = {
    ImVec4(0.72f, 0.22f, 0.22f, 1.0f),
    ImVec4(0.75f, 0.45f, 0.16f, 1.0f),
    ImVec4(0.68f, 0.62f, 0.16f, 1.0f),
    ImVec4(0.22f, 0.58f, 0.24f, 1.0f),
    ImVec4(0.16f, 0.58f, 0.60f, 1.0f),
    ImVec4(0.22f, 0.36f, 0.75f, 1.0f),
    ImVec4(0.45f, 0.26f, 0.70f, 1.0f),
    ImVec4(0.68f, 0.24f, 0.56f, 1.0f)
};

constexpr ImVec4 MIXER_GRAY(0.36f, 0.36f, 0.36f, 1.0f);
constexpr ImVec4 MIXER_BLACK(0.08f, 0.08f, 0.08f, 1.0f);

// Each slider shows the colors its range is turned into.
constexpr SliderGradient MIXER_HUE_GRADIENTS[COLOR_MIXER_COLORS] = {
    { MIXER_COLORS[COLOR_MIXER_MAGENTA],    MIXER_COLORS[COLOR_MIXER_ORANGE] },
    { MIXER_COLORS[COLOR_MIXER_RED],        MIXER_COLORS[COLOR_MIXER_YELLOW] },
    { MIXER_COLORS[COLOR_MIXER_ORANGE],     MIXER_COLORS[COLOR_MIXER_GREEN] },
    { MIXER_COLORS[COLOR_MIXER_YELLOW],     MIXER_COLORS[COLOR_MIXER_AQUA] },
    { MIXER_COLORS[COLOR_MIXER_GREEN],      MIXER_COLORS[COLOR_MIXER_BLUE] },
    { MIXER_COLORS[COLOR_MIXER_AQUA],       MIXER_COLORS[COLOR_MIXER_PURPLE] },
    { MIXER_COLORS[COLOR_MIXER_BLUE],       MIXER_COLORS[COLOR_MIXER_MAGENTA] },
    { MIXER_COLORS[COLOR_MIXER_PURPLE],     MIXER_COLORS[COLOR_MIXER_RED] }
};

constexpr SliderGradient MIXER_SATURATION_GRADIENTS[COLOR_MIXER_COLORS] = {
    { MIXER_GRAY, MIXER_COLORS[COLOR_MIXER_RED] },
    { MIXER_GRAY, MIXER_COLORS[COLOR_MIXER_ORANGE] },
    { MIXER_GRAY, MIXER_COLORS[COLOR_MIXER_YELLOW] },
    { MIXER_GRAY, MIXER_COLORS[COLOR_MIXER_GREEN] },
    { MIXER_GRAY, MIXER_COLORS[COLOR_MIXER_AQUA] },
    { MIXER_GRAY, MIXER_COLORS[COLOR_MIXER_BLUE] },
    { MIXER_GRAY, MIXER_COLORS[COLOR_MIXER_PURPLE] },
    { MIXER_GRAY, MIXER_COLORS[COLOR_MIXER_MAGENTA] }
};

constexpr SliderGradient MIXER_LUMINANCE_GRADIENTS[COLOR_MIXER_COLORS] = {
    { MIXER_BLACK, MIXER_COLORS[COLOR_MIXER_RED] },
    { MIXER_BLACK, MIXER_COLORS[COLOR_MIXER_ORANGE] },
    { MIXER_BLACK, MIXER_COLORS[COLOR_MIXER_YELLOW] },
    { MIXER_BLACK, MIXER_COLORS[COLOR_MIXER_GREEN] },
    { MIXER_BLACK, MIXER_COLORS[COLOR_MIXER_AQUA] },
    { MIXER_BLACK, MIXER_COLORS[COLOR_MIXER_BLUE] },
    { MIXER_BLACK, MIXER_COLORS[COLOR_MIXER_PURPLE] },
    { MIXER_BLACK, MIXER_COLORS[COLOR_MIXER_MAGENTA] }
};


// Name of an edit in the history, in the current language. The one of a preset
// of the user is left as it is.
std::string editNameText(const std::string& name)
{
    for (const std::string prefix : { "Reset: ", "Built-in preset: " }) {
        if (name.compare(0, prefix.size(), prefix) == 0) {
            return std::string(tr(prefix.c_str())) + tr(name.substr(prefix.size()).c_str());
        }
    }

    return trPrefix(name);
}

} // namespace



GUI::GUI()
    : GUIBase()
    , _library([this]() { wakeUp(); })
{
    ImGuiIO& io = ImGui::GetIO();
    ImGuiStyle& style = ImGui::GetStyle();

    float fontSize = style.FontScaleDpi * 22.f;
    float iconFontSize = 0.8 * fontSize;//style.FontScaleDpi * 24.f;

    // Add icon glyphs
    ImFontConfig cfgIcons;
    cfgIcons.MergeMode = true;
    cfgIcons.PixelSnapH = true;
    cfgIcons.GlyphMinAdvanceX = fontSize;
    cfgIcons.GlyphOffset.y = iconFontSize / 6.f;

    io.Fonts->AddFontFromMemoryCompressedTTF(
        Icons_compressed_data,
        Icons_compressed_size,
        iconFontSize,
        &cfgIcons
    );

    _imageProcessingRenderer = new ImageProcessingRenderer(
        device(),
        *pipelineCache(),
        VK_FORMAT_R32G32B32A32_SFLOAT
    );

    _histogram = new Histogram(device(), *pipelineCache());

    // On the transfer queue, not to slow down the rendering of the interface.
    const std::filesystem::path preferences = preferencesDirectory();

    _thumbnails = new ThumbnailCache(
        device(),
        *pipelineCache(),
        Queue::Transfer,
        queueMutex(Queue::Transfer),
        preferences.empty() ? preferences : preferences / "Thumbnails",
        [this]() { wakeUp(); }
    );

    _batchExporter = new BatchExporter(
        device(),
        *pipelineCache(),
        Queue::Transfer,
        queueMutex(Queue::Transfer),
        [this]() { wakeUp(); }
    );

    registerSettingsHandler();
    registerSavingSettingsHandler();
    updateChecker().registerSettingsHandler();
    initLanguageSettings();
    sections().registerSettingsHandler();

    //const std::filesystem::path testImage = "C:\\samples\\test.tiff";
    //openDocument(testImage);
}


GUI::~GUI()
{
    // Background tasks use this object: wait for them to end (e.g. an export
    // still writing its file).
    while (_backgroundTasks > 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    delete _batchExporter;
    _thumbnails->stop();

    // Not clean but we need to wait for the command buffer to finish before
    // destroying the image descriptor set while not having the handle for 
    // the command buffer fence.
    vkDeviceWaitIdle(device().device());
    ImGui_ImplVulkan_RemoveTexture(_imageDescriptorSet);
    ImGui_ImplVulkan_RemoveTexture(_displayDescriptorSet);

    if (_pDocument) {
        delete _pDocument;
        _pDocument = nullptr;
    }

    delete _thumbnails;
    delete _imageProcessingRenderer;
    delete _histogram;
    delete  _processedImageHDR;
    delete  _processedImageLDR;
    delete  _processedImageDisplay;
}



void GUI::render(
    VkCommandBuffer commandBuffer,
    VkImage targetImage,
    VkImageView targetImageView,
    VkImageLayout targetLayout
)
{
    bool hasImage = cmdProcessImage(commandBuffer);

    if (hasImage) {
        cmdComputeHistogram(commandBuffer);
    }

    _thumbnails->cmdUpdate(commandBuffer);

    ImGuiIO& io = ImGui::GetIO();

    beginMainWindow();
    menuBar();
    toolbar();
    shortcuts();
    libraryShortcuts();

    // Host a dockspace inside the main window so the image viewer and any
    // future panels can be docked around each other.
    const ImGuiID dockSpaceId = ImGui::GetID("MainDockSpace");

    // On first launch (no saved ImGui settings) dock the viewer into the
    // main area of the dockspace and the controls panel to its left. This
    // must happen before DockSpace() which creates the node. A saved
    // dockspace that was never split (e.g. settings saved while the layout
    // was not built) gets the default layout too, as well as one without the
    // controls.
    if (!_dockLayoutInitialized) {
        _dockLayoutInitialized = true;

        forgetHiddenPanels();

        const ImGuiDockNode* node = ImGui::DockBuilderGetNode(dockSpaceId);

        if (node == nullptr || !node->IsSplitNode() || ImGui::FindWindowSettingsByID(ImHashStr("Controls")) == nullptr) {
            for (const char* panel : PanelNames) {
                ImGui::ClearWindowSettings(panel);
            }

            ImGui::DockBuilderRemoveNode(dockSpaceId);
            ImGui::DockBuilderAddNode(dockSpaceId, ImGuiDockNodeFlags_DockSpace);
            ImGui::DockBuilderSetNodeSize(dockSpaceId, ImGui::GetContentRegionAvail());

            // Split off a left column for the controls; the remainder holds
            // the viewer. The column follows the display scale.
            const float controlsRatio = std::clamp(ControlsWidth * ImGui::GetFontSize() / ImGui::GetContentRegionAvail().x, 0.15f, 0.4f);

            ImGuiID viewerNode = dockSpaceId;
            const ImGuiID controlsNode = ImGui::DockBuilderSplitNode(
                viewerNode, ImGuiDir_Left, controlsRatio, nullptr, &viewerNode);

            ImGui::DockBuilderDockWindow("Controls", controlsNode);
            ImGui::DockBuilderDockWindow("Viewer", viewerNode);
            ImGui::DockBuilderFinish(dockSpaceId);
        }

        dockHistogramPanel();
        dockLibraryPanel();
    }

    fitHistogramHeight();

    // The status bar is right below the dockspace.
    ImGui::PushStyleVarY(ImGuiStyleVar_ItemSpacing, 0.0f);
    ImGui::DockSpace(dockSpaceId, ImVec2(0.0f, -statusBarHeight()));
    ImGui::PopStyleVar();

    updateChecker().update();
    statusBar();

    histogramPanel();
    controlsPanel();
    masksPanel();
    historyPanel();
    libraryPanel();

    if (hasImage) {
        imageViewer();

        if (_retouchTool.takeChange()) {
            applyRetouches();
        }

        hideOutdatedMaskOverlay();

        if (_maskTool.takeChange() || maskOverlay() != _renderedMaskOverlay) {
            applyMasks();
        }

        trackEdits();
    }
    else {
        welcomeScreen();
    }

    exportPopup();
    batchExportPopup();
    renamePopup();
    stopBatchExportPopup();
    savePresetPopup();
    unsavedChangesPopup();
    recoveryPopup();
    aboutPopup();
    updatePopup();
    errorPopup();

    endMainWindow();

    // ------------------------------------------------------------------------
    // Barriers to final layout
    // ------------------------------------------------------------------------

    const VkImageMemoryBarrier barrierImageToPresent = {
         VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr,
         VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,          // srcAccessMask
         VK_ACCESS_MEMORY_READ_BIT,                     // dstAccesMask
         VK_IMAGE_LAYOUT_UNDEFINED,                     // oldLayout
         targetLayout,                                  // newLayout
         VK_QUEUE_FAMILY_IGNORED,                       // srcQueueFamilyIndex
         VK_QUEUE_FAMILY_IGNORED,                       // dstQueueFamilyIndex
         targetImage,                                   // image
         {                                              // imageSubresourceRange
             VK_IMAGE_ASPECT_COLOR_BIT,                 // aspect
             0,                                         // mipLevel
             1,                                         // levelCount
             0,                                         // baseArrayLayer
             1,                                         // layerCount
         }
    };

    vkCmdPipelineBarrier(
        commandBuffer,                                  // commandBuffer
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,  // srcStageMask
        VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,             // dstStageMask
        0,                                              // dependencyFlags
        0, nullptr,                                     // pMemoryBarriers
        0, nullptr,                                     // pBufferMemoryBarriers
        1, &barrierImageToPresent                       // pImageMemoryBarriers
    );
}


bool GUI::cmdProcessImage(VkCommandBuffer commandBuffer)
{
    if (!_documentLoaded) {
        return false;
    }
    
    std::unique_lock<std::mutex> lockDocument(_documentMutex, std::try_to_lock);

    if (!lockDocument.owns_lock()) {
        return false;
    }

    {
        std::unique_lock<std::mutex> lockQueue(queueMutex(Queue::Transfer), std::try_to_lock);

        if (lockQueue.owns_lock()) {
            const VkResult loaded = vkWaitForFences(device().device(), 1, &_fences[Queue::Transfer], VK_TRUE, 0);

            if (loaded != VK_SUCCESS) {
                return false;
            }
        }
        else {
            return false;
        }
    }

    // First frame with a new document: finish its setup on the main thread
    // (ImGui is not thread safe).
    if (_imageDescriptorSet == VK_NULL_HANDLE) {
        _imageDescriptorSet = ImGui_ImplVulkan_AddTexture(
            _processedImageLDR->imageView(),
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
        );

        _histogram->setInput(*_processedImageLDR);
        _histogramOutdated = true;

        initDocument();
    }

    // The vignette follows the crop.
    const ImageViewer::CropGeometry crop = _imageViewer.cropGeometry();

    applyVignetteFrame(*_imageProcessingRenderer, crop);

    updateDisplayImage();

    _imageProcessingRenderer->setPreview(ImGui::IsAnyItemActive());

    // The processed image is still valid: nothing changed since last frame.
    if (!_imageProcessingRenderer->needsRender()) {
        return true;
    }

    // Reset access for processed images
    _processedImageHDR->resetImageAccess();
    _processedImageLDR->resetImageAccess();

    if (_processedImageDisplay) {
        _processedImageDisplay->resetImageAccess();
    }

    _imageProcessingRenderer->cmdRender(
        commandBuffer,
        *_processedImageHDR,
        *_processedImageLDR,
        _processedImageDisplay
    );

    // The viewer often shows the image reduced: without mipmaps, small bright
    // details such as stars would flicker while zooming or panning.
    GPU::Image& displayed = _processedImageDisplay ? *_processedImageDisplay : *_processedImageLDR;

    displayed.cmdGenerateMipmaps(commandBuffer);

    for (GPU::Image* image : { _processedImageLDR, _processedImageDisplay }) {
        if (image) {
            image->cmdBarrierTransition(
                commandBuffer,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                VK_ACCESS_SHADER_READ_BIT,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
            );
        }
    }

    _histogramOutdated = true;

    return true;
}


void GUI::updateDisplayImage()
{
    if (hdrActive()) {
        _imageProcessingRenderer->setDisplayHeadroom(displayHeadroom());
    }

    if (hdrActive() == (_processedImageDisplay != nullptr)) {
        return;
    }

    // The previous frame is complete (GUIBase waits for it before rendering a
    // frame): its images can be deleted.
    if (_processedImageDisplay) {
        ImGui_ImplVulkan_RemoveTexture(_displayDescriptorSet);
        _displayDescriptorSet = VK_NULL_HANDLE;

        delete _processedImageDisplay;
        _processedImageDisplay = nullptr;
    }
    else {
        const uint32_t width  = _processedImageLDR->width();
        const uint32_t height = _processedImageLDR->height();

        _processedImageDisplay = new GPU::Image(
            "HDR display image",
            device(),
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
            HDR_DISPLAY_FORMAT,
            width, height,
            maxMipsForResolution(width, height)
        );

        _displayDescriptorSet = ImGui_ImplVulkan_AddTexture(
            _processedImageDisplay->imageView(),
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
        );
    }

    // The mipmaps are only up to date for the displayed image.
    _imageProcessingRenderer->invalidate();
}


void GUI::initDocument()
{
    const float width  = (float)_pDocument->width();
    const float height = (float)_pDocument->height();

    _imageViewer.reset(width, height);

    // Focus on the center of the image until the user picks a point.
    _defaultSettings = ImageSettings();
    _defaultSettings.focusPoint = ImVec2(0.5f * width, 0.5f * height);
    _defaultSettings.crop = _imageViewer.cropState();

    _hasZBuffer = _pDocument->hasZBuffer();
    _showOriginal = false;
    _selectedMask = -1;
    _retouchMode = false;
    _retouchTool.clearSelection();

    ImageSettings settings = _defaultSettings;
    parseSettings(_documentSettings, settings);

    setSettings(settings);

    _savedSettings = _settings;

    _history.reset(_settings);
    _editName.clear();

    if (_recoveryState == RecoveryState::Opening) {
        const SessionRecovery::Session& session = *_recovery.interrupted();

        // Another image may have been opened meanwhile.
        if (_documentPath == session.filepath) {
            _recoveryState = RecoveryState::None;

            settings = _defaultSettings;
            parseSettings(session.settings, settings);

            // An unsaved edit, like the ones it replaces.
            _editName = "Recovered Settings";
            setSettings(settings);
        }
        else {
            _recoveryState = RecoveryState::Asking;
        }
    }
}


void GUI::cmdComputeHistogram(VkCommandBuffer commandBuffer)
{
    // The commands of the previous frame are complete (GUIBase waits for
    // them before rendering a frame): fetch its histogram, if any.
    _histogram->collect();

    // The histogram ignores the overlay of the masks: it waits for the image
    // without it.
    if (_renderedMaskOverlay >= 0) {
        return;
    }

    const ImageViewer::CropGeometry crop = _imageViewer.cropGeometry();

    const bool cropChanged =
        crop.imageWidth   != _histogramCrop.imageWidth   ||
        crop.imageHeight  != _histogramCrop.imageHeight  ||
        crop.angle        != _histogramCrop.angle        ||
        crop.quarterTurns != _histogramCrop.quarterTurns ||
        crop.min.x != _histogramCrop.min.x || crop.min.y != _histogramCrop.min.y ||
        crop.max.x != _histogramCrop.max.x || crop.max.y != _histogramCrop.max.y;

    if (!_histogramOutdated && !cropChanged) {
        return;
    }

    const float width  = (float)_processedImageLDR->width();
    const float height = (float)_processedImageLDR->height();

    HistogramParams region;

    if (crop.imageWidth == width && crop.imageHeight == height) {
        float c, s;
        crop.rotation(c, s);

        region = { crop.min.x, crop.min.y, crop.max.x, crop.max.y, c, s };
    }
    else {
        // The viewer has not set up the crop of this image yet: whole image.
        region = { -0.5f * width, -0.5f * height, 0.5f * width, 0.5f * height, 1.0f, 0.0f };
    }

    _histogram->cmdCompute(commandBuffer, *_processedImageLDR, region);

    _histogramOutdated = false;
    _histogramCrop = crop;
}


void GUI::beginMainWindow()
{
    const ImGuiViewport* pViewport = ImGui::GetMainViewport();

    ImGui::SetNextWindowSize(pViewport->Size);
    ImGui::SetNextWindowPos(pViewport->Pos);

    // The Main window fills the whole viewport, so keep it square.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));

    // In a borderless window, the menu bar is the title bar: ImGui sizes it
    // from the frame padding when the window begins.
    if (borderlessWindow()) {
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, titlebarFramePadding());
    }

    // The Main window is the background of the application: it never comes
    // in front of the floating (undocked) windows, which it would hide for
    // good since it fills the viewport.
    ImGui::Begin("Main", nullptr,
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_MenuBar |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoBringToFrontOnFocus);

    if (borderlessWindow()) {
        ImGui::PopStyleVar();
    }

    ImGui::PopStyleVar(2);
}


void GUI::endMainWindow()
{
    ImGui::End();
}


ImVec2 GUI::titlebarFramePadding() const
{
    const ImGuiStyle& style = ImGui::GetStyle();

    // The menu bar is as tall as the font plus twice the vertical padding.
    // Whole pixels keep the text sharp. Both terms follow the display scale.
    const float paddingY = std::floor(0.5f * (titlebarHeight() - ImGui::GetFontSize()));

    return ImVec2(style.FramePadding.x, std::max(paddingY, style.FramePadding.y));
}


void GUI::menuBar()
{
    const bool hasImage = _documentLoaded;
    const bool inTitlebar = borderlessWindow();

    // The menus rely on the frame padding to center their label in the bar
    // and to open right below it: keep the one the window began with. It has
    // no effect on the menu items themselves.
    if (inTitlebar) {
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, titlebarFramePadding());
    }

    if (ImGui::BeginMenuBar()) {
        if (inTitlebar) {
            titlebarIcon();
        }

        const float menusMinX = ImGui::GetCursorScreenPos().x;
        bool menuOpen = false;

        if (beginBarMenu(trLabel("File"))) {
            menuOpen = true;

            if (ImGui::MenuItem(trLabel(ICON_MD_FOLDER_OPEN, "Open..."),   "Ctrl+O"))                              { requestOpenFile(); }
            if (ImGui::BeginMenu(trLabel(ICON_MD_HISTORY, "Open Recent"), !_recentFiles.paths().empty())) {
                recentFilesMenu();
                ImGui::EndMenu();
            }
            if (ImGui::MenuItem(trLabel(ICON_MD_SAVE,        "Save"),      "Ctrl+S",       nullptr, hasImage))     { requestSaveFile(); }
            if (ImGui::MenuItem(trLabel(ICON_MD_SAVE_AS,     "Save As..."), "Ctrl+Shift+S", nullptr, hasImage))    { requestSaveAsFile(); }
            if (ImGui::MenuItem(trLabel(ICON_MD_IOS_SHARE,   "Export..."), "Ctrl+E",       nullptr, hasImage))     { _openExportPopup = true; }
            if (ImGui::MenuItem(trLabel(ICON_MD_COLLECTIONS, "Batch Export..."), nullptr, nullptr, canStartBatchExport())) {
                requestBatchExport(_library.selectionOrShown());
            }
            ImGui::Separator();
            if (ImGui::MenuItem(trLabel(ICON_MD_FOLDER_OPEN, "Show in Explorer"), nullptr, nullptr, hasImage))     { showInFolder({ _documentPath }); }
            ImGui::Separator();
            if (ImGui::MenuItem(trLabel(ICON_MD_EXIT_TO_APP, "Exit"),      "Alt+F4"))                              { quit(); }
            ImGui::EndMenu();
        }

        if (beginBarMenu(trLabel("Edit"))) {
            menuOpen = true;
            editMenu();
            ImGui::EndMenu();
        }

        if (beginBarMenu(trLabel("Image"))) {
            menuOpen = true;

            if (ImGui::MenuItem(trLabel(ICON_MD_ROTATE_LEFT,  "Rotate 90\xc2\xb0 Left"),  "Ctrl+[", nullptr, hasImage))   { _imageViewer.rotate90(false); }
            if (ImGui::MenuItem(trLabel(ICON_MD_ROTATE_RIGHT, "Rotate 90\xc2\xb0 Right"), "Ctrl+]", nullptr, hasImage))   { _imageViewer.rotate90(true); }
            ImGui::Separator();
            if (ImGui::MenuItem(trLabel(ICON_MD_CROP_ROTATE,  "Crop & Rotate"), "R", _imageViewer.cropMode(), hasImage)) {
                _imageViewer.setCropMode(!_imageViewer.cropMode());
            }
            if (ImGui::MenuItem(trLabel(ICON_MD_RESTART_ALT,  "Reset Crop"),    nullptr, false, hasImage))              { _imageViewer.resetCrop(); }
            ImGui::Separator();
            if (ImGui::MenuItem(trLabel(ICON_MD_HEALING,      "Retouch"), "Q", _retouchMode, hasImage))                 { setRetouchMode(!_retouchMode); }
            ImGui::EndMenu();
        }

        if (beginBarMenu(trLabel("Presets"))) {
            menuOpen = true;
            presetsMenu();
            ImGui::EndMenu();
        }

        if (beginBarMenu(trLabel("View"))) {
            menuOpen = true;

            if (ImGui::MenuItem(trLabel(ICON_MD_ZOOM_IN,    "Zoom In"),       "Ctrl++", nullptr, hasImage))                 { _imageViewer.zoomIn(); }
            if (ImGui::MenuItem(trLabel(ICON_MD_ZOOM_OUT,   "Zoom Out"),      "Ctrl+-", nullptr, hasImage))                 { _imageViewer.zoomOut(); }
            ImGui::Separator();
            if (ImGui::MenuItem(trLabel(ICON_MD_FIT_SCREEN, "Fit on Screen"), "Ctrl+0", nullptr, hasImage))                 { _imageViewer.fitView(); }
            if (ImGui::MenuItem(trLabel(ICON_MD_PHOTO_SIZE_SELECT_ACTUAL, "Actual Pixels (100%)"), "Ctrl+1", nullptr, hasImage)) { _imageViewer.actualPixels(); }
            ImGui::Separator();
            if (ImGui::MenuItem(trLabel(ICON_MD_COMPARE,    "Show Original"), "B", _showOriginal, documentReady()))         { setShowOriginal(!_showOriginal); }
            hdrMenuItem();
            if (ImGui::MenuItem(trLabel(ICON_MD_HISTORY,    "History"),       nullptr, _showHistory))                       { _showHistory = !_showHistory; }
            if (ImGui::MenuItem(trLabel(ICON_MD_PHOTO_LIBRARY, "Library"),   nullptr, _showLibrary))                       { _showLibrary = !_showLibrary; }
            ImGui::Separator();
            if (ImGui::MenuItem(trLabel(ICON_MD_ARROW_BACK,   "Previous Image"), tr("Left"),  nullptr, !_library.shown().empty())) { openNeighbour(-1); }
            if (ImGui::MenuItem(trLabel(ICON_MD_ARROW_FORWARD, "Next Image"),     tr("Right"), nullptr, !_library.shown().empty())) { openNeighbour(1); }
            ImGui::EndMenu();
        }

        if (beginBarMenu(trLabel("Help"))) {
            menuOpen = true;

            updateMenuItem();
            ImGui::Separator();
            if (ImGui::MenuItem(trLabel(ICON_MD_INFO, "About..."))) { _openAboutPopup = true; }
            ImGui::EndMenu();
        }

        if (inTitlebar) {
            const ImGuiViewport* pViewport = ImGui::GetMainViewport();
            const float menusMaxX = ImGui::GetCursorScreenPos().x;

            // The rest of the title bar drags the window, which the OS
            // handles without ImGui seeing any click. While a menu is open,
            // the whole title bar is left to ImGui instead so that a click
            // there closes the menu.
            if (menuOpen) {
                setTitlebarClientRange(0.f, pViewport->Size.x);
            }
            else {
                setTitlebarClientRange(menusMinX - pViewport->Pos.x, menusMaxX - pViewport->Pos.x);
            }

            titlebarButtons();
        }

        ImGui::EndMenuBar();
    }

    if (inTitlebar) {
        ImGui::PopStyleVar();
    }
}


void GUI::hdrMenuItem()
{
    // Can always be turned off, e.g. from a SDR display.
    if (ImGui::MenuItem(trLabel(ICON_MD_HDR_ON,     "HDR Display (experimental)"),   nullptr, hdrEnabled(), hdrAvailable() || hdrEnabled())) {
        setHdrEnabled(!hdrEnabled());
        ImGui::MarkIniSettingsDirty();
    }

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
        if (hdrAvailable()) {
            ImGui::SetTooltip("%s", tr(
                "Shows the highlights brighter than the white of the interface\n"
                "The histogram and the exported images stay SDR\n"
                "Experimental: not checked on a real HDR display yet"
            ));
        }
        else {
            ImGui::SetTooltip("%s", tr(
                "The display is not in HDR mode: the image is shown in SDR\n"
                "HDR is turned on in the display settings of Windows"
            ));
        }
    }
}


void GUI::registerSettingsHandler()
{
    ImGuiSettingsHandler handler;
    handler.TypeName = "Display";
    handler.TypeHash = ImHashStr("Display");
    handler.UserData = this;

    handler.ReadOpenFn = [](ImGuiContext*, ImGuiSettingsHandler* handler, const char*) {
        return handler->UserData;
    };

    handler.ReadLineFn = [](ImGuiContext*, ImGuiSettingsHandler*, void* entry, const char* line) {
        GUI* gui = static_cast<GUI*>(entry);
        int value = 0;

        if (std::sscanf(line, "HDR=%d", &value) == 1) {
            gui->setHdrEnabled(value != 0);
        }
        else if (std::sscanf(line, "MaskHandles=%d", &value) == 1 && value >= 0 && value < MaskHandlesCount) {
            gui->_maskHandles = value;
        }
    };

    handler.WriteAllFn = [](ImGuiContext*, ImGuiSettingsHandler* handler, ImGuiTextBuffer* buffer) {
        const GUI* gui = static_cast<const GUI*>(handler->UserData);

        buffer->appendf("[%s][Main]\n", handler->TypeName);
        buffer->appendf("HDR=%d\n", gui->hdrEnabled() ? 1 : 0);
        buffer->appendf("MaskHandles=%d\n\n", gui->_maskHandles);
    };

    ImGui::AddSettingsHandler(&handler);
}


void GUI::registerSavingSettingsHandler()
{
    ImGuiSettingsHandler handler;
    handler.TypeName = "Saving";
    handler.TypeHash = ImHashStr("Saving");
    handler.UserData = this;

    handler.ReadOpenFn = [](ImGuiContext*, ImGuiSettingsHandler* handler, const char*) {
        return handler->UserData;
    };

    handler.ReadLineFn = [](ImGuiContext*, ImGuiSettingsHandler*, void* entry, const char* line) {
        int enabled = 0;

        if (std::sscanf(line, "Automatic=%d", &enabled) == 1) {
            static_cast<GUI*>(entry)->_autoSave = enabled != 0;
        }
    };

    handler.WriteAllFn = [](ImGuiContext*, ImGuiSettingsHandler* handler, ImGuiTextBuffer* buffer) {
        const GUI* gui = static_cast<const GUI*>(handler->UserData);

        buffer->appendf("[%s][Main]\n", handler->TypeName);
        buffer->appendf("Automatic=%d\n\n", gui->_autoSave ? 1 : 0);
    };

    ImGui::AddSettingsHandler(&handler);
}


void GUI::titlebarIcon()
{
    const ImGuiStyle& style = ImGui::GetStyle();
    const ImRect bar = ImGui::GetCurrentWindow()->MenuBarRect();

    // 20 pixels in the 32 pixels title bar at 100% scale, centered
    // vertically.
    const float size = std::round(0.625f * bar.GetHeight());
    const float marginY = std::floor(0.5f * (bar.GetHeight() - size));

    // The theme item spacing separates the icon from the window border and
    // from the menus.
    const float spacingX = style.ItemSpacing.x;
    const ImVec2 pos(bar.Min.x + spacingX, bar.Min.y + marginY);

    drawAppIcon(ImGui::GetWindowDrawList(), pos, size);

    // The menus start after the icon.
    ImGui::SetCursorScreenPos(ImVec2(pos.x + size + spacingX, bar.Min.y));
}


void GUI::titlebarButtons()
{
    const ImRect bar = ImGui::GetCurrentWindow()->MenuBarRect();
    const float barButtonWidth = buttonWidth();
    const ImVec2 buttonSize(barButtonWidth, bar.GetHeight());

    // The buttons fill the bar, square, up to the edge of the window.
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);

    // Minimize & Resize buttons
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(255, 255, 255, 20));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(255, 255, 255, 50));
    {
        ImGui::SetCursorScreenPos(ImVec2(bar.Max.x - 3 * barButtonWidth, bar.Min.y));
        if (ImGui::Button(ICON_MD_MINIMIZE, buttonSize)) { minimizeWindow(); }

        ImGui::SetCursorScreenPos(ImVec2(bar.Max.x - 2 * barButtonWidth, bar.Min.y));
        if (ImGui::Button(ICON_MD_CHECK_BOX_OUTLINE_BLANK, buttonSize)) { maximizeRestoreWindow(); }
    }
    ImGui::PopStyleColor(3);

    // Close button
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(196, 43, 28, 255));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(196, 43, 28, 180));
    {
        ImGui::SetCursorScreenPos(ImVec2(bar.Max.x - barButtonWidth, bar.Min.y));
        if (ImGui::Button(ICON_MD_CLOSE, buttonSize)) { quit(); }
    }
    ImGui::PopStyleColor(3);

    ImGui::PopStyleVar();

    // Title separator
    ImGui::GetWindowDrawList()->AddLine(
        ImVec2(bar.Min.x, bar.Max.y - 1.f),
        ImVec2(bar.Max.x, bar.Max.y - 1.f),
        ImGui::GetColorU32(ImGuiCol_Separator), 1.0f
    );
}


void GUI::toolbar()
{
    const ImGuiStyle& style = ImGui::GetStyle();
    const bool hasImage = _documentLoaded;

    // Larger font for the icons.
    ImGui::PushFont(nullptr, style.FontSizeBase * 1.5f);

    const float buttonSize = ImGui::GetFontSize() + 2.0f * style.FramePadding.y;
    const ImVec2 padding(style.ItemSpacing.x * 0.5f, style.FramePadding.y);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, padding);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(style.ItemInnerSpacing.x * 0.5f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_Button,          IM_COL32(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,   IM_COL32(255, 255, 255, 25));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,    IM_COL32(255, 255, 255, 50));

    ImGui::BeginChild(
        "Toolbar",
        ImVec2(0.0f, buttonSize + 2.0f * padding.y),
        ImGuiChildFlags_AlwaysUseWindowPadding,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse
    );

    if (toolbarButton(ICON_MD_FOLDER_OPEN, tr("Open..."),    "Ctrl+O",       buttonSize))           { requestOpenFile(); }
    if (toolbarButton(ICON_MD_SAVE,        tr("Save"),       "Ctrl+S",       buttonSize, hasImage)) { requestSaveFile(); }
    if (toolbarButton(ICON_MD_SAVE_AS,     tr("Save As..."), "Ctrl+Shift+S", buttonSize, hasImage)) { requestSaveAsFile(); }

    toolbarSeparator();

    if (toolbarButton(ICON_MD_UNDO,    tr("Undo"),          "Ctrl+Z", buttonSize, documentReady() && _history.canUndo())) { undo(); }
    if (toolbarButton(ICON_MD_REDO,    tr("Redo"),          "Ctrl+Y", buttonSize, documentReady() && _history.canRedo())) { redo(); }
    if (toolbarButton(ICON_MD_COMPARE, tr("Show Original"), "B",      buttonSize, documentReady(), _showOriginal))        { setShowOriginal(!_showOriginal); }
    if (toolbarButton(ICON_MD_RESTART_ALT, tr("Reset Image"), nullptr, buttonSize, documentReady() && _settings != _defaultSettings)) { resetImage(); }

    // Only with a HDR display
    if (hdrAvailable() && toolbarButton(ICON_MD_HDR_ON, tr("HDR Display (experimental)"), nullptr, buttonSize, true, hdrEnabled())) {
        setHdrEnabled(!hdrEnabled());
        ImGui::MarkIniSettingsDirty();
    }

    toolbarSeparator();

    if (toolbarButton(ICON_MD_ROTATE_LEFT,  tr("Rotate 90\xc2\xb0 Left"),  "Ctrl+[", buttonSize, hasImage))  { _imageViewer.rotate90(false); }
    if (toolbarButton(ICON_MD_ROTATE_RIGHT, tr("Rotate 90\xc2\xb0 Right"), "Ctrl+]", buttonSize, hasImage))  { _imageViewer.rotate90(true); }
    if (toolbarButton(ICON_MD_CROP_ROTATE,  tr("Crop & Rotate"),        "R",      buttonSize, hasImage, _imageViewer.cropMode())) {
        _imageViewer.setCropMode(!_imageViewer.cropMode());
    }
    if (toolbarButton(ICON_MD_HEALING,      tr("Retouch"),              "Q",      buttonSize, hasImage, _retouchMode)) {
        setRetouchMode(!_retouchMode);
    }

    toolbarSeparator();

    if (toolbarButton(ICON_MD_ZOOM_OUT,    tr("Zoom Out"),      "Ctrl+-", buttonSize, hasImage))  { _imageViewer.zoomOut(); }
    if (toolbarButton(ICON_MD_ZOOM_IN,     tr("Zoom In"),       "Ctrl++", buttonSize, hasImage))  { _imageViewer.zoomIn(); }
    if (toolbarButton(ICON_MD_FIT_SCREEN,  tr("Fit on Screen"), "Ctrl+0", buttonSize, hasImage))  { _imageViewer.fitView(); }
    if (toolbarButton(ICON_MD_PHOTO_SIZE_SELECT_ACTUAL, tr("Actual Pixels (100%)"), "Ctrl+1", buttonSize, hasImage)) {
        _imageViewer.actualPixels();
    }

    ImGui::PopFont();

    ImGui::PopStyleColor(3);

    // The end of the work is on the other side, in the accent color.
    const std::string exportLabel = trLabel(ICON_MD_IOS_SHARE, "Export...");
    const float exportWidth = ImGui::CalcTextSize(exportLabel.c_str(), nullptr, true).x + 4.0f * style.FramePadding.x;
    const float exportX = ImGui::GetWindowWidth() - exportWidth - 2.0f * padding.x;

    if (exportX > ImGui::GetCursorPosX()) {
        ImGui::SetCursorPos(ImVec2(exportX, padding.y + std::floor(0.5f * (buttonSize - ImGui::GetFrameHeight()))));
        ImGui::BeginDisabled(!hasImage);

        if (primaryButton(exportLabel.c_str(), ImVec2(exportWidth, 0.0f))) {
            _openExportPopup = true;
        }

        itemTooltip((std::string(tr("Export the edited image")) + " (Ctrl+E)").c_str());
        ImGui::EndDisabled();
    }

    ImGui::EndChild();

    ImGui::PopStyleVar(2);
}


void GUI::statusBar()
{
    const ImGuiStyle& style = ImGui::GetStyle();

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(style.ItemSpacing.x, std::floor(0.5f * style.FramePadding.y)));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_MenuBarBg));

    ImGui::BeginChild(
        "StatusBar",
        ImVec2(0.0f, statusBarHeight()),
        ImGuiChildFlags_AlwaysUseWindowPadding,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse
    );

    const float spacing = 1.5f * ImGui::GetFontSize();

    if (documentReady()) {
        // Marked when it has unsaved changes.
        ImGui::Text("%s%s", _documentPath.filename().u8string().c_str(), hasUnsavedChanges() ? " *" : "");

        const ImageViewer::CropGeometry crop = _imageViewer.cropGeometry();

        ImGui::SameLine(0.0f, spacing);
        ImGui::TextDisabled("%u \xc3\x97 %u", crop.outputWidth(), crop.outputHeight());

        if (_hasZBuffer) {
            ImGui::SameLine(0.0f, spacing);
            ImGui::TextDisabled(ICON_MD_LAYERS " %s", tr("Depth layer"));
        }
    }

    // What the application is busy with.
    const char* activity =
        _documentLoading     ? tr("Loading...") :
        _saving              ? tr("Saving...") :
        (_backgroundTasks > 0 && !_batchExporter->isRunning()) ? tr("Exporting...") :
        (hasUnsavedChanges() && _autoSaveFailed) ? tr("Not saved") : nullptr;

    if (activity) {
        ImGui::SameLine(0.0f, documentReady() ? spacing : 0.0f);
        ImGui::TextUnformatted(activity);
    }

    batchExportProgress();

    float right = ImGui::GetWindowWidth() - style.ItemSpacing.x;
    char zoom[16] = "";

    if (documentReady()) {
        std::snprintf(zoom, sizeof(zoom), "%.0f%%", _imageViewer.viewZoom() * 100.0f);
        right -= ImGui::CalcTextSize(zoom).x;
    }

    updateNotification(documentReady() ? right - spacing : right);

    if (documentReady()) {
        ImGui::SameLine(right);
        ImGui::TextDisabled("%s", zoom);
    }

    ImGui::EndChild();

    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}


float GUI::statusBarHeight() const
{
    return ImGui::GetTextLineHeight() + 2.0f * std::floor(0.5f * ImGui::GetStyle().FramePadding.y);
}


void GUI::shortcuts()
{
    // Not behind a dialog, which must be answered first.
    if (!documentReady() || ImGui::GetTopMostPopupModal()) {
        return;
    }

    const ImGuiInputFlags global = ImGuiInputFlags_RouteGlobal;
    const ImGuiInputFlags repeat = ImGuiInputFlags_RouteGlobal | ImGuiInputFlags_Repeat;

    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_E,            global)) { _openExportPopup = true; }

    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_LeftBracket,  global)) { _imageViewer.rotate90(false); }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_RightBracket, global)) { _imageViewer.rotate90(true); }

    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Equal,                  repeat) ||
        ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Equal, repeat) ||
        ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_KeypadAdd,              repeat)) {
        _imageViewer.zoomIn();
    }

    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Minus,          repeat) ||
        ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_KeypadSubtract, repeat)) {
        _imageViewer.zoomOut();
    }

    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_0,       global) ||
        ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Keypad0, global)) {
        _imageViewer.fitView();
    }

    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_1,       global) ||
        ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Keypad1, global)) {
        _imageViewer.actualPixels();
    }

    // Text fields have their own undo, and single key shortcuts must not fire
    // while typing.
    if (!ImGui::GetIO().WantTextInput) {
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z, repeat)) {
            undo();
        }

        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y, repeat) ||
            ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, repeat)) {
            redo();
        }

        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_C, global)) { copySettings(); }
        if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_V, global)) { pasteSettings(); }

        // The backslash is the key of Lightroom, out of reach on some
        // keyboard layouts.
        if (ImGui::Shortcut(ImGuiKey_B, global) || ImGui::Shortcut(ImGuiKey_Backslash, global)) {
            setShowOriginal(!_showOriginal);
        }

        if (ImGui::Shortcut(ImGuiKey_R, global)) {
            _imageViewer.setCropMode(!_imageViewer.cropMode());
        }

        if (ImGui::Shortcut(ImGuiKey_Q, global)) {
            setRetouchMode(!_retouchMode);
        }

        if (_imageViewer.cropMode()) {
            // Composition guides, as in Lightroom
            if (ImGui::Shortcut(ImGuiKey_O, global))                  { _imageViewer.nextCompositionGrid(); }
            if (ImGui::Shortcut(ImGuiMod_Shift | ImGuiKey_O, global)) { _imageViewer.flipCompositionGrid(); }

            if (_imageViewer.straightenMode() && ImGui::Shortcut(ImGuiKey_Escape, global)) {
                _imageViewer.setStraightenMode(false);
            }
        }
        else if (_retouchMode) {
            if (ImGui::Shortcut(ImGuiKey_Delete, global) || ImGui::Shortcut(ImGuiKey_Backspace, global)) {
                _retouchTool.deleteSelection();
            }

            if (ImGui::Shortcut(ImGuiKey_LeftBracket,  repeat)) { _retouchTool.resizeBrush(-1); }
            if (ImGui::Shortcut(ImGuiKey_RightBracket, repeat)) { _retouchTool.resizeBrush(1); }

            // Escape unselects the spot, then ends the retouching.
            if (ImGui::Shortcut(ImGuiKey_Escape, global)) {
                if (_retouchTool.hasSelection()) {
                    _retouchTool.clearSelection();
                }
                else {
                    setRetouchMode(false);
                }
            }
        }
        else if (selectedMask()) {
            if (ImGui::Shortcut(ImGuiKey_O, global)) { _showMaskOverlay = !_showMaskOverlay; }
            if (_masksPanelVisible && ImGui::Shortcut(ImGuiKey_H, global)) { toggleMaskHandles(); }

            // Size of the brush, as in Lightroom
            if (ImGui::Shortcut(ImGuiKey_LeftBracket,  repeat)) { _maskTool.resizeBrush(-1); }
            if (ImGui::Shortcut(ImGuiKey_RightBracket, repeat)) { _maskTool.resizeBrush(1); }
        }

        if (_hasZBuffer && ImGui::Shortcut(ImGuiKey_F, global)) {
            _imageViewer.setFocusPickMode(!_imageViewer.focusPickMode());
        }

        // Escape or Enter end the focus picking.
        if (_imageViewer.focusPickMode() &&
            (ImGui::Shortcut(ImGuiKey_Escape, global) ||
             ImGui::Shortcut(ImGuiKey_Enter, global) ||
             ImGui::Shortcut(ImGuiKey_KeypadEnter, global))) {
            _imageViewer.setFocusPickMode(false);
        }

        // Enter commits the crop, like in Lightroom.
        if (_imageViewer.cropMode() &&
            (ImGui::Shortcut(ImGuiKey_Enter, global) || ImGui::Shortcut(ImGuiKey_KeypadEnter, global))) {
            _imageViewer.setCropMode(false);
        }
    }
}


void GUI::controlsPanel()
{
    // The settings of the tools are at the top of the panel.
    const bool toolStarted =
        (_imageViewer.cropMode() && !_cropWasActive) ||
        (_retouchMode && !_retouchWasActive);

    _cropWasActive = _imageViewer.cropMode();
    _retouchWasActive = _retouchMode;

    if (toolStarted) {
        ImGui::SetNextWindowFocus();
        ImGui::SetNextWindowScroll(ImVec2(-1.0f, 0.0f));
    }

    if (ImGui::Begin(trLabel("Controls"))) {
        // Tighter than the other windows: the basic settings must fit without
        // scrolling.
        const ImGuiStyle& style = ImGui::GetStyle();
        ImGui::PushStyleVarY(ImGuiStyleVar_ItemSpacing, std::floor(0.5f * style.ItemSpacing.y));

        // Nothing to adjust without an image. This also keeps the renderer
        // parameters untouched while a document is being loaded, or while the
        // original image is shown.
        ImGui::BeginDisabled(!documentReady() || _showOriginal);

        toolButtons();

        PanelSections::groupTitle(tr("Basic"));

        controlsSection(SettingsGroup::Light, ICON_MD_LIGHT_MODE, "Light", &GUI::lightControls, true);
        controlsSection(SettingsGroup::Color, ICON_MD_PALETTE, "Color", &GUI::colorControls, true);
        controlsSection(SettingsGroup::Detail, ICON_MD_TEXTURE, "Detail", &GUI::detailControls, true);

        PanelSections::groupTitle(tr("Color Grading"));

        controlsSection(SettingsGroup::ToneCurve, ICON_MD_SHOW_CHART, "Tone Curve", &GUI::toneCurveControls);
        controlsSection(SettingsGroup::ColorMixer, ICON_MD_TUNE, "Color Mixer", &GUI::colorMixerControls);

        PanelSections::groupTitle(tr("Effects"));

        controlsSection(SettingsGroup::Glow, ICON_MD_FLARE, "Glow", &GUI::glowControls);
        controlsSection(SettingsGroup::Vignette, ICON_MD_VIGNETTE, "Vignette", &GUI::vignetteControls);
        controlsSection(SettingsGroup::LensAndFilm, ICON_MD_GRAIN, "Lens & Film", &GUI::lensAndFilmControls);

        PanelSections::groupTitle(tr("Depth"));

        controlsSection(SettingsGroup::DepthOfField, ICON_MD_BLUR_ON, "Depth of Field", &GUI::depthOfFieldControls);
        controlsSection(SettingsGroup::Fog, ICON_MD_FOGGY, "Fog", &GUI::fogControls);

        ImGui::EndDisabled();
        ImGui::PopStyleVar();
    }

    ImGui::End();
}


void GUI::retouchControls()
{
    ImGui::SeparatorText(tr("Retouch"));
    ImGui::PushID("Retouch");

    if (primaryButton(trLabel("Done"))) {
        setRetouchMode(false);
    }

    sameLineIfFits(trLabel(ICON_MD_DELETE, "Delete Spot"));
    ImGui::BeginDisabled(!_retouchTool.hasSelection());

    if (ImGui::Button(trLabel(ICON_MD_DELETE, "Delete Spot"))) {
        _retouchTool.deleteSelection();
    }

    ImGui::EndDisabled();

    sameLineIfFits(trLabel("Delete All"));
    ImGui::BeginDisabled(_settings.retouches.empty());

    if (ImGui::Button(trLabel("Delete All"))) {
        _settings.retouches.clear();
        _retouchTool.clearSelection();
        applyRetouches();
    }

    ImGui::EndDisabled();

    // The brush, or the selected spot if any.
    RetouchTool::Brush brush = _retouchTool.brush();
    bool changed = false;
    int mode = brush.heal ? 0 : 1;

    changed |= ImGui::RadioButton(trLabel("Heal"), &mode, 0);
    itemTooltip(tr("Copies the texture of the source, with the colors around the spot"));

    ImGui::SameLine();
    changed |= ImGui::RadioButton(trLabel("Clone"), &mode, 1);
    itemTooltip(tr("Copies the source as it is"));

    brush.heal = mode == 0;

    const RetouchTool::Brush defaultBrush;
    float size = brush.radius * 100.0f;

    if (sliderWithDefault(trLabel("Size"), &size, 100.0f * defaultBrush.radius, 100.0f * RetouchTool::MinBrushRadius, 100.0f * RetouchTool::MaxBrushRadius)) {
        brush.radius = size / 100.0f;
        changed = true;
    }

    changed |= amountSlider(trLabel("Feather"), &brush.feather, defaultBrush.feather);
    changed |= amountSlider(trLabel("Opacity"), &brush.opacity, defaultBrush.opacity);

    if (changed) {
        _retouchTool.setBrush(brush);
    }

    hintText(tr("Click or paint over a defect. Drag the spot or its source to move them, Del to delete. Ctrl + wheel for the size."));

    ImGui::PopID();
}


void GUI::setRetouchMode(bool enabled)
{
    if (enabled) {
        _imageViewer.setCropMode(false);
        _imageViewer.setFocusPickMode(false);
    }

    _retouchMode = enabled;
    _retouchTool.clearSelection();
}


void GUI::applyRetouches()
{
    _imageProcessingRenderer->setRetouches((_showOriginal ? _defaultSettings : _settings).retouches);
}


void GUI::controlsSection(SettingsGroup group, const char* icon, const char* label, void (GUI::*controls)(), bool openByDefault)
{
    const bool modified = documentReady() && !sameGroup(group, _settings, _defaultSettings);
    bool reset = false;

    const bool open = sections().header(icon, trLabel(label), openByDefault, modified, reset);

    if (reset) {
        ImageSettings settings = _settings;
        copyGroup(group, _defaultSettings, settings);
        setAdjustments(settings, std::string("Reset: ") + label);
    }

    if (open) {
        // Several sections have a setting with the same name.
        ImGui::PushID(label);
        (this->*controls)();
        ImGui::PopID();
    }
}


void GUI::toolButtons()
{
    const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
    const float width = std::max(std::floor((ImGui::GetContentRegionAvail().x - 2.0f * spacing) / 3.0f), 1.0f);

    // The text is left out when it does not fit.
    const auto toolButton = [&](const char* icon, const char* label, const char* tooltip, bool active) {
        const std::string text = std::string(icon) + " " + tr(label);
        const bool fits = ImGui::CalcTextSize(text.c_str()).x + 2.0f * ImGui::GetStyle().FramePadding.x <= width;

        const bool pressed = toggleButton(((fits ? text : std::string(icon)) + "###" + label).c_str(), active, ImVec2(width, 0.0f));
        itemTooltip(tr(tooltip));

        return pressed;
    };

    if (toolButton(ICON_MD_CROP_ROTATE, "Crop", "Crop and rotate the image (R)", _imageViewer.cropMode())) {
        _imageViewer.setCropMode(!_imageViewer.cropMode());
    }

    ImGui::SameLine(0.0f, spacing);

    if (toolButton(ICON_MD_HEALING, "Retouch", "Removes a defect, a star or a ship: replaces it by another part of the image (Q)", _retouchMode)) {
        setRetouchMode(!_retouchMode);
    }

    ImGui::SameLine(0.0f, spacing);

    if (toolButton(ICON_MD_BRUSH, "Mask", "Adjust a part of the image only", false)) {
        ImGui::SetWindowFocus("Masks");
    }

    if (_imageViewer.cropMode()) {
        ImGui::SeparatorText(tr("Crop & Rotate"));
        _imageViewer.cropControls();
    }
    else if (_retouchMode) {
        retouchControls();
    }
}


void GUI::lightControls()
{
    // Same order as the Basic panel of Lightroom.
    if (sliderWithDefault(trLabel("Exposure"), &_settings.exposure, 0.0f, -8.0f, 8.0f, "%+.2f")) { _imageProcessingRenderer->setExposure(_settings.exposure); }
    if (adjustmentSlider(trLabel("Contrast"),   &_settings.contrast))    { _imageProcessingRenderer->setContrast(_settings.contrast); }
    if (adjustmentSlider(trLabel("Highlights"), &_settings.highlights))  { _imageProcessingRenderer->setHighlights(_settings.highlights); }
    if (adjustmentSlider(trLabel("Shadows"),    &_settings.shadows))     { _imageProcessingRenderer->setShadows(_settings.shadows); }
    if (adjustmentSlider(trLabel("Whites"),     &_settings.whites))      { _imageProcessingRenderer->setWhites(_settings.whites); }
    if (adjustmentSlider(trLabel("Blacks"),     &_settings.blacks))      { _imageProcessingRenderer->setBlacks(_settings.blacks); }
    if (sliderWithDefault(trLabel("Gamma"),     &_settings.gamma, 1.0f, 0.1f, 4.0f)) { _imageProcessingRenderer->setGamma(_settings.gamma); }

    if (comboRow(trLabel("Tone Mapping"), &_settings.toneMapping, trItems("None\0AgX\0AgX Punchy\0ACES Filmic\0"))) {
        _imageProcessingRenderer->setToneMapping((ToneMapping)_settings.toneMapping);
    }

    itemTooltip(tr(
        "Brings the highlights back into the range of the display\n"
        "None: bright colors are clipped\n"
        "AgX: soft contrast, bright colors fade smoothly to white\n"
        "AgX Punchy: AgX with more contrast and saturation\n"
        "ACES Filmic: strong contrast, deep blacks\n"
        "In HDR, the highlights fill the range of the HDR display instead\n"
        "Not applied to the OpenEXR and 32 bits TIFF files, which stay HDR"
    ));
}


void GUI::colorControls()
{
    if (adjustmentSlider(trLabel("Temperature"), &_settings.temperature, &TEMPERATURE_GRADIENT)) { _imageProcessingRenderer->setTemperature(_settings.temperature); }
    if (adjustmentSlider(trLabel("Tint"),        &_settings.tint,        &TINT_GRADIENT))        { _imageProcessingRenderer->setTint(_settings.tint); }
    if (adjustmentSlider(trLabel("Vibrance"),    &_settings.vibrance))    { _imageProcessingRenderer->setVibrance(_settings.vibrance); }
    itemTooltip(tr("Saturates the dull colors more than the vivid ones"));
    if (adjustmentSlider(trLabel("Saturation"),  &_settings.saturation))  { _imageProcessingRenderer->setSaturation(_settings.saturation); }
}


void GUI::detailControls()
{
    if (adjustmentSlider(trLabel("Texture"),     &_settings.texture))     { _imageProcessingRenderer->setTexture(_settings.texture); }
    itemTooltip(tr("Contrast of the small details"));
    if (adjustmentSlider(trLabel("Clarity"),     &_settings.clarity))     { _imageProcessingRenderer->setClarity(_settings.clarity); }
    itemTooltip(tr("Contrast of the large shapes"));

    if (checkboxRow(trLabel("Antialiasing"), &_settings.antialiasing)) { _imageProcessingRenderer->setAntialiasing(_settings.antialiasing); }
    itemTooltip(tr("Smooths the jagged edges of the game (SMAA), without blurring the textures"));
}


void GUI::toneCurveControls()
{
    if (_toneCurveEditor.draw(_settings.toneCurves, _histogram->data())) {
        _imageProcessingRenderer->setToneCurves(_settings.toneCurves);
    }
}


void GUI::colorMixerControls()
{
    if (!ImGui::BeginTabBar("ColorMixer")) {
        return;
    }

    struct MixerTab
    {
        const char* label;
        ImageProcessingRenderer::ColorMixerValues& values;
        const SliderGradient* gradients;
    };

    bool changed = false;

    for (const MixerTab& tab : {
        MixerTab{ "Hue",        _settings.mixerHue,         MIXER_HUE_GRADIENTS },
        MixerTab{ "Saturation", _settings.mixerSaturation,  MIXER_SATURATION_GRADIENTS },
        MixerTab{ "Luminance",  _settings.mixerLuminance,   MIXER_LUMINANCE_GRADIENTS }
    }) {
        if (ImGui::BeginTabItem(trLabel(tab.label))) {
            for (size_t i = 0; i < COLOR_MIXER_COLORS; ++i) {
                changed |= adjustmentSlider(trLabel(MIXER_COLOR_LABELS[i]), &tab.values[i], &tab.gradients[i]);
            }

            ImGui::EndTabItem();
        }
    }

    ImGui::EndTabBar();

    if (changed) {
        _imageProcessingRenderer->setColorMixer(_settings.mixerHue, _settings.mixerSaturation, _settings.mixerLuminance);
    }
}


void GUI::glowControls()
{
    if (amountSlider(trLabel("Bloom"), &_settings.bloomMix, 0.0f, 0.2f)) { _imageProcessingRenderer->setBloomMix(_settings.bloomMix); }
    itemTooltip(tr("Soft glow around the bright areas"));

    if (amountSlider(trLabel("Halation"), &_settings.halation, 0.0f, 0.25f, 2.0f)) { _imageProcessingRenderer->setHalation(_settings.halation); }
    itemTooltip(tr("Red glow of the film around the bright lights"));

    // A circular aperture does not make any spike.
    ImGui::BeginDisabled(!_settings.apertureBlades);

    bool spikesChanged = amountSlider(trLabel("Star Spikes"), &_settings.diffractionSpikes);

    itemTooltip(tr(
        "Diffraction: star shaped rays around the bright lights, from the blades of the aperture:\n"
        "as many as the blades for an even number, twice as many for an odd one.\n"
        "The aperture is set in the Depth of Field section"
    ));

    ImGui::BeginDisabled(_settings.diffractionSpikes == 0.0f);
    spikesChanged |= amountSlider(trLabel("Spike Length"), &_settings.diffractionLength, 0.5f);
    ImGui::EndDisabled();

    ImGui::EndDisabled();

    if (spikesChanged) {
        _imageProcessingRenderer->setDiffractionSpikes(_settings.diffractionSpikes, _settings.diffractionLength);
    }

    ImGui::BeginDisabled(_settings.halation == 0.0f && (_settings.diffractionSpikes == 0.0f || !_settings.apertureBlades));

    if (sliderWithDefault(trLabel("Threshold"), &_settings.glareThreshold, 0.8f, 0.0f, 4.0f)) { _imageProcessingRenderer->setGlareThreshold(_settings.glareThreshold); }
    itemTooltip(tr("Brightness from which a light makes halation and spikes"));

    ImGui::EndDisabled();
}


void GUI::vignetteControls()
{
    bool changed = adjustmentSlider(trLabel("Amount"), &_settings.vignette);
    itemTooltip(tr("Darkens or lightens the corners of the cropped image"));

    ImGui::BeginDisabled(_settings.vignette == 0.0f);

    changed |= amountSlider(trLabel("Midpoint"),        &_settings.vignetteMidpoint, 0.5f);
    changed |= amountSlider(trLabel("Feather"),         &_settings.vignetteFeather,  0.5f);
    changed |= adjustmentSlider(trLabel("Roundness"),   &_settings.vignetteRoundness);

    ImGui::EndDisabled();

    if (changed) {
        _imageProcessingRenderer->setVignette(
            _settings.vignette,
            _settings.vignetteMidpoint,
            _settings.vignetteFeather,
            _settings.vignetteRoundness
        );
    }
}


void GUI::lensAndFilmControls()
{
    bool aberrationChanged = amountSlider(trLabel("Aberration"), &_settings.chromaticAberration, 0.0f, 5.0f);
    itemTooltip(tr("Chromatic aberration: color fringes, none at the center of the image and stronger toward its corners"));

    ImGui::BeginDisabled(_settings.chromaticAberration == 0.0f);

    aberrationChanged |= adjustmentSlider(trLabel("Spread"), &_settings.chromaticAberrationSpread);
    itemTooltip(tr("Shape of the lens: to the left, the fringes stay in the corners; to the right, they reach the center.\nThe corners do not change"));

    ImGui::EndDisabled();

    if (aberrationChanged) {
        _imageProcessingRenderer->setChromaticAberration(_settings.chromaticAberration, _settings.chromaticAberrationSpread);
    }

    bool grainChanged = amountSlider(trLabel("Grain"), &_settings.grain);

    ImGui::BeginDisabled(_settings.grain == 0.0f);

    grainChanged |= sliderWithDefault(trLabel("Grain Size"), &_settings.grainSize, 1.5f, 1.0f, 8.0f, "%.1f px");
    grainChanged |= amountSlider(trLabel("Roughness"), &_settings.grainRoughness, 0.5f);

    ImGui::EndDisabled();

    if (grainChanged) {
        _imageProcessingRenderer->setGrain(_settings.grain, _settings.grainSize, _settings.grainRoughness);
    }
}


void GUI::depthOfFieldControls()
{
    missingDepthNotice();

    // The depth of field is computed from the ZBuffer saved by recent
    // versions of ED Screenshot.
    ImGui::BeginDisabled(!_hasZBuffer);

    if (toggleButton(trLabel(ICON_MD_CENTER_FOCUS_STRONG, "Pick Focus Point"), _imageViewer.focusPickMode(), ImVec2(-FLT_MIN, 0.0f))) {
        _imageViewer.setFocusPickMode(!_imageViewer.focusPickMode());
    }

    itemTooltip(tr("Click or drag on the image to choose what is in focus (F)"));

    // Cubic scale: the usual blurs (0.01 to 0.1 of the maximum) take the
    // first half of the slider. The saved value is unchanged.
    if (amountSlider(trLabel("Blur"), &_settings.depthOfFieldBlur, 0.0f, 1.0f, 3.0f)) { _imageProcessingRenderer->setDepthOfFieldBlur(_settings.depthOfFieldBlur); }
    if (amountSlider(trLabel("Focus Range"), &_settings.depthOfFieldRange, 0.0f, 0.95f)) { _imageProcessingRenderer->setDepthOfFieldRange(_settings.depthOfFieldRange); }
    itemTooltip(tr("Depth around the focus point which stays sharp"));

    if (comboRow(trLabel("Quality"), &_settings.depthOfFieldQuality, trItems("Fast\0High\0"))) {
        _imageProcessingRenderer->setDepthOfFieldHighQuality(_settings.depthOfFieldQuality == 1);
    }

    itemTooltip(tr(
        "Fast: reduced resolution, for editing\n"
        "High: full resolution, smoother bokeh, slower (for the final image)"
    ));

    ImGui::EndDisabled();

    // Also used by the diffraction spikes, without any depth.
    apertureControls();
}


void GUI::apertureControls()
{
    ImGui::SeparatorText(tr("Aperture"));

    // Aperture shape: a polygon with one side per diaphragm blade, as
    // with a real lens, or a disc.
    int shape = _settings.apertureBlades ? 1 : 0;

    if (comboRow(trLabel("Shape"), &shape, trItems("Round\0Blades\0"))) {
        _settings.apertureBlades = shape == 1;
        _imageProcessingRenderer->setApertureBladeCount(_settings.apertureBlades ? _settings.apertureBladeCount : 0);
    }

    itemTooltip(tr("Shape of the blurred lights"));

    if (!_settings.apertureBlades) {
        return;
    }

    if (sliderWithDefault(trLabel("Blades"), &_settings.apertureBladeCount, 7, 3, 16)) { _imageProcessingRenderer->setApertureBladeCount(_settings.apertureBladeCount); }
    if (sliderWithDefault(trLabel("Rotation"), &_settings.apertureRotation, 0.0f, 0.0f, 180.0f, "%.0f\xc2\xb0")) { _imageProcessingRenderer->setApertureRotation(_settings.apertureRotation); }
    if (amountSlider(trLabel("Curvature"), &_settings.apertureCurvature)) { _imageProcessingRenderer->setApertureBladeCurvature(_settings.apertureCurvature); }
    itemTooltip(tr("Rounds the blades: 0 for straight edges, 100 for a circular aperture"));
}


void GUI::fogControls()
{
    missingDepthNotice();

    ImGui::BeginDisabled(!_hasZBuffer);

    if (amountSlider(trLabel("Amount"), &_settings.fogAmount)) { _imageProcessingRenderer->setFogAmount(_settings.fogAmount); }

    if (amountSlider(trLabel("Distance"), &_settings.fogDistance, 0.5f)) { _imageProcessingRenderer->setFogDistance(_settings.fogDistance); }
    itemTooltip(tr("Where the fog gets thick, from the nearest object (0) to the farthest one (100)"));

    if (amountSlider(trLabel("Softness"), &_settings.fogSoftness, 0.25f)) { _imageProcessingRenderer->setFogSoftness(_settings.fogSoftness); }
    itemTooltip(tr("Spreads the fog over the whole scene: 0 for a wall of fog, 25 for a real, uniform fog"));

    if (amountSlider(trLabel("Sky"), &_settings.fogSky)) { _imageProcessingRenderer->setFogSky(_settings.fogSky); }
    itemTooltip(tr("Fog in front of the stars: high values for an atmosphere, 0 for dust around the objects"));

    if (colorRow(trLabel("Fog Color"), &_settings.fogColor.x)) { _imageProcessingRenderer->setFogColor(_settings.fogColor); }

    ImGui::EndDisabled();
}


void GUI::missingDepthNotice()
{
    if (documentReady() && !_hasZBuffer) {
        hintText(tr("This image has no depth layer. Captures made with a recent version of ED Screenshot have one."));
    }
}


void GUI::masksPanel()
{
    // Next to the controls the first time, behind them, then where the user
    // left it.
    const ImGuiWindow* controls = ImGui::FindWindowByName("Controls");
    const bool firstUse = ImGui::FindWindowSettingsByID(ImHashStr("Masks")) == nullptr && ImGui::FindWindowByName("Masks") == nullptr;

    if (controls) {
        ImGui::SetNextWindowDockID(controls->DockId, ImGuiCond_FirstUseEver);
    }

    _masksPanelVisible = ImGui::Begin(trLabel("Masks")) && documentReady();
    _maskShapeActive = false;

    if (_masksPanelVisible) {
        // Same spacing as the controls panel
        ImGui::PushStyleVarY(ImGuiStyleVar_ItemSpacing, std::floor(0.5f * ImGui::GetStyle().ItemSpacing.y));
        ImGui::BeginDisabled(_showOriginal);

        ImGui::BeginGroup();
        masksList();
        ImGui::EndGroup();

        _maskShapeActive = ImGui::IsItemHovered();

        controlsSection(SettingsGroup::Cutout, ICON_MD_CONTENT_CUT, "Cutout", &GUI::cutoutControls);

        if (LocalMask* mask = selectedMask()) {
            ImGui::BeginGroup();
            maskShapeControls(*mask);
            ImGui::EndGroup();

            _maskShapeActive |= ImGui::IsItemHovered() || ImGui::IsItemActive();

            maskAdjustmentControls(*mask);
        }

        ImGui::EndDisabled();
        ImGui::PopStyleVar();
    }

    ImGui::End();

    // The tab of a new window is selected in the frame after it is added.
    if (firstUse) {
        _controlsFocusFrames = 2;
    }

    if (_controlsFocusFrames > 0) {
        ImGui::SetWindowFocus("Controls");
        --_controlsFocusFrames;
        wakeUp();
    }
}


void GUI::masksList()
{
    const std::vector<LocalMask>& masks = _settings.masks;

    const size_t brushCount = std::count_if(masks.begin(), masks.end(), [](const LocalMask& mask) {
        return mask.type == LOCAL_MASK_BRUSH;
    });

    ImGui::BeginDisabled(masks.size() >= LOCAL_MASKS_MAX);

    if (ImGui::Button(trLabel(ICON_MD_ADD, "Add Mask"))) {
        ImGui::OpenPopup("Add Mask");
    }

    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::BeginDisabled(!selectedMask());
    ImGui::Checkbox(trLabel("Show Overlay"), &_showMaskOverlay);
    ImGui::EndDisabled();

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("%s", tr("Shows the selected mask in red over the image (O)"));
    }

    if (ImGui::BeginPopup("Add Mask")) {
        // The depth is only in the images of recent versions of ED Screenshot.
        if (ImGui::MenuItem(trLabel(ICON_MD_AUTO_AWESOME, "Space"),            nullptr, false, _hasZBuffer)) { addMask(LocalMaskType::Space); }
        if (ImGui::MenuItem(trLabel(ICON_MD_ROCKET,       "Ships & Planets"),  nullptr, false, _hasZBuffer)) { addMask(LocalMaskType::Space, true); }
        if (ImGui::MenuItem(trLabel(ICON_MD_LAYERS,       "Depth Range"),      nullptr, false, _hasZBuffer)) { addMask(LocalMaskType::Depth); }
        ImGui::Separator();
        if (ImGui::MenuItem(trLabel(ICON_MD_GRADIENT,     "Linear Gradient")))  { addMask(LocalMaskType::Linear); }
        if (ImGui::MenuItem(trLabel(ICON_MD_TONALITY,     "Radial Gradient")))  { addMask(LocalMaskType::Radial); }
        if (ImGui::MenuItem(trLabel(ICON_MD_BRUSH,        "Brush"),            nullptr, false, brushCount < BRUSH_MASKS_MAX)) { addMask(LocalMaskType::Brush); }
        ImGui::EndPopup();
    }

    if (masks.empty()) {
        hintText(tr("Adjust a part of the image only"));
        return;
    }

    ImGui::Separator();

    // Deleted after the loop, which goes through the masks.
    int deleted = -1;
    std::array<int, LocalMaskTypeCount> numbers = {};

    for (int i = 0; i < (int)masks.size(); ++i) {
        LocalMask& mask = _settings.masks[i];
        const bool space = mask.type == LOCAL_MASK_SPACE;

        const std::string name =
            std::string(tr((space && mask.invert) ? "Ships & Planets" : localMaskTypeName((LocalMaskType)mask.type))) +
            " " + std::to_string(++numbers[mask.type]) +
            ((_settings.cutout.enabled && mask.cutout != CUTOUT_UNUSED) ? " " ICON_MD_CONTENT_CUT : "");

        ImGui::PushID(i);

        if (ImGui::SmallButton(mask.enabled ? ICON_MD_VISIBILITY : ICON_MD_VISIBILITY_OFF)) {
            mask.enabled = !mask.enabled;
            applyMasks();
        }

        ImGui::SameLine();

        if (ImGui::SmallButton(ICON_MD_DELETE)) {
            deleted = i;
        }

        ImGui::SameLine();

        // A click on the selected mask unselects it, and hides its tool.
        if (ImGui::Selectable(name.c_str(), i == _selectedMask)) {
            _selectedMask = (i == _selectedMask) ? -1 : i;
            setRetouchMode(false);
            _maskTool.setMask(nullptr, nullptr);
        }

        ImGui::PopID();
    }

    if (deleted >= 0) {
        _settings.masks.erase(_settings.masks.begin() + deleted);

        if (_selectedMask >= deleted) {
            _selectedMask = (_selectedMask == deleted) ? -1 : _selectedMask - 1;
        }

        _maskTool.setMask(nullptr, nullptr);
        applyMasks();
    }
}


void GUI::maskShapeControls(LocalMask& mask)
{
    ImGui::SeparatorText(tr("Mask"));

    bool changed = false;

    if (_settings.cutout.enabled) {
        changed |= comboRow(trLabel("Cutout"), &mask.cutout, trItems("Not Used\0Add\0Subtract\0Intersect\0"));

        itemTooltip(tr(
            "What the mask does to the part of the image kept by the masks above it:\n"
            "adds to it, removes from it, or only keeps what they have in common"
        ));
    }

    switch ((LocalMaskType)mask.type) {
        case LocalMaskType::Depth:
            if (amountSlider(trLabel("Near"), &mask.depthNear)) {
                mask.depthFar = std::max(mask.depthFar, mask.depthNear);
                changed = true;
            }

            if (amountSlider(trLabel("Far"), &mask.depthFar, 1.0f)) {
                mask.depthNear = std::min(mask.depthNear, mask.depthFar);
                changed = true;
            }

            changed |= amountSlider(trLabel("Feather"), &mask.depthFeather, 0.05f, 0.5f);

            hintText(tr("Click on the image to pick a depth."));
            break;

        case LocalMaskType::Linear:
            hintText(tr("Drag on the image to move the gradient."));
            break;

        case LocalMaskType::Radial:
            changed |= amountSlider(trLabel("Feather"), &mask.radialFeather, 0.5f);
            break;

        case LocalMaskType::Brush: {
            MaskTool::Brush& brush = _maskTool.brush();
            int mode = brush.erase ? 1 : 0;

            ImGui::RadioButton(trLabel("Paint"), &mode, 0);
            ImGui::SameLine();
            ImGui::RadioButton(trLabel("Erase"), &mode, 1);
            ImGui::SameLine();
            brush.erase = mode == 1;

            ImGui::BeginDisabled(mask.strokes.empty());

            if (ImGui::SmallButton(trLabel("Clear"))) {
                mask.strokes.clear();
                changed = true;
            }

            ImGui::EndDisabled();

            float size = brush.radius * 100.0f;

            if (sliderWithDefault(trLabel("Size"), &size, 5.0f, 100.0f * MaskTool::MinBrushRadius, 100.0f * MaskTool::MaxBrushRadius, "%.1f")) {
                brush.radius = size / 100.0f;
            }

            amountSlider(trLabel("Feather"), &brush.feather, 0.5f);
            if (amountSlider(trLabel("Flow"), &brush.flow, 1.0f)) {
                brush.flow = std::max(brush.flow, 0.01f);
            }

            hintText(tr("Alt to erase, Ctrl + wheel for the size."));
            break;
        }

        default:
            break;
    }

    changed |= ImGui::Checkbox(trLabel("Invert"), &mask.invert);

    if (mask.type == LOCAL_MASK_LINEAR || mask.type == LOCAL_MASK_RADIAL) {
        comboRow(trLabel("Handles"), &_maskHandles, trItems("Automatic\0Always\0Never\0"));

        itemTooltip(tr(
            "When the handles of the gradient are shown over the image.\n"
            "Automatic: only while the mouse is on the image, on the list of the masks or on these controls.\n"
            "H hides them, or shows them again"
        ));
    }

    if (changed) {
        // Show what the mask covers, until it changes the image.
        const bool visible = mask.hasAdjustments() || (_settings.cutout.enabled && mask.cutout != CUTOUT_UNUSED);

        _showMaskOverlay |= !visible;
        applyMasks();
    }
}


void GUI::maskAdjustmentControls(LocalMask& mask)
{
    // Same sections and order as the controls panel.
    ImGui::SeparatorText(tr("Adjustments"));

    bool changed = false;

    changed |= amountSlider(trLabel("Amount"),     &mask.amount, 1.0f);
    ImGui::Separator();
    changed |= adjustmentSlider(trLabel("Temperature"), &mask.temperature, &TEMPERATURE_GRADIENT);
    changed |= adjustmentSlider(trLabel("Tint"),        &mask.tint,        &TINT_GRADIENT);
    ImGui::Separator();
    changed |= sliderWithDefault(trLabel("Exposure"),   &mask.exposure, 0.0f, -8.0f, 8.0f, "%+.2f");
    changed |= adjustmentSlider(trLabel("Contrast"),    &mask.contrast);
    changed |= adjustmentSlider(trLabel("Highlights"),  &mask.highlights);
    changed |= adjustmentSlider(trLabel("Shadows"),     &mask.shadows);
    changed |= adjustmentSlider(trLabel("Whites"),      &mask.whites);
    changed |= adjustmentSlider(trLabel("Blacks"),      &mask.blacks);
    ImGui::Separator();
    changed |= adjustmentSlider(trLabel("Texture"),     &mask.texture);
    changed |= adjustmentSlider(trLabel("Clarity"),     &mask.clarity);
    changed |= adjustmentSlider(trLabel("Vibrance"),    &mask.vibrance);
    changed |= adjustmentSlider(trLabel("Saturation"),  &mask.saturation);

    if (changed) {
        // The overlay would hide the result.
        _showMaskOverlay = false;
        applyMasks();
    }
}


void GUI::cutoutControls()
{
    CutoutSettings& cutout = _settings.cutout;
    bool enabled = cutout.enabled;

    if (checkboxRow(trLabel("Isolate"), &enabled)) {
        setCutoutEnabled(enabled);
    }

    itemTooltip(tr(
        "Only keeps the part of the image chosen by the masks, for a sticker or a thumbnail.\n"
        "Export it as PNG or TIFF to keep the transparency"
    ));

    if (!cutout.enabled) {
        return;
    }

    // Always there, for the sliders not to move when the overlay is hidden.
    if (selectedMask()) {
        ImGui::TextDisabled("%s", _showMaskOverlay ? tr("Press O to see the result.") : tr("Press O to see the mask."));
    }

    bool changed = false;

    changed |= sliderWithDefault(trLabel("Edge"), &cutout.edgeShift, 0.0f, -5.0f, 5.0f, "%+.1f px");
    itemTooltip(tr("Shrinks or expands the subject: slightly negative to remove what is left of the background"));

    changed |= sliderWithDefault(trLabel("Feather"), &cutout.edgeFeather, 0.0f, 0.0f, 20.0f, "%.1f px");

    float outlinePercent = cutout.outlineWidth * 100.0f;

    if (sliderWithDefault(trLabel("Outline"), &outlinePercent, 0.0f, 0.0f, 5.0f, "%.1f %%")) {
        cutout.outlineWidth = outlinePercent / 100.0f;
        changed = true;
    }

    itemTooltip(tr("Border of a sticker, as a part of the image height"));

    ImGui::BeginDisabled(cutout.outlineWidth == 0.0f);
    changed |= colorRow(trLabel("Outline Color"), &cutout.outlineColor.x);
    ImGui::EndDisabled();

    changed |= amountSlider(trLabel("Rest"), &cutout.restOpacity);
    itemTooltip(tr("Opacity of the rest of the image, behind the subject"));

    changed |= checkboxRow(trLabel("Background"), &cutout.background);

    ImGui::BeginDisabled(!cutout.background);
    changed |= colorRow(trLabel("Color"), &cutout.backgroundColor.x);
    ImGui::EndDisabled();

    if (changed) {
        // The overlay would hide the result.
        _showMaskOverlay = false;
        _imageProcessingRenderer->setCutout(cutout);
        applyMasks();
    }
}


void GUI::setCutoutEnabled(bool enabled)
{
    std::vector<LocalMask>& masks = _settings.masks;

    _settings.cutout.enabled = enabled;

    const bool hasMask = std::any_of(masks.begin(), masks.end(), [](const LocalMask& mask) {
        return mask.cutout != CUTOUT_UNUSED;
    });

    if (enabled && !hasMask && masks.size() < LOCAL_MASKS_MAX) {
        // The subject usually is an object at a given distance: one click on it
        // is enough to pick its depth.
        addMask(_hasZBuffer ? LocalMaskType::Depth : LocalMaskType::Radial);

        LocalMask& mask = masks.back();
        mask.cutout = CUTOUT_ADD;

        if (_hasZBuffer) {
            mask.depthNear      = 0.4f;
            mask.depthFar       = 0.6f;
            mask.depthFeather   = 0.01f;
        }
        else {
            mask.radialFeather = 0.0f;
        }
    }

    _imageProcessingRenderer->setCutout(_settings.cutout);
    applyMasks();
}


void GUI::addMask(LocalMaskType type, bool invert)
{
    LocalMask mask;
    mask.type = (int)type;
    mask.invert = invert;

    _settings.masks.push_back(mask);
    _selectedMask = (int)_settings.masks.size() - 1;

    // Shows what is covered until an adjustment is changed.
    _showMaskOverlay = true;

    _imageViewer.setCropMode(false);
    _imageViewer.setFocusPickMode(false);
    setRetouchMode(false);

    _maskTool.setMask(nullptr, nullptr);

    if (type == LocalMaskType::Linear || type == LocalMaskType::Radial) {
        _maskTool.drawNewGradient();
    }

    applyMasks();
}


void GUI::applyMasks()
{
    _renderedMaskOverlay = maskOverlay();
    _imageProcessingRenderer->setLocalMasks((_showOriginal ? _defaultSettings : _settings).masks, _renderedMaskOverlay);
}


void GUI::hideOutdatedMaskOverlay()
{
    if (maskOverlay() < 0) {
        return;
    }

    // The edits of the masks decide by themselves, see their controls.
    ImageSettings before = _history.current();
    before.masks  = _settings.masks;
    before.cutout = _settings.cutout;
    before.crop   = _settings.crop;

    if (_settings != before) {
        _showMaskOverlay = false;
    }
}


void GUI::toggleMaskHandles()
{
    if (_maskHandles == MaskHandlesNever) {
        _maskHandles = _shownMaskHandles;
    }
    else {
        _shownMaskHandles = _maskHandles;
        _maskHandles = MaskHandlesNever;
    }
}


bool GUI::maskHandlesVisible() const
{
    if (_maskHandles != MaskHandlesAutomatic) {
        return _maskHandles == MaskHandlesAlways;
    }

    // The drag of a slider can go over the image: the viewer is not focused then.
    const bool overImage =
        ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
        (!ImGui::IsAnyItemActive() || ImGui::IsWindowFocused());

    return overImage || _maskShapeActive;
}


int GUI::maskOverlay() const
{
    const bool shown =
        _showMaskOverlay && _masksPanelVisible && !_showOriginal &&
        _selectedMask < (int)_settings.masks.size();

    return shown ? _selectedMask : -1;
}


LocalMask* GUI::selectedMask()
{
    const bool valid = _selectedMask >= 0 && _selectedMask < (int)_settings.masks.size();

    return valid ? &_settings.masks[_selectedMask] : nullptr;
}


void GUI::histogramPanel()
{
    // The height follows the content, see fitHistogramHeight().
    if (histogramNode() != nullptr) {
        ImGuiWindowClass histogramClass;
        histogramClass.DockNodeFlagsOverrideSet = ImGuiDockNodeFlags_NoResizeY;

        ImGui::SetNextWindowClass(&histogramClass);
    }

    if (ImGui::Begin(trLabel("Histogram"), nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        if (!documentReady()) {
            _histogramView.draw(HistogramData());
        }
        else if (_showOriginal) {
            _histogramView.draw(_histogram->data());
        }
        else {
            // The zones of the histogram drive the tone adjustments, as in
            // Lightroom. The values are the ones of the controls panel.
            HistogramView::ToneControls tones;

            tones[HistogramView::Blacks]     = { &_settings.blacks };
            tones[HistogramView::Shadows]    = { &_settings.shadows };
            tones[HistogramView::Highlights] = { &_settings.highlights };
            tones[HistogramView::Whites]     = { &_settings.whites };

            // Exposure in stops, 4 stops over the whole width.
            tones[HistogramView::Exposure]   = { &_settings.exposure, -8.0f, 8.0f, 0.0f, 4.0f, 1.0f, "%+.2f" };

            switch (_histogramView.draw(_histogram->data(), &tones)) {
                case HistogramView::Blacks:     _imageProcessingRenderer->setBlacks(_settings.blacks);         break;
                case HistogramView::Shadows:    _imageProcessingRenderer->setShadows(_settings.shadows);       break;
                case HistogramView::Exposure:   _imageProcessingRenderer->setExposure(_settings.exposure);     break;
                case HistogramView::Highlights: _imageProcessingRenderer->setHighlights(_settings.highlights); break;
                case HistogramView::Whites:     _imageProcessingRenderer->setWhites(_settings.whites);         break;
                default:                        break;
            }
        }
    }

    ImGui::End();
}


void GUI::forgetHiddenPanels()
{
    const ImGuiWindowSettings* viewer = ImGui::FindWindowSettingsByID(ImHashStr("Viewer"));

    if (viewer == nullptr || viewer->DockId == 0) {
        return;
    }

    for (const char* panel : PanelNames) {
        const ImGuiWindowSettings* settings = ImGui::FindWindowSettingsByID(ImHashStr(panel));

        if (settings && settings->DockId == viewer->DockId) {
            ImGui::ClearWindowSettings(panel);
        }
    }
}


void GUI::dockHistogramPanel()
{
    if (ImGui::FindWindowSettingsByID(ImHashStr("Histogram")) != nullptr) {
        return;
    }

    const ImGuiWindowSettings* controls = ImGui::FindWindowSettingsByID(ImHashStr("Controls"));

    if (controls == nullptr || controls->DockId == 0 || ImGui::DockBuilderGetNode(controls->DockId) == nullptr) {
        return;
    }

    // Split the node of the controls: the controls move to the bottom part.
    const ImGuiID parentNode = controls->DockId;
    const float parentHeight = std::max(ImGui::DockBuilderGetNode(parentNode)->Size.y, 1.0f);
    const float histogramRatio = std::clamp(HistogramHeight * ImGui::GetFontSize() / parentHeight, 0.15f, HistogramMaxShare);

    const ImGuiID histogramNode = ImGui::DockBuilderSplitNode(
        parentNode, ImGuiDir_Up, histogramRatio, nullptr, nullptr);

    ImGui::DockBuilderDockWindow("Histogram", histogramNode);
    ImGui::DockBuilderFinish(parentNode);
}


ImGuiDockNode* GUI::histogramNode()
{
    const ImGuiWindow* window = ImGui::FindWindowByName("Histogram");
    ImGuiDockNode* node = window ? window->DockNode : nullptr;

    // The other panels in the same tabs need the whole height.
    if (node == nullptr || node->Windows.Size != 1) {
        return nullptr;
    }

    const ImGuiDockNode* parent = node->ParentNode;

    return parent && parent->SplitAxis == ImGuiAxis_Y ? node : nullptr;
}


void GUI::fitHistogramHeight()
{
    ImGuiDockNode* node = histogramNode();

    if (node == nullptr) {
        return;
    }

    const ImVec2 padding = ImGui::GetStyle().WindowPadding;
    const float decorations = ImGui::GetFrameHeight() + 2.0f * padding.y;

    const float minHeight = decorations + HistogramView::minHeight();
    const float maxHeight = decorations + HistogramView::maxHeight(node->Size.x - 2.0f * padding.x);
    const float sharedHeight = HistogramMaxShare * node->ParentNode->Size.y;

    // Computed again from the current layout, never from the previous height:
    // the histogram gets its size back when the window is enlarged.
    node->Size.y = std::ceil(std::max(std::min(maxHeight, sharedHeight), minHeight));

    // The panel next to it takes the rest.
    node->WantLockSizeOnce = true;
}


void GUI::imageViewer()
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    setNextViewerDocking();
    const bool open = ImGui::Begin(trLabel("Viewer"));
    ImGui::PopStyleVar();

    if (open) {
        // The other modes of the viewer end the retouching.
        if (_imageViewer.cropMode() || _imageViewer.focusPickMode()) {
            setRetouchMode(false);
        }

        const bool retouching = _retouchMode && !_showOriginal;

        // The tool of the selected mask, while its panel is visible.
        LocalMask* mask = (_masksPanelVisible && !_showOriginal && !retouching) ? selectedMask() : nullptr;

        _retouchTool.setSpots(retouching ? &_settings.retouches : nullptr, _pDocument);
        _maskTool.setMask(mask, _pDocument);
        _maskTool.setHandlesVisible(maskHandlesVisible());
        _imageViewer.setTool(retouching ? static_cast<ViewerTool*>(&_retouchTool) : mask ? &_maskTool : nullptr);
        _imageViewer.setTransparent(!_showOriginal && _renderedMaskOverlay < 0 && _settings.cutout.transparent());

        _imageViewer.draw(
            (ImTextureID)(_processedImageDisplay ? _displayDescriptorSet : _imageDescriptorSet),
            (float)_pDocument->imageRGB().width(),
            (float)_pDocument->imageRGB().height()
        );

        ImVec2 focusPoint;

        if (_imageViewer.takeFocusPick(focusPoint)) {
            setFocusPoint(focusPoint);
        }

        if (_showOriginal) {
            const ImGuiStyle& style = ImGui::GetStyle();
            const ImVec2 windowPos = ImGui::GetWindowPos();
            const ImVec2 contentMin = ImGui::GetWindowContentRegionMin();

            const ImVec2 min(windowPos.x + contentMin.x + style.WindowPadding.x, windowPos.y + contentMin.y + style.WindowPadding.y);
            const ImVec2 textSize = ImGui::CalcTextSize(tr("Original"));
            const ImVec2 max(min.x + textSize.x + 2.0f * style.FramePadding.x, min.y + textSize.y + 2.0f * style.FramePadding.y);

            ImDrawList* drawList = ImGui::GetWindowDrawList();
            drawList->AddRectFilled(min, max, IM_COL32(0, 0, 0, 180), style.FrameRounding);
            drawList->AddText(ImVec2(min.x + style.FramePadding.x, min.y + style.FramePadding.y), IM_COL32_WHITE, tr("Original"));
        }
    }

    ImGui::End();
}


void GUI::welcomeScreen()
{
    // Takes the place of the viewer until an image is opened.
    setNextViewerDocking();

    if (ImGui::Begin(trLabel("Viewer"))) {
        const ImGuiStyle& style = ImGui::GetStyle();
        const float fontSize = ImGui::GetFontSize();
        const ImVec2 windowSize = ImGui::GetWindowSize();

        const auto centeredText = [&](const char* text, bool disabled) {
            ImGui::SetCursorPosX(std::floor(0.5f * (windowSize.x - ImGui::CalcTextSize(text).x)));

            if (disabled) {
                ImGui::TextDisabled("%s", text);
            }
            else {
                ImGui::TextUnformatted(text);
            }
        };

        if (_documentLoading) {
            ImGui::SetCursorPosY(std::floor(0.5f * (windowSize.y - fontSize)));
            centeredText(tr("Loading..."), true);
        }
        else {
            const float iconSize = std::round(5.0f * fontSize);
            const std::string openLabel = trLabel(ICON_MD_FOLDER_OPEN, "Open an Image...");
            const ImVec2 buttonSize(ImGui::CalcTextSize(openLabel.c_str(), nullptr, true).x + 2.0f * fontSize, 2.2f * fontSize);

            // As many recent files as the window has room for
            constexpr float MaxRecentFiles = 5.0f;

            const float lineHeight = ImGui::GetTextLineHeightWithSpacing();
            const float freeHeight = windowSize.y - iconSize - 11.0f * fontSize;
            const size_t recentCount = std::min(_recentFiles.paths().size(), (size_t)std::clamp(freeHeight / lineHeight - 1.0f, 0.0f, MaxRecentFiles));
            const float recentHeight = (recentCount > 0) ? (float)(recentCount + 1) * lineHeight + fontSize : 0.0f;

            ImGui::SetCursorPosY(std::max(std::floor(0.5f * (windowSize.y - recentHeight) - iconSize - 3.0f * fontSize), style.WindowPadding.y));

            const ImVec2 cursor = ImGui::GetCursorScreenPos();
            const ImVec2 iconPos(ImGui::GetWindowPos().x + std::floor(0.5f * (windowSize.x - iconSize)), cursor.y);

            drawAppIcon(ImGui::GetWindowDrawList(), iconPos, iconSize);
            ImGui::Dummy(ImVec2(0.0f, iconSize + fontSize));

            ImGui::PushFont(nullptr, 1.5f * style.FontSizeBase);
            centeredText(APP_NAME_STR, false);
            ImGui::PopFont();

            centeredText(tr("Open a capture, or drop it here"), true);
            ImGui::Dummy(ImVec2(0.0f, 0.5f * fontSize));

            ImGui::SetCursorPosX(std::floor(0.5f * (windowSize.x - buttonSize.x)));

            if (primaryButton(openLabel.c_str(), buttonSize)) {
                requestOpenFile();
            }

            centeredText("TIFF, OpenEXR", true);

            if (recentCount > 0) {
                ImGui::Dummy(ImVec2(0.0f, fontSize - style.ItemSpacing.y));
                centeredText(tr("Recent Files"), true);
                recentFileLinks(recentCount);
            }
        }
    }

    ImGui::End();
}


void GUI::recentFileLinks(size_t count)
{
    // Opened after the loop, which goes through the list.
    std::filesystem::path opened;

    for (size_t i = 0; i < count; ++i) {
        const std::filesystem::path& filepath = _recentFiles.paths()[i];
        const std::string name = filepath.filename().u8string();
        const ImVec2 size = ImGui::CalcTextSize(name.c_str());

        ImGui::PushID((int)i);
        ImGui::SetCursorPosX(std::max(std::floor(0.5f * (ImGui::GetWindowWidth() - size.x)), ImGui::GetStyle().WindowPadding.x));

        // The names are free text: "##" must not be cut from the label.
        const ImVec2 position = ImGui::GetCursorScreenPos();

        if (ImGui::InvisibleButton("##File", size)) {
            opened = filepath;
        }

        const bool hovered = ImGui::IsItemHovered();

        if (hovered) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }

        ImGui::GetWindowDrawList()->AddText(position, ImGui::GetColorU32(hovered ? ImGuiCol_Text : ImGuiCol_TextLink), name.c_str());
        itemTooltip(filepath.u8string().c_str());
        ImGui::PopID();
    }

    if (!opened.empty()) {
        requestOpenRecent(opened);
    }
}


void GUI::recentFilesMenu()
{
    // Opened after the loop, which goes through the list.
    std::filesystem::path opened;

    for (const std::filesystem::path& filepath : _recentFiles.paths()) {
        const std::string fullPath = filepath.u8string();

        // The names are free text: "##" must not be cut from the label.
        ImGui::PushID(fullPath.c_str());

        if (ImGui::Selectable("##File")) {
            opened = filepath;
        }

        itemTooltip(fullPath.c_str());
        ImGui::SameLine(0.0f, 0.0f);
        ImGui::TextUnformatted(filepath.filename().u8string().c_str());
        ImGui::PopID();
    }

    ImGui::Separator();

    if (ImGui::MenuItem(trLabel(ICON_MD_DELETE, "Clear the List"))) {
        _recentFiles.clear();
    }

    if (!opened.empty()) {
        requestOpenRecent(opened);
    }
}


void GUI::requestOpenRecent(const std::filesystem::path& filepath)
{
    std::error_code error;

    if (std::filesystem::exists(filepath, error)) {
        open(filepath);
    }
    else {
        _recentFiles.remove(filepath);
        setErrorMessage(tr("This file no longer exists: ") + filepath.u8string());
    }
}


void GUI::showInFolder(const std::vector<std::filesystem::path>& filepaths)
{
    try {
        showInFileManager(filepaths);
    }
    catch (const std::exception& e) {
        setErrorMessage(trPrefix(e.what()));
    }
}


void GUI::setNextViewerDocking()
{
    // The image needs neither a tab nor the room it takes. A panel dropped
    // over it would be hidden, without any tab to show it: panels only go
    // next to it.
    ImGuiWindowClass viewerClass;
    viewerClass.DockNodeFlagsOverrideSet = (int)ImGuiDockNodeFlags_NoTabBar | (int)ImGuiDockNodeFlags_NoDockingOverMe;

    ImGui::SetNextWindowClass(&viewerClass);
}


void GUI::editMenu()
{
    const bool ready = documentReady();

    if (ImGui::MenuItem(trLabel(ICON_MD_UNDO, "Undo"), "Ctrl+Z", nullptr, ready && _history.canUndo())) { undo(); }
    if (ImGui::MenuItem(trLabel(ICON_MD_REDO, "Redo"), "Ctrl+Y", nullptr, ready && _history.canRedo())) { redo(); }
    ImGui::Separator();
    if (ImGui::MenuItem(trLabel(ICON_MD_CONTENT_COPY,  "Copy Settings"),  "Ctrl+Shift+C", nullptr, ready)) { copySettings(); }
    if (ImGui::MenuItem(trLabel(ICON_MD_CONTENT_PASTE, "Paste Settings"), "Ctrl+Shift+V", nullptr, ready)) { pasteSettings(); }
    ImGui::Separator();
    if (ImGui::MenuItem(trLabel(ICON_MD_RESTART_ALT,   "Reset Adjustments"), nullptr, nullptr, ready)) {
        setAdjustments(_defaultSettings, "Reset Adjustments");
    }
    if (ImGui::MenuItem(trLabel(ICON_MD_RESTART_ALT,   "Reset Image"), nullptr, nullptr, ready && _settings != _defaultSettings)) { resetImage(); }
    ImGui::Separator();
    if (ImGui::BeginMenu(trLabel(ICON_MD_SETTINGS, "Preferences"))) {
        if (ImGui::BeginMenu(trLabel(ICON_MD_LANGUAGE, "Language"))) {
            languageMenuItems();
            ImGui::EndMenu();
        }

        if (ImGui::MenuItem(trLabel(ICON_MD_SAVE, "Save Automatically"), nullptr, _autoSave)) {
            _autoSave = !_autoSave;
            _autoSaveFailed = false;
            ImGui::MarkIniSettingsDirty();
        }

        itemTooltip(tr(
            "The settings are written in the opened image after each pause, and when it is closed.\n"
            "The image itself never changes."
        ));

        automaticUpdateMenuItem();
        ImGui::Separator();
        journalMenu();
        ImGui::EndMenu();
    }
}


void GUI::presetsMenu()
{
    const bool ready = documentReady();

    ImGui::SeparatorText(tr("Built-in Presets"));

    // Not the same IDs as the presets of the user, which can have these names.
    ImGui::PushID("BuiltIn");

    for (const BuiltInPreset& preset : builtInPresets()) {
        if (ImGui::Selectable(trLabel(preset.name), false, ready ? 0 : ImGuiSelectableFlags_Disabled)) {
            _editName = std::string("Built-in preset: ") + preset.name;
            setSettings(_settings.withLookOf(preset.settings));
        }
    }

    ImGui::PopID();
    ImGui::SeparatorText(tr("My Presets"));

    // Applied or deleted after the loop, which goes through the names.
    std::string applied;
    std::string deleted;

    for (const std::string& name : _presets.names()) {
        // The names are free text: "##" must not be cut from the label.
        ImGui::PushID(name.c_str());

        if (ImGui::Selectable("##Preset", false, ready ? 0 : ImGuiSelectableFlags_Disabled)) {
            applied = name;
        }

        ImGui::SameLine(0.0f, 0.0f);
        ImGui::TextUnformatted(name.c_str());
        ImGui::PopID();
    }

    if (_presets.names().empty()) {
        ImGui::TextDisabled("%s", tr("No preset yet"));
    }

    ImGui::Separator();

    if (ImGui::MenuItem(trLabel(ICON_MD_SAVE, "Save Preset..."), nullptr, nullptr, ready)) {
        _openSavePresetPopup = true;
    }

    if (ImGui::BeginMenu(trLabel(ICON_MD_DELETE, "Delete Preset"), !_presets.names().empty())) {
        for (const std::string& name : _presets.names()) {
            ImGui::PushID(name.c_str());

            if (ImGui::Selectable("##Preset")) {
                deleted = name;
            }

            ImGui::SameLine(0.0f, 0.0f);
            ImGui::TextUnformatted(name.c_str());
            ImGui::PopID();
        }

        ImGui::EndMenu();
    }

    try {
        if (!applied.empty()) {
            setAdjustments(_presets.load(applied), "Preset: " + applied);
        }

        if (!deleted.empty()) {
            _presets.remove(deleted);
        }
    }
    catch (const std::exception& e) {
        setErrorMessage(trPrefix(e.what()));
    }
}


void GUI::savePresetPopup()
{
    if (_openSavePresetPopup) {
        _openSavePresetPopup = false;
        _presetName[0] = '\0';
        ImGui::OpenPopup("Save Preset");
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    if (ImGui::BeginPopupModal(trLabel("Save Preset"), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(tr("The crop and the focus point are not part of the preset."));

        if (ImGui::IsWindowAppearing()) {
            ImGui::SetKeyboardFocusHere();
        }

        ImGui::SetNextItemWidth(-FLT_MIN);
        const bool entered = ImGui::InputTextWithHint("##Name", tr("Name"), _presetName, sizeof(_presetName), ImGuiInputTextFlags_EnterReturnsTrue);

        const std::string name = _presetName;
        const bool valid = PresetLibrary::isValidName(name);

        // The line is always there so that the layout does not move.
        if (!name.empty() && !valid) {
            ImGui::TextDisabled("%s", tr("This name cannot be used for a file"));
        }
        else if (_presets.contains(name)) {
            ImGui::TextDisabled("%s", tr("The existing preset will be replaced"));
        }
        else {
            ImGui::NewLine();
        }

        ImGui::BeginDisabled(!valid);
        const bool save = primaryButton(trLabel("Save"));
        ImGui::EndDisabled();

        ImGui::SameLine();

        const bool cancel = ImGui::Button(trLabel("Cancel")) || ImGui::IsKeyPressed(ImGuiKey_Escape, false);

        if (cancel) {
            ImGui::CloseCurrentPopup();
        }
        else if (valid && (save || entered)) {
            try {
                _presets.save(name, _settings);
            }
            catch (const std::exception& e) {
                setErrorMessage(tr("Failed to save preset: ") + trPrefix(e.what()));
            }

            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}


void GUI::historyPanel()
{
    if (!_showHistory) {
        return;
    }

    // Next to the controls the first time, then where the user left it.
    if (const ImGuiWindow* controls = ImGui::FindWindowByName("Controls")) {
        ImGui::SetNextWindowDockID(controls->DockId, ImGuiCond_FirstUseEver);
    }

    hideDockCloseButton();

    if (ImGui::Begin(trLabel("History"), &_showHistory)) {
        if (!documentReady()) {
            ImGui::TextDisabled("%s", tr("No image"));
        }
        else {
            const std::vector<EditHistory::Step>& steps = _history.steps();
            size_t selected = _history.currentStep();

            // Last edit first
            for (size_t i = steps.size(); i-- > 0;) {
                const bool undone = i > _history.currentStep();

                ImGui::PushID((int)i);

                if (undone) {
                    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                }

                if (ImGui::Selectable(editNameText(steps[i].name).c_str(), i == _history.currentStep())) {
                    selected = i;
                }

                if (undone) {
                    ImGui::PopStyleColor();
                }

                ImGui::PopID();
            }

            if (selected != _history.currentStep()) {
                setSettings(_history.goTo(selected));
            }
        }
    }

    ImGui::End();
}


void GUI::applySettings()
{
    const ImageSettings& settings = _showOriginal ? _defaultSettings : _settings;
    ImageProcessingRenderer& renderer = *_imageProcessingRenderer;

    applyAdjustments(renderer, settings);

    applyMasks();

    setFocusPoint(_settings.focusPoint);
}


void GUI::setSettings(const ImageSettings& settings)
{
    _settings = settings;
    _showOriginal = false;
    _selectedMask = std::min(_selectedMask, (int)_settings.masks.size() - 1);

    // The viewer has the last word on the crop: it ignores invalid ones.
    _imageViewer.setCropState(_settings.crop);
    _settings.crop = _imageViewer.cropState();

    applySettings();
}


void GUI::setAdjustments(const ImageSettings& adjustments, const std::string& editName)
{
    _editName = editName;
    setSettings(_settings.withAdjustmentsOf(adjustments));
}


void GUI::resetImage()
{
    _editName = "Reset Image";
    setSettings(_defaultSettings);
}


void GUI::trackEdits()
{
    _settings.crop = _imageViewer.cropState();

    // Wait for the end of the drag, or of the text input.
    if (ImGui::IsAnyItemActive()) {
        return;
    }

    if (_settings != _history.current()) {
        const std::string name = _editName.empty() ? changedSettingName(_history.current(), _settings) : _editName;

        // The first click of the double click which resets a slider also moved
        // it: both make a single edit.
        const double time = ImGui::GetTime();
        const bool doubleClick =
            ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) &&
            time - _lastEditTime < (double)ImGui::GetIO().MouseDoubleClickTime;

        _history.commit(name, _settings, doubleClick);
        _lastEditTime = time;
    }

    _editName.clear();
}


void GUI::undo()
{
    // Not in the middle of a drag, whose edit is not in the history yet.
    if (_history.canUndo() && !ImGui::IsAnyItemActive()) {
        setSettings(_history.undo());
    }
}


void GUI::redo()
{
    if (_history.canRedo() && !ImGui::IsAnyItemActive()) {
        setSettings(_history.redo());
    }
}


void GUI::copySettings()
{
    ImGui::SetClipboardText(serializeSettings(_settings, SettingsScope::Adjustments).c_str());
}


void GUI::pasteSettings()
{
    const char* text = ImGui::GetClipboardText();
    ImageSettings settings;

    if (text && parseSettings(text, settings)) {
        setAdjustments(settings, "Paste Settings");
    }
    else {
        setErrorMessage(tr("There are no settings to paste: copy them from another image first."));
    }
}


void GUI::setShowOriginal(bool showOriginal)
{
    if (_showOriginal != showOriginal) {
        _showOriginal = showOriginal;
        applySettings();
    }
}


void GUI::setFocusPoint(const ImVec2& imagePoint)
{
    _settings.focusPoint = imagePoint;
    _imageViewer.setFocusPoint(imagePoint);
    _imageProcessingRenderer->setFocusDepth(_pDocument->focusDepthAt(imagePoint.x, imagePoint.y));
}


void GUI::eventFileDropped(const std::filesystem::path& filepath)
{
    std::error_code error;

    if (std::filesystem::is_directory(filepath, error)) {
        _library.setFolder(filepath);
        _showLibrary = true;
    }
    else if (CaptureLibrary::isSupported(filepath)) {
        // Opened before the next frame, see eventBeforeFrame()
        _pendingOpenPath = filepath;
        _openedPath = filepath;
    }
    else {
        setErrorMessage(tr("Unsupported image format: ") + filepath.filename().u8string());
    }
}


void GUI::eventOpenFile(SDL_Window* parent)
{
    // Open file dialog
    SDL_DialogFileFilter filters[] = {
        { "TIFF", "tiff;tif" },
        { "OpenEXR", "exr" }
    };

    SDL_ShowOpenFileDialog(
        GUI::onFileOpen,            // callback
        this,                       // userdata
        parent,                     // parent window
        filters,
        SDL_arraysize(filters),
        nullptr,                     // default location
        false                        // allow_many
    );
}


void GUI::eventSaveFile(SDL_Window* parent)
{
    // Written in the opened file itself: its image does not change.
    if (hasUnsavedChanges()) {
        saveDocument(_documentPath);
    }
}


void GUI::eventSaveAsFile(SDL_Window* parent)
{
    if (!documentReady()) {
        return;
    }

    // Proposes the name of a copy: Save writes in the opened file.
    const std::string defaultPath = io::uniquePath(
        _documentPath.parent_path(),
        _documentPath.stem().u8string(),
        _documentPath.extension().u8string()
    ).u8string();

    // Save As file dialog
    SDL_ShowSaveFileDialog(
        GUI::onFileSave,            // callback
        this,                       // userdata
        parent,                     // parent window
        saveFilters,
        SDL_arraysize(saveFilters),
        defaultPath.c_str()         // default location
    );
}


void GUI::eventExportFile(SDL_Window* parent)
{
    if (!documentReady()) {
        return;
    }

    const std::string defaultName = exportName(documentCapture()) + _exportSettings.extension();

    // Export file dialog, for the format chosen in the export popup
    SDL_ShowSaveFileDialog(
        GUI::onFileExport,          // callback
        this,                       // userdata
        parent,                     // parent window
        &_exportSettings.fileFilter(),
        1,
        defaultName.c_str()         // default location
    );
}


void SDLCALL GUI::onFileOpen(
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
    pGUI->_dialogOpenPath = std::filesystem::u8path(filelist[0]);
    pGUI->wakeUp();
}


void SDLCALL GUI::onFileSave(
    void* userdata,
    const char* const* filelist,
    int filter)
{
    GUI* pGUI = static_cast<GUI*>(userdata);

    if (!filelist || !filelist[0]) {
        std::scoped_lock lock(pGUI->_dialogMutex);
        pGUI->_dialogSaveCancelled = true;
        pGUI->wakeUp();
        return;
    }

    // SDL strings are UTF-8
    std::filesystem::path filepath = std::filesystem::u8path(filelist[0]);

    if (filepath.extension().empty()) {
        // Append the default extension for the selected filter.
        if (filter >= 0 && filter < (int)SDL_arraysize(saveFilters)) {
            filepath += "." + std::string(saveFilters[filter].pattern);
        }
    }

    std::scoped_lock lock(pGUI->_dialogMutex);
    pGUI->_dialogSavePath = filepath;
    pGUI->wakeUp();
}


void SDLCALL GUI::onFileExport(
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
    pGUI->_dialogExportPath = std::filesystem::u8path(filelist[0]);
    pGUI->wakeUp();
}


void GUI::eventBeforeFrame()
{
    std::filesystem::path savePath;
    std::filesystem::path exportPath;
    std::filesystem::path journalFolder;
    bool saveCancelled = false;

    {
        std::scoped_lock lock(_dialogMutex);

        if (!_dialogOpenPath.empty()) {
            _pendingOpenPath.swap(_dialogOpenPath);
            _dialogOpenPath.clear();
            _openedPath = _pendingOpenPath;
        }

        savePath.swap(_dialogSavePath);
        exportPath.swap(_dialogExportPath);
        journalFolder.swap(_dialogJournalFolder);
        saveCancelled = std::exchange(_dialogSaveCancelled, false);

        if (!_dialogLibraryFolder.empty()) {
            _library.setFolder(std::exchange(_dialogLibraryFolder, {}));
        }

        if (!_dialogBatchFolder.empty()) {
            _batchFolder = std::exchange(_dialogBatchFolder, {});
        }
    }

    if (!journalFolder.empty()) {
        if (io::GameJournal::isJournalDirectory(journalFolder)) {
            _library.setJournalFolder(journalFolder);
        }
        else {
            setErrorMessage(tr("There is no journal of Elite Dangerous in this folder: ") + journalFolder.u8string());
        }
    }

    _library.update();

    std::optional<SaveResult> saveResult;

    {
        std::scoped_lock lock(_saveMutex);
        saveResult.swap(_saveResult);
    }

    if (saveResult) {
        _saving = false;

        if (saveResult->documentIndex == _documentIndex) {
            if (saveResult->success) {
                const bool sameFile = _documentPath == saveResult->filepath;

                _autoSaveFailed = false;
                _savedSettings = saveResult->settings;
                _documentPath = saveResult->filepath;

                _library.fileChanged(_documentPath);

                const Capture* capture = _library.find(_documentPath);

                if (sameFile && capture) {
                    _thumbnails->settingsSaved(_documentPath, capture->modifyTime);
                }
            }
            else if (saveResult->filepath == _documentPath) {
                _autoSaveFailed = true;
            }
        }

        if (saveResult->success) {
            _recentFiles.add(saveResult->filepath);
        }

        saveCancelled |= !saveResult->success;
    }

    if (_documentPath == _openedPath && !_openedPath.empty() && !_documentLoading) {
        if (_documentLoaded) {
            _recentFiles.add(_openedPath);
        }

        _openedPath.clear();
    }

    // Never close the document on a failed or cancelled save.
    if (saveCancelled && _closeConfirmation == CloseConfirmation::Saving) {
        cancelClose();
    }

    if (!savePath.empty()) {
        saveDocument(savePath);
    }

    autoSaveDocument();

    if (!exportPath.empty()) {
        setShowOriginal(false);
        _pendingExportPath = exportPath;

        // The overlay is drawn in the exported image.
        _showMaskOverlay = false;
        applyMasks();
    }

    // Exports the last changes too: wait for them to be rendered.
    if (!_pendingExportPath.empty() && documentReady() && !_imageProcessingRenderer->needsRender()) {
        exportDocument(_pendingExportPath);
        _pendingExportPath.clear();
    }

    if ((_quitRequested || !_pendingOpenPath.empty()) && confirmClose() && (!_quitRequested || confirmStopBatchExport())) {
        if (_quitRequested) {
            GUIBase::quit();
        }
        else if (openDocument(_pendingOpenPath)) {
            _pendingOpenPath.clear();
            _closeConfirmation = CloseConfirmation::None;
        }
    }

    updateRecovery();
}


void GUI::autoSaveDocument()
{
    if (!isAutoSaving() || !hasUnsavedChanges()) {
        return;
    }

    const Uint64 now = SDL_GetTicks();

    if (_settings != _autoSaveSettings) {
        _autoSaveSettings = _settings;
        _autoSaveTime = now + AutoSaveDelay;
    }

    // Not in the middle of a drag.
    if (now >= _autoSaveTime && !ImGui::IsAnyItemActive()) {
        saveDocument(_documentPath);
    }
}


bool GUI::confirmClose()
{
    // Wait for a running save or export: it needs the document.
    if (_saving || !_pendingExportPath.empty()) {
        return false;
    }

    if (!hasUnsavedChanges() || _closeConfirmation == CloseConfirmation::Discard) {
        return true;
    }

    if (_closeConfirmation == CloseConfirmation::None && isAutoSaving()) {
        _closeConfirmation = CloseConfirmation::Saving;
        saveDocument(_documentPath);
    }
    else if (_closeConfirmation == CloseConfirmation::None) {
        _closeConfirmation = CloseConfirmation::Asking;

        // The request may come from the taskbar, or from a file dropped from
        // another window.
        showWindow();
    }

    return false;
}


void GUI::cancelClose()
{
    _closeConfirmation = CloseConfirmation::None;
    _quitRequested = false;
    _pendingOpenPath.clear();
    _openedPath.clear();
}


void GUI::unsavedChangesPopup()
{
    const char* title = trLabel("Unsaved Changes");

    if (_closeConfirmation == CloseConfirmation::Asking && !ImGui::IsPopupOpen(title)) {
        ImGui::OpenPopup(title);
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    if (ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text(tr("Save the changes made to %s?"), _documentPath.filename().u8string().c_str());
        ImGui::TextUnformatted(tr("Its settings will be lost otherwise."));
        ImGui::Spacing();

        if (primaryButton(trLabel("Save"))) {
            _closeConfirmation = CloseConfirmation::Saving;
            requestSaveFile();
        }

        ImGui::SetItemDefaultFocus();
        ImGui::SameLine();

        if (ImGui::Button(trLabel("Don't Save"))) {
            _closeConfirmation = CloseConfirmation::Discard;
        }

        ImGui::SameLine();

        if (ImGui::Button(trLabel("Cancel")) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            cancelClose();
        }

        if (_closeConfirmation != CloseConfirmation::Asking) {
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}


void GUI::recoveryPopup()
{
    const char* title = trLabel("Unsaved Settings Found");

    // After the other dialogs, such as the error of an image which could not be
    // opened. The windows created by the first frames would close the popup.
    if (_recoveryState == RecoveryState::Asking && ImGui::GetFrameCount() > 2 && !_hasErrorMessage &&
        !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
        ImGui::OpenPopup(title);
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    if (ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const std::filesystem::path& filepath = _recovery.interrupted()->filepath;

        ImGui::TextUnformatted(tr("The application did not close normally last time."));
        ImGui::Text(tr("Recover the unsaved settings of %s?"), filepath.filename().u8string().c_str());
        ImGui::Spacing();

        if (primaryButton(trLabel("Recover"))) {
            _recoveryState = RecoveryState::Opening;
            _pendingOpenPath = filepath;
        }

        ImGui::SetItemDefaultFocus();
        ImGui::SameLine();

        if (ImGui::Button(trLabel("Don't Recover"))) {
            _recoveryState = RecoveryState::None;
        }

        if (_recoveryState != RecoveryState::Asking) {
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}


void GUI::updateRecovery()
{
    // The image could not be loaded: it may have been moved, or be on a drive
    // which is not connected.
    if (_recoveryState == RecoveryState::Opening && _pendingOpenPath.empty() && !_documentLoading && !_documentLoaded) {
        _recoveryState = RecoveryState::Asking;
    }

    // The settings found at startup are left where they are until then.
    if (_recoveryState != RecoveryState::None) {
        return;
    }

    if (hasUnsavedChanges() && _closeConfirmation != CloseConfirmation::Discard) {
        _recovery.keep(_documentPath, _settings);
    }
    else {
        _recovery.clear();
    }
}


void GUI::exportPopup()
{
    if (_openExportPopup) {
        _openExportPopup = false;

        // The JPEG format, chosen by default, has no transparency.
        if (_settings.cutout.transparent() && _exportSettings.format == ExportSettings::JPEG) {
            _exportSettings.format = ExportSettings::PNG;
        }

        ImGui::OpenPopup("Export");
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    if (ImGui::BeginPopupModal(trLabel("Export"), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::PushItemWidth(ImGui::GetFontSize() * 12.0f);

        exportNamingCombo();

        const bool transparent = _settings.cutout.transparent();

        _exportSettings.controls(transparent);

        ImGui::PopItemWidth();

        const ImageViewer::CropGeometry crop = _imageViewer.cropGeometry();

        uint32_t width  = crop.outputWidth();
        uint32_t height = crop.outputHeight();
        io::fitLongEdge(width, height, _exportSettings.outputLongEdge());

        // The size of the subject is only known once exported.
        if (transparent && _exportSettings.options.trim && !_exportSettings.hdr()) {
            ImGui::TextDisabled(tr("At most %u \xc3\x97 %u pixels"), width, height);
        }
        else {
            ImGui::TextDisabled(tr("%u \xc3\x97 %u pixels"), width, height);
        }

        ImGui::Separator();

        if (primaryButton(trLabel("Export..."))) {
            requestExportFile();
            ImGui::CloseCurrentPopup();
        }

        ImGui::SameLine();

        if (ImGui::Button(trLabel("Cancel")) || ImGui::Shortcut(ImGuiKey_Escape)) {
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}


bool GUI::isBusy() const
{
    // Loading or exporting, or an image still to render, such as after an
    // export.
    return _backgroundTasks > 0
        || _library.isBusy()
        || _thumbnails->isBusy()
        || _batchExporter->isRunning()
        || (_documentLoaded && _imageProcessingRenderer->needsRender());
}


void GUI::errorPopup()
{
    // The windows created by the first frames would close the popup, for a
    // file opened with the application.
    if (ImGui::GetFrameCount() > 2 && _hasErrorMessage.exchange(false)) {
        ImGui::OpenPopup("Error");
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    if (ImGui::BeginPopupModal(trLabel("Error"), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        {
            std::scoped_lock lock(_errorMutex);
            ImGui::TextUnformatted(_errorMessage.c_str());
        }

        ImGui::Spacing();

        if (primaryButton(trLabel("OK")) ||
            ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
            ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
            ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)) {
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}


void GUI::authorCredit()
{
    const ImGuiStyle& style = ImGui::GetStyle();
    const float portraitSize = std::round(6.0f * ImGui::GetFontSize());
    const float nameFontSize = 1.25f * style.FontSizeBase;

    const ImVec2 position = ImGui::GetCursorPos();

    authorPortrait().draw(portraitSize);
    ImGui::SameLine(0.0f, ImGui::GetFontSize());

    // Next to the middle of the portrait
    const float textHeight = ImGui::GetTextLineHeightWithSpacing() + 1.25f * ImGui::GetTextLineHeight();
    ImGui::SetCursorPosY(position.y + std::floor(0.5f * (portraitSize - textHeight)));

    ImGui::BeginGroup();
    ImGui::TextDisabled("%s", tr("Created by"));
    ImGui::PushFont(nullptr, nameFontSize);
    ImGui::TextUnformatted("CMDR Siegfried-Origin");
    ImGui::PopFont();
    ImGui::EndGroup();

    // Below the portrait, which is higher than the text.
    ImGui::SetCursorPos(ImVec2(position.x, position.y + portraitSize));
    ImGui::Dummy(ImVec2(0.0f, 0.0f));
}


void GUI::aboutPopup()
{
    if (_openAboutPopup) {
        _openAboutPopup = false;
        ImGui::OpenPopup(trLabel("About"));
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    if (ImGui::BeginPopupModal(trLabel("About"), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const float iconSize = std::round(3.5f * ImGui::GetFontSize());

        drawAppIcon(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(), iconSize);
        ImGui::Dummy(ImVec2(iconSize, iconSize));
        ImGui::SameLine(0.0f, ImGui::GetFontSize());

        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(device().physicalDevice(), &properties);

        ImGui::BeginGroup();
        ImGui::PushFont(nullptr, 1.5f * ImGui::GetStyle().FontSizeBase);
        ImGui::TextUnformatted(APP_NAME_STR);
        ImGui::PopFont();
        ImGui::Text(tr("Version %s"), APP_VERSION_STR);
        ImGui::TextDisabled("%s", properties.deviceName);
        ImGui::EndGroup();

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        authorCredit();

        ImGui::Spacing();

        if (primaryButton(trLabel("Close")) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }
}


void GUI::setErrorMessage(const std::string& message)
{
    std::scoped_lock lock(_errorMutex);
    _errorMessage = message;
    _hasErrorMessage = true;
}


void GUI::waitForQueue(Queue queue)
{
    // Poll the fence without holding the queue mutex while waiting: the render
    // loop needs the one of the graphics queue to submit the frame that signals
    // its fence. Blocking here with the mutex held would deadlock.
    for (;;) {
        VkResult status = VK_SUCCESS;

        {
            std::scoped_lock lock(queueMutex(queue));
            status = vkWaitForFences(device().device(), 1, &_fences[queue], VK_TRUE, 0);
        }

        if (status != VK_TIMEOUT) {
            VK_THROW_IF_FAILED(status);
            return;
        }

        std::this_thread::yield();
    }
}


bool GUI::openDocument(const std::filesystem::path& filepath)
{
    // A load or an export holds the document: let the caller retry later
    // rather than blocking the UI.
    if (_documentLoading) {
        return false;
    }

    std::unique_lock lockDocument(_documentMutex, std::try_to_lock);

    if (!lockDocument.owns_lock()) {
        return false;
    }

    if (_pDocument) {
        _documentLoaded = false;

        waitForQueue(Queue::Transfer);
        waitForQueue(Queue::Graphics);

        delete _pDocument;
        _pDocument = nullptr;

        delete _processedImageLDR;
        _processedImageLDR = nullptr;

        delete _processedImageHDR;
        _processedImageHDR = nullptr;

        delete _processedImageDisplay;
        _processedImageDisplay = nullptr;

        ImGui_ImplVulkan_RemoveTexture(_imageDescriptorSet);
        _imageDescriptorSet = VK_NULL_HANDLE;

        ImGui_ImplVulkan_RemoveTexture(_displayDescriptorSet);
        _displayDescriptorSet = VK_NULL_HANDLE;
    }

    ++_documentIndex;
    _documentPath = filepath;
    _autoSaveFailed = false;

    _library.setFolder(filepath.parent_path());

    // The loader takes the document lock itself: until it does, this flag
    // keeps any other open request away.
    _documentLoading = true;
    lockDocument.unlock();

    ++_backgroundTasks;

    try {
        std::thread([this, filepath]() {
            BackgroundTaskGuard guard{ _backgroundTasks };

            std::scoped_lock lock(_documentMutex);
            _documentLoaded = false;

            try {
            // The next frame will not use the image until loaded.
            waitForQueue(Queue::Graphics);

            _documentSettings = io::Image::load_settings(filepath);
            _documentCamera = io::Image::load_camera(filepath);

            _pDocument = new Document(
                device(),
                _commandBuffers[Queue::Transfer],
                _fences[Queue::Transfer],
                device().queue(Queue::Transfer),
                queueMutex(Queue::Transfer),
                filepath
            );

            _imageProcessingRenderer->setDocument(*_pDocument);

            _processedImageHDR = new GPU::Image(
                device(),
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, // TODO
                VK_FORMAT_R32G32B32A32_SFLOAT,
                _pDocument->imageRGB().width(),
                _pDocument->imageRGB().height()
            );

            _processedImageLDR = new GPU::Image(
                device(),
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, // TODO
                LDR_FORMAT,
                _pDocument->imageRGB().width(),
                _pDocument->imageRGB().height(),
                maxMipsForResolution(_pDocument->imageRGB().width(), _pDocument->imageRGB().height())
            );

            // The ImGui texture is created on the main thread, see
            // cmdProcessImage().
            _documentLoaded = true;
            }
            catch (const std::exception& e) {
                // Release any partially created resources so the next load
                // starts from a clean state.
                delete _processedImageLDR;
                _processedImageLDR = nullptr;

                delete _processedImageHDR;
                _processedImageHDR = nullptr;

                delete _pDocument;
                _pDocument = nullptr;

                setErrorMessage(tr("Failed to load image: ") + trPrefix(e.what()));
            }

            _documentLoading = false;
        }).detach();
    }
    catch (const std::exception& e) {
        _documentLoading = false;
        --_backgroundTasks;
        setErrorMessage(tr("Failed to start loading image: ") + trPrefix(e.what()));
    }

    return true;
}


void GUI::saveDocument(const std::filesystem::path& filepath)
{
    // One save at a time: they could write the same file.
    if (_saving || !documentReady()) {
        return;
    }

    const std::string ext = io::lowercaseExtension(filepath);

    if (ext != ".exr" && ext != ".tiff" && ext != ".tif") {
        setErrorMessage(tr("The image is saved with its settings in TIFF or EXR format.\nUse Export for the other formats."));

        if (_closeConfirmation == CloseConfirmation::Saving) {
            cancelClose();
        }

        return;
    }

    _saving = true;

    SaveResult save;
    save.documentIndex = _documentIndex;
    save.filepath = filepath;
    save.settings = _settings;

    ++_backgroundTasks;

    // An image without any edit is left without settings.
    const bool isEdited = _settings != _defaultSettings;

    std::thread([this, save, source = _documentPath, isEdited]() mutable {
        BackgroundTaskGuard guard{ _backgroundTasks };

        try {
            const std::string settings = serializeSettings(save.settings, SettingsScope::All);
            const bool isExr = io::lowercaseExtension(save.filepath) == ".exr";
            const bool sameFormat = isExr == (io::lowercaseExtension(source) == ".exr");

            // Only the settings change in the file. Its image is written again
            // for another format, or when the file was removed meanwhile.
            if (sameFormat && std::filesystem::exists(source)) {
                const std::string metadata = isEdited ? settings : std::string();

                if (save.filepath == source) {
                    io::Image::write_settings(source, metadata);
                }
                else {
                    io::replaceFile(save.filepath, [&](const std::filesystem::path& temporaryPath) {
                        io::Image::copy_with_settings(source, temporaryPath, metadata);
                    });
                }
            }
            else {
                std::vector<float> rgb;
                std::vector<float> z;
                uint32_t width = 0;
                uint32_t height = 0;
                std::string camera;

                {
                    std::scoped_lock lock(_documentMutex);

                    // The last frame may still be reading the image.
                    waitForQueue(Queue::Graphics);

                    rgb = downloadImage(_pDocument->imageRGB());
                    z = _pDocument->zbuffer();
                    width  = _pDocument->width();
                    height = _pDocument->height();
                    camera = _documentCamera;
                }

                io::replaceFile(save.filepath, [&](const std::filesystem::path& temporaryPath) {
                    if (isExr) {
                        io::Image::save_exr(temporaryPath, rgb, z, width, height, settings, camera);
                    }
                    else {
                        io::Image::save_tiff(temporaryPath, rgb, z, width, height, settings, camera);
                    }
                });
            }

            save.success = true;
        }
        catch (const std::exception& e) {
            setErrorMessage(
                tr("Failed to save image: ") + trPrefix(e.what()) + "\n" +
                tr("The settings are not lost. Save As writes them in a copy of the image, Save tries again.")
            );
        }

        std::scoped_lock lock(_saveMutex);
        _saveResult = std::move(save);
    }).detach();
}


std::vector<float> GUI::downloadImage(GPU::Image& image)
{
    std::vector<float> pixels((size_t)image.width() * image.height() * 4);

    std::scoped_lock lock(queueMutex(Queue::Transfer));

    GPU::Buffer transferBuffer(
        device(),
        pixels.size() * sizeof(float),
        VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        readbackMemoryProperties(device().physicalDevice())
    );

    VK_THROW_IF_FAILED(vkWaitForFences(device().device(), 1, &_fences[Queue::Transfer], VK_TRUE, UINT64_MAX));

    const VkCommandBufferBeginInfo beginInfo = {
        VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
        VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr
    };

    VK_THROW_IF_FAILED(vkBeginCommandBuffer(_commandBuffers[Queue::Transfer], &beginInfo));

    image.cmdBarrierTransition(
        _commandBuffers[Queue::Transfer],
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_ACCESS_TRANSFER_READ_BIT,
        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL
    );

    const VkBufferImageCopy copyRegion = {
        0, 0, 0,                                    // bufferOffset, bufferRowLength, bufferImageHeight
        { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },     // imageSubresource
        { 0, 0, 0 },                                // imageOffset
        { image.width(), image.height(), 1 }        // imageExtent
    };

    vkCmdCopyImageToBuffer(
        _commandBuffers[Queue::Transfer],
        image.image(),
        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        transferBuffer.buffer(),
        1, &copyRegion
    );

    VK_THROW_IF_FAILED(vkEndCommandBuffer(_commandBuffers[Queue::Transfer]));

    const VkSubmitInfo submitInfo = {
        VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr,
        0, nullptr, nullptr,                        // waitSemaphoreCount, pWaitSemaphores, pWaitDstStageMask
        1, &_commandBuffers[Queue::Transfer],       // commandBufferCount, pCommandBuffers
        0, nullptr                                  // signalSemaphoreCount, pSignalSemaphores
    };

    // Reset last: the fence must stay signaled when something fails above,
    // everything waits for it.
    VK_THROW_IF_FAILED(vkResetFences(device().device(), 1, &_fences[Queue::Transfer]));
    VK_THROW_IF_FAILED(vkQueueSubmit(device().queue(Queue::Transfer), 1, &submitInfo, _fences[Queue::Transfer]));
    VK_THROW_IF_FAILED(vkWaitForFences(device().device(), 1, &_fences[Queue::Transfer], VK_TRUE, UINT64_MAX));

    transferBuffer.bind();
    std::memcpy(pixels.data(), transferBuffer.mappedMemory(), pixels.size() * sizeof(float));

    return pixels;
}


void GUI::exportDocument(const std::filesystem::path& filepath)
{
    const std::filesystem::path exportPath = _exportSettings.withExtension(filepath);

    if (_exportSettings.hdr()) {
        exportHDR(exportPath);
    }
    else {
        exportLDR(exportPath);
    }
}


void GUI::exportLDR(const std::filesystem::path& filepath)
{
    const ImageViewer::CropGeometry crop = _imageViewer.cropGeometry();
    const ExportSettings settings = _exportSettings;
    const io::ImageMetadata metadata = captureMetadata(documentCapture());

    ++_backgroundTasks;

    std::thread([this, filepath, crop, settings, metadata]() {
        BackgroundTaskGuard guard{ _backgroundTasks };

        std::unique_lock lockDocument(_documentMutex);

        if (!_documentLoaded || !_processedImageLDR) {
            return;
        }

        try {
            waitForQueue(Queue::Graphics);

            // Transfer image to CPU
            std::vector<uint16_t> imageData((size_t)_processedImageLDR->width() * _processedImageLDR->height() * 4);

            {
                std::scoped_lock lock(queueMutex(Queue::Transfer));

                VK_THROW_IF_FAILED(vkWaitForFences(device().device(), 1, &_fences[Queue::Transfer], VK_TRUE, UINT64_MAX));

                _processedImageLDR->resetImageAccess();

                GPU::Buffer transferBuffer(
                    device(),
                    imageData.size() * sizeof(uint16_t),
                    VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                    readbackMemoryProperties(device().physicalDevice())
                );

                const VkCommandBufferBeginInfo beginInfo = {
                    VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                    VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr
                };

                VK_THROW_IF_FAILED(vkBeginCommandBuffer(_commandBuffers[Queue::Transfer], &beginInfo));

                const VkBufferImageCopy copyRegion = {
                    0, 0, 0,                                                            // bufferOffset, bufferRowLength, bufferImageHeight
                    { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },                             // imageSubresource
                    { 0, 0, 0 },                                                        // imageOffset
                    { _processedImageLDR->width(), _processedImageLDR->height(), 1 }    // imageExtent
                };

                _processedImageLDR->cmdBarrierTransition(
                    _commandBuffers[Queue::Transfer],
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_ACCESS_TRANSFER_READ_BIT,
                    VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL
                );

                vkCmdCopyImageToBuffer(
                    _commandBuffers[Queue::Transfer],
                    _processedImageLDR->image(),
                    VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                    transferBuffer.buffer(),
                    1, &copyRegion
                );

                VK_THROW_IF_FAILED(vkEndCommandBuffer(_commandBuffers[Queue::Transfer]));

                const VkSubmitInfo submitInfo = {
                    VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr,
                    0, nullptr, nullptr,                                                // waitSemaphoreCount, pWaitSemaphores, pWaitDstStageMask
                    1, &_commandBuffers[Queue::Transfer],                               // commandBufferCount, pCommandBuffers
                    0, nullptr                                                          // signalSemaphoreCount, pSignalSemaphores
                };

                // Reset right before the submission: if anything failed before, the
                // fence is still signaled for the next wait on it.
                VK_THROW_IF_FAILED(vkResetFences(device().device(), 1, &_fences[Queue::Transfer]));
                VK_THROW_IF_FAILED(vkQueueSubmit(device().queue(Queue::Transfer), 1, &submitInfo, _fences[Queue::Transfer]));

                VK_THROW_IF_FAILED(vkWaitForFences(device().device(), 1, &_fences[Queue::Transfer], VK_TRUE, UINT64_MAX));

                transferBuffer.bind();
                std::memcpy(imageData.data(), transferBuffer.mappedMemory(), imageData.size() * sizeof(uint16_t));
            }

            RenderedImage image;
            image.width  = _processedImageLDR->width();
            image.height = _processedImageLDR->height();
            image.ldr    = std::move(imageData);

            // The copy left the image in a transfer layout: render it again.
            _imageProcessingRenderer->invalidate();

            // The document is not needed anymore: don't block the viewer while
            // writing the file.
            lockDocument.unlock();

            // Save image to disk
            writeExport(filepath, std::move(image), crop, settings, metadata);
        }
        catch (const std::exception& e) {
            setErrorMessage(tr("Failed to save image: ") + trPrefix(e.what()));
        }
    }).detach();
}


void GUI::exportHDR(const std::filesystem::path& filepath)
{
    const ImageViewer::CropGeometry crop = _imageViewer.cropGeometry();
    const ExportSettings settings = _exportSettings;
    const io::ImageMetadata metadata = captureMetadata(documentCapture());

    ++_backgroundTasks;

    std::thread([this, filepath, crop, settings, metadata]() {
        BackgroundTaskGuard guard{ _backgroundTasks };

        std::unique_lock lockDocument(_documentMutex);

        if (!_documentLoaded || !_processedImageHDR) {
            return;
        }

        try {
            waitForQueue(Queue::Graphics);

            // Transfer image to CPU, with the original depth buffer if any: one
            // buffer holds the RGBA image followed by the depth.
            const size_t nPixels = (size_t)_processedImageHDR->width() * _processedImageHDR->height();
            const bool hasZBuffer = _pDocument->hasZBuffer();

            std::vector<float> imageDataRGB(nPixels * 4);
            std::vector<float> imageDataZ  (hasZBuffer ? nPixels : 0);

            {
                std::scoped_lock lock(queueMutex(Queue::Transfer));

                VK_THROW_IF_FAILED(vkWaitForFences(device().device(), 1, &_fences[Queue::Transfer], VK_TRUE, UINT64_MAX));

                _processedImageHDR->resetImageAccess();

                GPU::Buffer transferBuffer(
                    device(),
                    (imageDataRGB.size() + imageDataZ.size()) * sizeof(float),
                    VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                    readbackMemoryProperties(device().physicalDevice())
                );

                const VkCommandBufferBeginInfo beginInfo = {
                    VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                    VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr
                };

                VK_THROW_IF_FAILED(vkBeginCommandBuffer(_commandBuffers[Queue::Transfer], &beginInfo));

                const VkBufferImageCopy copyRegion = {
                    0, 0, 0,                                                            // bufferOffset, bufferRowLength, bufferImageHeight
                    { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },                             // imageSubresource
                    { 0, 0, 0 },                                                        // imageOffset
                    { _processedImageHDR->width(), _processedImageHDR->height(), 1 }    // imageExtent
                };

                _processedImageHDR->cmdBarrierTransition(
                    _commandBuffers[Queue::Transfer],
                    VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_ACCESS_TRANSFER_READ_BIT,
                    VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL
                );

                vkCmdCopyImageToBuffer(
                    _commandBuffers[Queue::Transfer],
                    _processedImageHDR->image(),
                    VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                    transferBuffer.buffer(),
                    1, &copyRegion
                );

                if (hasZBuffer) {
                    GPU::Image& imageZ = _pDocument->imageZ();

                    const VkBufferImageCopy copyRegionZ = {
                        imageDataRGB.size() * sizeof(float), 0, 0,                      // bufferOffset, bufferRowLength, bufferImageHeight
                        { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },                         // imageSubresource
                        { 0, 0, 0 },                                                    // imageOffset
                        { imageZ.width(), imageZ.height(), 1 }                          // imageExtent
                    };

                    imageZ.cmdBarrierTransition(
                        _commandBuffers[Queue::Transfer],
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_ACCESS_TRANSFER_READ_BIT,
                        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL
                    );

                    vkCmdCopyImageToBuffer(
                        _commandBuffers[Queue::Transfer],
                        imageZ.image(),
                        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        transferBuffer.buffer(),
                        1, &copyRegionZ
                    );
                }

                VK_THROW_IF_FAILED(vkEndCommandBuffer(_commandBuffers[Queue::Transfer]));

                const VkSubmitInfo submitInfo = {
                    VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr,
                    0, nullptr, nullptr,                                                // waitSemaphoreCount, pWaitSemaphores, pWaitDstStageMask
                    1, &_commandBuffers[Queue::Transfer],                               // commandBufferCount, pCommandBuffers
                    0, nullptr                                                          // signalSemaphoreCount, pSignalSemaphores
                };

                // Reset right before the submission: if anything failed before, the
                // fence is still signaled for the next wait on it.
                VK_THROW_IF_FAILED(vkResetFences(device().device(), 1, &_fences[Queue::Transfer]));
                VK_THROW_IF_FAILED(vkQueueSubmit(device().queue(Queue::Transfer), 1, &submitInfo, _fences[Queue::Transfer]));

                VK_THROW_IF_FAILED(vkWaitForFences(device().device(), 1, &_fences[Queue::Transfer], VK_TRUE, UINT64_MAX));

                transferBuffer.bind();
                const uint8_t* mappedData = static_cast<const uint8_t*>(transferBuffer.mappedMemory());
                std::memcpy(imageDataRGB.data(), mappedData, imageDataRGB.size() * sizeof(float));
                if (hasZBuffer) {
                    std::memcpy(imageDataZ.data(), mappedData + imageDataRGB.size() * sizeof(float), imageDataZ.size() * sizeof(float));
                }
            }

            RenderedImage image;
            image.width  = _processedImageHDR->width();
            image.height = _processedImageHDR->height();
            image.hdr    = std::move(imageDataRGB);
            image.z      = std::move(imageDataZ);

            // The copy left the image in a transfer layout: render it again.
            _imageProcessingRenderer->invalidate();

            // The document is not needed anymore: don't block the viewer while
            // writing the file.
            lockDocument.unlock();

            // Save image to disk
            writeExport(filepath, std::move(image), crop, settings, metadata);
        }
        catch (const std::exception& e) {
            setErrorMessage(tr("Failed to save image: ") + trPrefix(e.what()));
        }
    }).detach();
}
