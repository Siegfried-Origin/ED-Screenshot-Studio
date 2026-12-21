#include <app/GUI.h>
#include <app/AppIcon.h>
#include <config.h>

#include <fonts/icons.h>
#include <fonts/IconsMaterialDesign.h>
#include <fonts/eurostile.h>
#include <fonts/eurocaps.h>

#include <io/Image.h>

#include <vkutils/util.h>

#include <imgui.h>
#include <imgui_internal.h>
#include <backends/imgui_impl_sdl3.h>
#include <backends/imgui_impl_vulkan.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <sstream>
#include <thread>


namespace {

// Decrements the background task counter when a task ends, whichever way.
struct BackgroundTaskGuard
{
    std::atomic<int>& count;

    ~BackgroundTaskGuard() { --count; }
};


// Resamples (bilinear) an interleaved image through the crop / rotate
// geometry. width and height are updated to the output size.
std::vector<float> applyCrop(
    const std::vector<float>& src,
    unsigned int& width,
    unsigned int& height,
    unsigned int channels,
    const ImageViewer::CropGeometry& crop)
{
    if (crop.isIdentity() ||
        crop.imageWidth != (float)width ||
        crop.imageHeight != (float)height) {
        return src;
    }

    const unsigned int outWidth  = crop.outputWidth();
    const unsigned int outHeight = crop.outputHeight();

    std::vector<float> dst((size_t)outWidth * outHeight * channels);

    auto fetch = [&](int x, int y, unsigned int c) {
        x = std::clamp(x, 0, (int)width - 1);
        y = std::clamp(y, 0, (int)height - 1);
        return src[((size_t)y * width + x) * channels + c];
    };

    for (unsigned int y = 0; y < outHeight; ++y) {
        for (unsigned int x = 0; x < outWidth; ++x) {
            const ImVec2 p = crop.outputToImage(x, y);

            const float fx = p.x - 0.5f;
            const float fy = p.y - 0.5f;
            const int x0 = (int)std::floor(fx);
            const int y0 = (int)std::floor(fy);
            const float tx = fx - (float)x0;
            const float ty = fy - (float)y0;

            for (unsigned int c = 0; c < channels; ++c) {
                const float top    = fetch(x0, y0,     c) * (1.0f - tx) + fetch(x0 + 1, y0,     c) * tx;
                const float bottom = fetch(x0, y0 + 1, c) * (1.0f - tx) + fetch(x0 + 1, y0 + 1, c) * tx;

                dst[((size_t)y * outWidth + x) * channels + c] = top * (1.0f - ty) + bottom * ty;
            }
        }
    }

    width  = outWidth;
    height = outHeight;

    return dst;
}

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
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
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
            ImGui::SetTooltip("%s (%s)", tooltip, shortcut);
        }
        else {
            ImGui::SetTooltip("%s", tooltip);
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


// Background of an adjustment slider, from its color at -100 to its color at
// +100, as the white balance sliders of Lightroom.
struct SliderGradient
{
    ImVec4 left;
    ImVec4 right;
};

// Blue (cold) to yellow (warm), green to magenta.
constexpr SliderGradient TEMPERATURE_GRADIENT   = { ImVec4(0.20f, 0.40f, 0.75f, 1.0f), ImVec4(0.78f, 0.64f, 0.18f, 1.0f) };
constexpr SliderGradient TINT_GRADIENT          = { ImVec4(0.24f, 0.58f, 0.26f, 1.0f), ImVec4(0.66f, 0.26f, 0.62f, 1.0f) };


// Slider of a Lightroom style adjustment: the value, in [-1, 1], is shown and
// edited from -100 to +100, optionally over a color gradient.
bool adjustmentSlider(const char* label, float* value, const SliderGradient* gradient = nullptr)
{
    if (gradient) {
        // The gradient is drawn under the slider, whose frame is made
        // transparent; hover and drag still lighten it. GetColorU32() applies
        // the style alpha, so the gradient fades when the slider is disabled.
        const ImVec2 min = ImGui::GetCursorScreenPos();
        const ImVec2 max(min.x + ImGui::CalcItemWidth(), min.y + ImGui::GetFrameHeight());

        ImDrawList* drawList = ImGui::GetWindowDrawList();

        const int vtxBegin = drawList->VtxBuffer.Size;
        drawList->AddRectFilled(min, max, IM_COL32_WHITE, ImGui::GetStyle().FrameRounding);
        const int vtxEnd = drawList->VtxBuffer.Size;

        ImGui::ShadeVertsLinearColorGradientKeepAlpha(
            drawList, vtxBegin, vtxEnd,
            min, ImVec2(max.x, min.y),
            ImGui::GetColorU32(gradient->left),
            ImGui::GetColorU32(gradient->right)
        );

        ImGui::PushStyleColor(ImGuiCol_FrameBg,         IM_COL32(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered,  IM_COL32(255, 255, 255, 30));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive,   IM_COL32(255, 255, 255, 50));
    }

    float percent = *value * 100.0f;
    const bool changed = ImGui::SliderFloat(label, &percent, -100.0f, 100.0f, "%.0f");

    if (gradient) {
        ImGui::PopStyleColor(3);
    }

    if (changed) {
        *value = percent / 100.0f;
    }

    return changed;
}

} // namespace



GUI::GUI()
    : GUIBase()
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

    // Eurocaps
    float eurocapsFontSize = style.FontScaleDpi * 26.f;

    _fontMainWindowEurocaps = io.Fonts->AddFontFromMemoryCompressedTTF(
        EUROCAPS_compressed_data,
        EUROCAPS_compressed_size,
        eurocapsFontSize
    );

    io.Fonts->AddFontFromMemoryCompressedTTF(
        Icons_compressed_data,
        Icons_compressed_size,
        iconFontSize,
        &cfgIcons
    );

    // Eurostile
    _fontMainWindowEurostile = io.Fonts->AddFontFromMemoryCompressedTTF(
        Eurostile_compressed_data,
        Eurostile_compressed_size,
        fontSize
    );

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

    // Not clean but we need to wait for the command buffer to finish before
    // destroying the image descriptor set while not having the handle for 
    // the command buffer fence.
    vkDeviceWaitIdle(device().device());
    ImGui_ImplVulkan_RemoveTexture(_imageDescriptorSet);

    if (_pDocument) {
        delete _pDocument;
        _pDocument = nullptr;
    }

    delete _imageProcessingRenderer;
    delete _histogram;
    delete  _processedImageHDR;
    delete  _processedImageLDR;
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

    ImGuiIO& io = ImGui::GetIO();

    beginMainWindow();
    menuBar();
    toolbar();
    shortcuts();

    // Host a dockspace inside the main window so the image viewer and any
    // future panels can be docked around each other.
    const ImGuiID dockSpaceId = ImGui::GetID("MainDockSpace");

    // On first launch (no saved ImGui settings) dock the viewer into the
    // main area of the dockspace and the controls panel to its left. This
    // must happen before DockSpace() which creates the node. A saved
    // dockspace that was never split (e.g. settings saved while the layout
    // was not built) gets the default layout too.
    if (!_dockLayoutInitialized) {
        _dockLayoutInitialized = true;

        const ImGuiDockNode* node = ImGui::DockBuilderGetNode(dockSpaceId);

        if (node == nullptr || !node->IsSplitNode()) {
            ImGui::DockBuilderRemoveNode(dockSpaceId);
            ImGui::DockBuilderAddNode(dockSpaceId, ImGuiDockNodeFlags_DockSpace);
            ImGui::DockBuilderSetNodeSize(dockSpaceId, ImGui::GetContentRegionAvail());

            // Split off a left column for the controls; the remainder holds
            // the viewer.
            ImGuiID viewerNode = dockSpaceId;
            const ImGuiID controlsNode = ImGui::DockBuilderSplitNode(
                viewerNode, ImGuiDir_Left, 0.25f, nullptr, &viewerNode);

            ImGui::DockBuilderDockWindow("Controls", controlsNode);
            ImGui::DockBuilderDockWindow("Viewer", viewerNode);
            ImGui::DockBuilderFinish(dockSpaceId);
        }

        dockHistogramPanel();
    }

    ImGui::DockSpace(dockSpaceId);

    histogramPanel();
    controlsPanel();

    if (hasImage) {
        imageViewer();
    }

    exportPopup();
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

        // Initialize the control values from the renderer's current parameters.
        _temperature = _imageProcessingRenderer->temperature();
        _tint        = _imageProcessingRenderer->tint();
        _exposure    = _imageProcessingRenderer->exposure();
        _contrast    = _imageProcessingRenderer->contrast();
        _highlights  = _imageProcessingRenderer->highlights();
        _shadows     = _imageProcessingRenderer->shadows();
        _whites      = _imageProcessingRenderer->whites();
        _blacks      = _imageProcessingRenderer->blacks();
        _texture     = _imageProcessingRenderer->texture();
        _clarity     = _imageProcessingRenderer->clarity();
        _vibrance    = _imageProcessingRenderer->vibrance();
        _saturation  = _imageProcessingRenderer->saturation();
        _gamma       = _imageProcessingRenderer->gamma();

        _toneMapping = (int)_imageProcessingRenderer->toneMapping();

        _bloomMix    = _imageProcessingRenderer->bloomMix();

        _hasZBuffer         = _pDocument->hasZBuffer();
        _depthOfFieldBlur   = _imageProcessingRenderer->depthOfFieldBlur();
        _depthOfFieldRange  = _imageProcessingRenderer->depthOfFieldRange();
        _apertureBlades     = _imageProcessingRenderer->apertureBladeCount() >= 3;
        _apertureRotation   = _imageProcessingRenderer->apertureRotation();
        _apertureCurvature  = _imageProcessingRenderer->apertureBladeCurvature();
        _depthOfFieldMode   = _imageProcessingRenderer->depthOfFieldLayered() ? 1 : 0;

        if (_apertureBlades) {
            _apertureBladeCount = _imageProcessingRenderer->apertureBladeCount();
        }

        // Focus on the center of the image until the user picks a point.
        setFocusPoint(ImVec2(0.5f * (float)_pDocument->width(), 0.5f * (float)_pDocument->height()));
    }

    // The processed image is still valid: nothing changed since last frame.
    if (!_imageProcessingRenderer->needsRender()) {
        return true;
    }

    // Reset access for processed images
    _processedImageHDR->resetImageAccess();
    _processedImageLDR->resetImageAccess();

    _imageProcessingRenderer->cmdRender(
        commandBuffer,
        *_processedImageHDR,
        *_processedImageLDR
    );

    // The viewer often shows the image reduced: without mipmaps, small bright
    // details such as stars would flicker while zooming or panning.
    _processedImageLDR->cmdGenerateMipmaps(commandBuffer);

    _processedImageLDR->cmdBarrierTransition(
        commandBuffer,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        VK_ACCESS_SHADER_READ_BIT,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
    );

    _histogramOutdated = true;

    return true;
}


void GUI::cmdComputeHistogram(VkCommandBuffer commandBuffer)
{
    // The commands of the previous frame are complete (GUIBase waits for
    // them before rendering a frame): fetch its histogram, if any.
    _histogram->collect();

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

        if (beginBarMenu("File")) {
            menuOpen = true;

            if (ImGui::MenuItem(ICON_MD_FOLDER_OPEN " Open...",   "Ctrl+O"))                              { requestOpenFile(); }
            if (ImGui::MenuItem(ICON_MD_SAVE        " Save",      "Ctrl+S",       nullptr, hasImage))     { requestSaveFile(); }
            if (ImGui::MenuItem(ICON_MD_SAVE_AS     " Save As...", "Ctrl+Shift+S", nullptr, hasImage))    { requestSaveAsFile(); }
            if (ImGui::MenuItem(ICON_MD_IOS_SHARE   " Export...", "Ctrl+E",       nullptr, hasImage))     { _openExportPopup = true; }
            ImGui::Separator();
            if (ImGui::MenuItem(ICON_MD_EXIT_TO_APP " Exit",      "Alt+F4"))                              { quit(); }
            ImGui::EndMenu();
        }

        if (beginBarMenu("Image")) {
            menuOpen = true;

            if (ImGui::MenuItem(ICON_MD_ROTATE_LEFT  " Rotate 90\xc2\xb0 Left",  "Ctrl+[", nullptr, hasImage))   { _imageViewer.rotate90(false); }
            if (ImGui::MenuItem(ICON_MD_ROTATE_RIGHT " Rotate 90\xc2\xb0 Right", "Ctrl+]", nullptr, hasImage))   { _imageViewer.rotate90(true); }
            ImGui::Separator();
            if (ImGui::MenuItem(ICON_MD_CROP_ROTATE  " Crop & Rotate", "R", _imageViewer.cropMode(), hasImage)) {
                _imageViewer.setCropMode(!_imageViewer.cropMode());
            }
            if (ImGui::MenuItem(ICON_MD_RESTART_ALT  " Reset Crop",    nullptr, false, hasImage))              { _imageViewer.resetCrop(); }
            ImGui::EndMenu();
        }

        if (beginBarMenu("View")) {
            menuOpen = true;

            if (ImGui::MenuItem(ICON_MD_ZOOM_IN    " Zoom In",       "Ctrl++", nullptr, hasImage))                 { _imageViewer.zoomIn(); }
            if (ImGui::MenuItem(ICON_MD_ZOOM_OUT   " Zoom Out",      "Ctrl+-", nullptr, hasImage))                 { _imageViewer.zoomOut(); }
            ImGui::Separator();
            if (ImGui::MenuItem(ICON_MD_FIT_SCREEN " Fit on Screen", "Ctrl+0", nullptr, hasImage))                 { _imageViewer.fitView(); }
            if (ImGui::MenuItem(ICON_MD_PHOTO_SIZE_SELECT_ACTUAL " Actual Pixels (100%)", "Ctrl+1", nullptr, hasImage)) { _imageViewer.actualPixels(); }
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
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(255, 0, 0, 125));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(255, 50, 50, 200));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(255, 0, 0, 255));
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
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(0, 0, 0, 0));

    ImGui::BeginChild(
        "Toolbar",
        ImVec2(0.0f, buttonSize + 2.0f * padding.y),
        ImGuiChildFlags_AlwaysUseWindowPadding,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse
    );

    if (toolbarButton(ICON_MD_FOLDER_OPEN, "Open...",    "Ctrl+O",       buttonSize))           { requestOpenFile(); }
    if (toolbarButton(ICON_MD_SAVE,        "Save",       "Ctrl+S",       buttonSize, hasImage)) { requestSaveFile(); }
    if (toolbarButton(ICON_MD_SAVE_AS,     "Save As...", "Ctrl+Shift+S", buttonSize, hasImage)) { requestSaveAsFile(); }
    if (toolbarButton(ICON_MD_IOS_SHARE,   "Export...",  "Ctrl+E",       buttonSize, hasImage)) { _openExportPopup = true; }

    toolbarSeparator();

    if (toolbarButton(ICON_MD_ROTATE_LEFT,  "Rotate 90\xc2\xb0 Left",  "Ctrl+[", buttonSize, hasImage))  { _imageViewer.rotate90(false); }
    if (toolbarButton(ICON_MD_ROTATE_RIGHT, "Rotate 90\xc2\xb0 Right", "Ctrl+]", buttonSize, hasImage))  { _imageViewer.rotate90(true); }
    if (toolbarButton(ICON_MD_CROP_ROTATE,  "Crop & Rotate",        "R",      buttonSize, hasImage, _imageViewer.cropMode())) {
        _imageViewer.setCropMode(!_imageViewer.cropMode());
    }

    toolbarSeparator();

    if (toolbarButton(ICON_MD_ZOOM_OUT,    "Zoom Out",      "Ctrl+-", buttonSize, hasImage))  { _imageViewer.zoomOut(); }
    if (toolbarButton(ICON_MD_ZOOM_IN,     "Zoom In",       "Ctrl++", buttonSize, hasImage))  { _imageViewer.zoomIn(); }
    if (toolbarButton(ICON_MD_FIT_SCREEN,  "Fit on Screen", "Ctrl+0", buttonSize, hasImage))  { _imageViewer.fitView(); }
    if (toolbarButton(ICON_MD_PHOTO_SIZE_SELECT_ACTUAL, "Actual Pixels (100%)", "Ctrl+1", buttonSize, hasImage)) {
        _imageViewer.actualPixels();
    }

    ImGui::PopFont();

    // Current zoom level, vertically centered with the buttons.
    if (hasImage) {
        ImGui::SetCursorPosY(padding.y + 0.5f * (buttonSize - ImGui::GetTextLineHeight()));
        ImGui::TextDisabled("%.0f%%", _imageViewer.viewZoom() * 100.0f);
    }

    ImGui::EndChild();

    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}


void GUI::shortcuts()
{
    if (!_documentLoaded) {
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

    // Single key shortcuts must not fire while typing in a text field.
    if (!ImGui::GetIO().WantTextInput) {
        if (ImGui::Shortcut(ImGuiKey_R, global)) {
            _imageViewer.setCropMode(!_imageViewer.cropMode());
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
    if (ImGui::Begin("Controls")) {
        // Nothing to adjust without an image. This also keeps the renderer
        // parameters untouched while a document is being loaded.
        ImGui::BeginDisabled(!_documentLoaded);

        ImGui::SeparatorText("Crop");

        _imageViewer.cropControls();

        // Same sections and order as the Basic panel of Lightroom.
        ImGui::SeparatorText("White Balance");

        if (adjustmentSlider("Temperature",     &_temperature,  &TEMPERATURE_GRADIENT)) { _imageProcessingRenderer->setTemperature(_temperature); }
        if (adjustmentSlider("Tint",            &_tint,         &TINT_GRADIENT))        { _imageProcessingRenderer->setTint(_tint); }

        ImGui::SeparatorText("Tone");

        if (ImGui::SliderFloat("Exposure",      &_exposure,     -8.0f, 8.0f, "%+.2f")) { _imageProcessingRenderer->setExposure(_exposure); }
        if (adjustmentSlider("Contrast",        &_contrast))    { _imageProcessingRenderer->setContrast(_contrast); }
        if (adjustmentSlider("Highlights",      &_highlights))  { _imageProcessingRenderer->setHighlights(_highlights); }
        if (adjustmentSlider("Shadows",         &_shadows))     { _imageProcessingRenderer->setShadows(_shadows); }
        if (adjustmentSlider("Whites",          &_whites))      { _imageProcessingRenderer->setWhites(_whites); }
        if (adjustmentSlider("Blacks",          &_blacks))      { _imageProcessingRenderer->setBlacks(_blacks); }

        ImGui::SeparatorText("Presence");

        if (adjustmentSlider("Texture",         &_texture))     { _imageProcessingRenderer->setTexture(_texture); }
        if (adjustmentSlider("Clarity",         &_clarity))     { _imageProcessingRenderer->setClarity(_clarity); }
        if (adjustmentSlider("Vibrance",        &_vibrance))    { _imageProcessingRenderer->setVibrance(_vibrance); }
        if (adjustmentSlider("Saturation",      &_saturation))  { _imageProcessingRenderer->setSaturation(_saturation); }

        ImGui::Separator();

        if (ImGui::SliderFloat("Gamma",         &_gamma,         0.1f, 4.0f))   { _imageProcessingRenderer->setGamma(_gamma); }

        if (ImGui::Combo("Tone Mapping", &_toneMapping, "None\0AgX\0AgX Punchy\0ACES Filmic\0")) {
            _imageProcessingRenderer->setToneMapping((ToneMapping)_toneMapping);
        }

        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
            ImGui::SetTooltip(
                "Brings the highlights back into the range of the display\n"
                "None: bright colors are clipped\n"
                "AgX: soft contrast, bright colors fade smoothly to white\n"
                "AgX Punchy: AgX with more contrast and saturation\n"
                "ACES Filmic: strong contrast, deep blacks\n"
                "Not applied to the OpenEXR and 32 bits TIFF files, which stay HDR"
            );
        }

        ImGui::SeparatorText("Effects");

        if (ImGui::SliderFloat("Bloom Factor", &_bloomMix,      0.0f, 0.2f))    { _imageProcessingRenderer->setBloomMix(_bloomMix); }

        ImGui::SeparatorText("Depth of Field");

        if (_documentLoaded && !_hasZBuffer) {
            ImGui::TextDisabled("No depth layer in this image");
        }

        // The depth of field is computed from the ZBuffer saved by recent
        // versions of ED Screenshot.
        ImGui::BeginDisabled(!_hasZBuffer);

        const bool picking = _imageViewer.focusPickMode();

        if (picking) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        }

        if (ImGui::Button(ICON_MD_CENTER_FOCUS_STRONG " Pick Focus Point")) {
            _imageViewer.setFocusPickMode(!picking);
        }

        if (picking) {
            ImGui::PopStyleColor();
        }

        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
            ImGui::SetTooltip("Click or drag on the image to choose what is in focus (F)");
        }

        if (ImGui::SliderFloat("Blur",          &_depthOfFieldBlur,  0.0f, 1.0f))   { _imageProcessingRenderer->setDepthOfFieldBlur(_depthOfFieldBlur); }
        if (ImGui::SliderFloat("Focus Range",   &_depthOfFieldRange, 0.0f, 0.95f))  { _imageProcessingRenderer->setDepthOfFieldRange(_depthOfFieldRange); }

        // Aperture shape: a polygon with one side per diaphragm blade, as
        // with a real lens, or a disc.
        if (ImGui::Checkbox("Aperture Blades", &_apertureBlades)) {
            _imageProcessingRenderer->setApertureBladeCount(_apertureBlades ? _apertureBladeCount : 0);
        }

        ImGui::BeginDisabled(!_apertureBlades);

        if (ImGui::SliderInt("Blades",          &_apertureBladeCount, 3, 16))       { _imageProcessingRenderer->setApertureBladeCount(_apertureBladeCount); }
        if (ImGui::SliderFloat("Blade Rotation", &_apertureRotation, 0.0f, 180.0f, "%.0f deg")) { _imageProcessingRenderer->setApertureRotation(_apertureRotation); }
        if (ImGui::SliderFloat("Blade Curvature", &_apertureCurvature, 0.0f, 1.0f))  { _imageProcessingRenderer->setApertureBladeCurvature(_apertureCurvature); }

        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("Rounds the blades: 0 for straight edges, 1 for a circular aperture");
        }

        ImGui::EndDisabled();

        if (ImGui::Combo("Rendering", &_depthOfFieldMode, "Hybrid\0Layered\0")) {
            _imageProcessingRenderer->setDepthOfFieldLayered(_depthOfFieldMode == 1);
        }

        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
            ImGui::SetTooltip(
                "Hybrid: fast, bright highlights scattered with the aperture shape\n"
                "Layered: depth layers composited from back to front, better occlusions, slower"
            );
        }

        ImGui::EndDisabled();

        ImGui::EndDisabled();
    }

    ImGui::End();
}


void GUI::histogramPanel()
{
    if (ImGui::Begin("Histogram")) {
        if (!_documentLoaded) {
            _histogramView.draw(HistogramData());
        }
        else {
            // The zones of the histogram drive the tone adjustments, as in
            // Lightroom. The values are the ones of the controls panel.
            HistogramView::ToneControls tones;

            tones[HistogramView::Blacks]     = { &_blacks };
            tones[HistogramView::Shadows]    = { &_shadows };
            tones[HistogramView::Highlights] = { &_highlights };
            tones[HistogramView::Whites]     = { &_whites };

            // Exposure in stops, 4 stops over the whole width.
            tones[HistogramView::Exposure]   = { &_exposure, -8.0f, 8.0f, 0.0f, 4.0f, 1.0f, "%+.2f" };

            switch (_histogramView.draw(_histogram->data(), &tones)) {
                case HistogramView::Blacks:     _imageProcessingRenderer->setBlacks(_blacks);         break;
                case HistogramView::Shadows:    _imageProcessingRenderer->setShadows(_shadows);       break;
                case HistogramView::Exposure:   _imageProcessingRenderer->setExposure(_exposure);     break;
                case HistogramView::Highlights: _imageProcessingRenderer->setHighlights(_highlights); break;
                case HistogramView::Whites:     _imageProcessingRenderer->setWhites(_whites);         break;
                default:                        break;
            }
        }
    }

    ImGui::End();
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
    const ImGuiID histogramNode = ImGui::DockBuilderSplitNode(
        parentNode, ImGuiDir_Up, 0.25f, nullptr, nullptr);

    ImGui::DockBuilderDockWindow("Histogram", histogramNode);
    ImGui::DockBuilderFinish(parentNode);
}


void GUI::imageViewer()
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    const bool open = ImGui::Begin("Viewer");
    ImGui::PopStyleVar();

    if (open) {
        _imageViewer.draw(
            (ImTextureID)_imageDescriptorSet,
            (float)_pDocument->imageRGB().width(),
            (float)_pDocument->imageRGB().height()
        );

        ImVec2 focusPoint;

        if (_imageViewer.takeFocusPick(focusPoint)) {
            setFocusPoint(focusPoint);
        }
    }

    ImGui::End();
}


void GUI::setFocusPoint(const ImVec2& imagePoint)
{
    _imageViewer.setFocusPoint(imagePoint);
    _imageProcessingRenderer->setFocusDepth(_pDocument->focusDepthAt(imagePoint.x, imagePoint.y));
}


void GUI::eventFileDropped(const std::filesystem::path& filepath)
{
    const std::string ext = io::lowercaseExtension(filepath);

    if (ext == ".tiff" || ext == ".tif" || ext == ".exr") {
        // Opened before the next frame, see eventBeforeFrame()
        _pendingOpenPath = filepath;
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
    if (!_documentLoaded) {
        return;
    }

    if (!_hasSavedFilePath) {
        eventSaveAsFile(parent);
    }
    else {
        exportAs(_savedFilePath);
    }
}


void GUI::eventSaveAsFile(SDL_Window* parent)
{
    if (!_documentLoaded) {
        return;
    }

    // Save As file dialog
    SDL_ShowSaveFileDialog(
        GUI::onFileSave,            // callback
        this,                       // userdata
        parent,                     // parent window
        saveFilters,
        SDL_arraysize(saveFilters),
        nullptr                      // default location
    );
}


void GUI::eventExportFile(SDL_Window* parent)
{
    if (!_documentLoaded) {
        return;
    }

    // Export file dialog, for the format chosen in the export popup
    SDL_ShowSaveFileDialog(
        GUI::onFileExport,          // callback
        this,                       // userdata
        parent,                     // parent window
        &exportFilters[_exportFormat],
        1,
        nullptr                      // default location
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
    if (!userdata || !filelist || !filelist[0]) {
        return;
    }

    GUI* pGUI = static_cast<GUI*>(userdata);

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

    {
        std::scoped_lock lock(_dialogMutex);

        if (!_dialogOpenPath.empty()) {
            _pendingOpenPath.swap(_dialogOpenPath);
            _dialogOpenPath.clear();
        }

        savePath.swap(_dialogSavePath);
        exportPath.swap(_dialogExportPath);
    }

    if (!_pendingOpenPath.empty() && openDocument(_pendingOpenPath)) {
        _pendingOpenPath.clear();
    }

    if (!savePath.empty()) {
        exportAs(savePath);
    }

    if (!exportPath.empty()) {
        // The extension decides of the format of the file: append the one of
        // the chosen format unless the file already has it.
        const std::string ext = io::lowercaseExtension(exportPath);
        const std::string pattern = exportFilters[_exportFormat].pattern;

        if (ext.size() < 2 || (";" + pattern + ";").find(";" + ext.substr(1) + ";") == std::string::npos) {
            exportPath += "." + pattern.substr(0, pattern.find(';'));
        }

        if (exportsHDR()) {
            exportHDR(exportPath);
        }
        else {
            io::ExportOptions options = _exportOptions;
            options.longEdge = _exportResize ? (uint32_t)_exportLongEdge : 0;

            exportLDR(exportPath, options);
        }
    }
}


void GUI::exportPopup()
{
    if (_openExportPopup) {
        _openExportPopup = false;
        ImGui::OpenPopup("Export");
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    if (ImGui::BeginPopupModal("Export", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::PushItemWidth(ImGui::GetFontSize() * 12.0f);

        ImGui::Combo("Format", &_exportFormat, "JPEG\0PNG\0TIFF\0OpenEXR\0BMP\0TGA\0");

        if (_exportFormat == ExportJPEG) {
            ImGui::SliderInt("Quality", &_exportOptions.jpegQuality, 1, 100, "%d", ImGuiSliderFlags_AlwaysClamp);
        }
        else if (_exportFormat == ExportPNG || _exportFormat == ExportTIFF) {
            const bool isTiff = _exportFormat == ExportTIFF;
            int depthIndex = exportsHDR() ? 2 : (_exportOptions.bitDepth == 16) ? 1 : 0;

            if (ImGui::Combo("Bit Depth", &depthIndex, isTiff ? "8 bits\00016 bits\00032 bits float (HDR)\0" : "8 bits\00016 bits\0")) {
                if (isTiff) {
                    _exportTiffFloat = (depthIndex == 2);
                }

                if (depthIndex < 2) {
                    _exportOptions.bitDepth = (depthIndex == 1) ? 16 : 8;
                }
            }
        }

        const bool hdr = exportsHDR();

        if (hdr) {
            ImGui::TextDisabled("Linear HDR image, without tone mapping");
        }

        // The HDR files are meant to be edited further: always full size.
        ImGui::BeginDisabled(hdr);

        ImGui::Checkbox("Resize", &_exportResize);

        ImGui::BeginDisabled(!_exportResize);

        if (ImGui::InputInt("Long Edge", &_exportLongEdge, 10, 100)) {
            _exportLongEdge = std::clamp(_exportLongEdge, 16, 32768);
        }

        ImGui::EndDisabled();

        int sharpening = (int)_exportOptions.sharpening;

        if (ImGui::Combo("Sharpening", &sharpening, "None\0Low\0Standard\0High\0")) {
            _exportOptions.sharpening = (io::OutputSharpening)sharpening;
        }

        ImGui::EndDisabled();

        ImGui::PopItemWidth();

        const ImageViewer::CropGeometry crop = _imageViewer.cropGeometry();

        uint32_t width  = crop.outputWidth();
        uint32_t height = crop.outputHeight();
        io::fitLongEdge(width, height, (_exportResize && !hdr) ? (uint32_t)_exportLongEdge : 0);

        ImGui::TextDisabled("%u x %u pixels", width, height);

        ImGui::Separator();

        if (ImGui::Button("Export...")) {
            requestExportFile();
            ImGui::CloseCurrentPopup();
        }

        ImGui::SameLine();

        if (ImGui::Button("Cancel") || ImGui::Shortcut(ImGuiKey_Escape)) {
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
        || (_documentLoaded && _imageProcessingRenderer->needsRender());
}


void GUI::errorPopup()
{
    if (_hasErrorMessage.exchange(false)) {
        ImGui::OpenPopup("Error");
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    if (ImGui::BeginPopupModal("Error", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        {
            std::scoped_lock lock(_errorMutex);
            ImGui::TextUnformatted(_errorMessage.c_str());
        }

        if (ImGui::Button("OK")) {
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

        // Poll the fences without holding the queue mutexes while waiting:
        // the render loop needs the graphics queue mutex to submit the frame
        // that signals the graphics fence. Blocking here with the mutex held
        // would deadlock.
        for (const Queue queue : { Queue::Transfer, Queue::Graphics }) {
            for (;;) {
                {
                    std::scoped_lock lockQueue(queueMutex(queue));
                    const VkResult status = vkWaitForFences(device().device(), 1, &_fences[queue], VK_TRUE, 0);

                    if (status == VK_SUCCESS) {
                        break;
                    }
                }

                std::this_thread::yield();
            }
        }

        delete _pDocument;
        _pDocument = nullptr;

        delete _processedImageLDR;
        _processedImageLDR = nullptr;

        delete _processedImageHDR;
        _processedImageHDR = nullptr;

        ImGui_ImplVulkan_RemoveTexture(_imageDescriptorSet);
        _imageDescriptorSet = VK_NULL_HANDLE;

        _hasSavedFilePath = false;
        _savedFilePath = "";
    }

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

            // Wait for the graphics queue to finish, the next frame will not use
            // the image until loaded
            {
                for(;;) {
                    std::scoped_lock lock(queueMutex(Queue::Graphics));
                    VkResult graphicsFenceStatus = vkWaitForFences(device().device(), 1, &_fences[Queue::Graphics], VK_TRUE, 0);

                    if (graphicsFenceStatus == VK_SUCCESS) {
                        break;
                    }

                    std::this_thread::yield();
                }
            }

            try {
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
            _imageViewer.requestReset();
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

                setErrorMessage("Failed to load image: " + std::string(e.what()));
            }

            _documentLoading = false;
        }).detach();
    }
    catch (const std::exception& e) {
        _documentLoading = false;
        --_backgroundTasks;
        setErrorMessage("Failed to start loading image: " + std::string(e.what()));
    }

    return true;
}


void GUI::exportAs(const std::filesystem::path& filepath)
{
    const std::string ext = io::lowercaseExtension(filepath);

    if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tga") {
        _hasSavedFilePath = true;
        _savedFilePath = filepath;
        exportLDR(filepath, io::ExportOptions());
    }
    else if (ext == ".exr" || ext == ".tiff" || ext == ".tif") {
        _hasSavedFilePath = true;
        _savedFilePath = filepath;
        exportHDR(filepath);
    }
    else {
        setErrorMessage("Unsupported file format: " + filepath.u8string());
    }
}


void GUI::exportLDR(const std::filesystem::path& filepath, const io::ExportOptions& options)
{
    const ImageViewer::CropGeometry crop = _imageViewer.cropGeometry();

    ++_backgroundTasks;

    std::thread([this, filepath, options, crop]() {
        BackgroundTaskGuard guard{ _backgroundTasks };

        std::unique_lock lockDocument(_documentMutex);

        if (!_documentLoaded || !_processedImageLDR) {
            return;
        }

        try {
            // Wait for the graphics queue to finish
            {
                for (;;) {
                    std::scoped_lock lock(queueMutex(Queue::Graphics));
                    VkResult graphicsFenceStatus = vkWaitForFences(device().device(), 1, &_fences[Queue::Graphics], VK_TRUE, 0);

                    if (graphicsFenceStatus == VK_SUCCESS) {
                        break;
                    }

                    std::this_thread::yield();
                }
            }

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
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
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

            unsigned int outWidth  = _processedImageLDR->width();
            unsigned int outHeight = _processedImageLDR->height();

            // The copy left the image in a transfer layout: render it again.
            _imageProcessingRenderer->invalidate();

            // The document is not needed anymore: don't block the viewer while
            // writing the file.
            lockDocument.unlock();

            // Save image to disk
            const std::vector<float> rgb = applyCrop(io::decodeSRGB(imageData), outWidth, outHeight, 3, crop);

            io::exportImage(
                filepath,
                rgb,
                outWidth,
                outHeight,
                options
            );
        }
        catch (const std::exception& e) {
            setErrorMessage("Failed to save image: " + std::string(e.what()));
        }
    }).detach();
}


void GUI::exportHDR(const std::filesystem::path& filepath)
{
    const ImageViewer::CropGeometry crop = _imageViewer.cropGeometry();

    ++_backgroundTasks;

    std::thread([this, filepath, crop]() {
        BackgroundTaskGuard guard{ _backgroundTasks };

        std::unique_lock lockDocument(_documentMutex);

        if (!_documentLoaded || !_processedImageHDR) {
            return;
        }

        try {
            // Wait for the graphics queue to finish
            {
                for (;;) {
                    std::scoped_lock lock(queueMutex(Queue::Graphics));
                    VkResult graphicsFenceStatus = vkWaitForFences(device().device(), 1, &_fences[Queue::Graphics], VK_TRUE, 0);

                    if (graphicsFenceStatus == VK_SUCCESS) {
                        break;
                    }

                    std::this_thread::yield();
                }
            }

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
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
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

            unsigned int outWidth  = _processedImageHDR->width();
            unsigned int outHeight = _processedImageHDR->height();

            // The copy left the image in a transfer layout: render it again.
            _imageProcessingRenderer->invalidate();

            // The document is not needed anymore: don't block the viewer while
            // writing the file.
            lockDocument.unlock();

            // Save image to disk
            const std::string ext = io::lowercaseExtension(filepath);

            // The depth follows the same crop / rotation as the color. Without
            // a source depth, no depth layer is written.
            if (hasZBuffer) {
                unsigned int widthZ  = outWidth;
                unsigned int heightZ = outHeight;

                imageDataZ = applyCrop(imageDataZ, widthZ, heightZ, 1, crop);
            }

            imageDataRGB = applyCrop(imageDataRGB, outWidth, outHeight, 4, crop);

            if (ext == ".exr") {
                io::Image::save_exr(
                    filepath,
                    imageDataRGB,
                    imageDataZ,
                    outWidth,
                    outHeight
                );
            }
            else if (ext == ".tiff" || ext == ".tif") {
                io::Image::save_tiff(
                    filepath,
                    imageDataRGB,
                    imageDataZ,
                    outWidth,
                    outHeight
                );
            }
            else {
                throw std::runtime_error("Unsupported file extension for HDR export.");
            }
        }
        catch (const std::exception& e) {
            setErrorMessage("Failed to save image: " + std::string(e.what()));
        }
    }).detach();
}
