#include <app/GUI.h>
#include <app/AppIcon.h>
#include <app/LanguageMenu.h>
#include <app/Translation.h>
#include <app/Widgets.h>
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
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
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

    if (sliderDoubleClicked()) {
        *value = 0.0f;
        return true;
    }

    if (changed) {
        *value = percent / 100.0f;
    }

    return changed;
}


// Slider whose double click restores the default value.
bool sliderWithDefault(const char* label, float* value, float defaultValue, float minValue, float maxValue, const char* format = "%.3f")
{
    const bool changed = ImGui::SliderFloat(label, value, minValue, maxValue, format);

    if (sliderDoubleClicked()) {
        *value = defaultValue;
        return true;
    }

    return changed;
}


bool sliderWithDefault(const char* label, int* value, int defaultValue, int minValue, int maxValue)
{
    const bool changed = ImGui::SliderInt(label, value, minValue, maxValue);

    if (sliderDoubleClicked()) {
        *value = defaultValue;
        return true;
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

    registerSettingsHandler();
    initLanguageSettings();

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
    ImGui_ImplVulkan_RemoveTexture(_displayDescriptorSet);

    if (_pDocument) {
        delete _pDocument;
        _pDocument = nullptr;
    }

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
    masksPanel();
    historyPanel();

    if (hasImage) {
        imageViewer();

        if (_maskTool.takeChange() || maskOverlay() != _renderedMaskOverlay) {
            applyMasks();
        }

        trackEdits();
    }

    exportPopup();
    savePresetPopup();
    unsavedChangesPopup();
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

    float cosAngle, sinAngle;
    crop.rotation(cosAngle, sinAngle);

    _imageProcessingRenderer->setVignetteFrame(
        vec2(0.5f * (crop.min.x + crop.max.x), 0.5f * (crop.min.y + crop.max.y)),
        vec2(0.5f * (crop.max.x - crop.min.x), 0.5f * (crop.max.y - crop.min.y)),
        cosAngle, sinAngle
    );

    updateDisplayImage();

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

    ImageSettings settings = _defaultSettings;
    const bool hasSettings = parseSettings(_documentSettings, settings);

    setSettings(settings);

    _savedSettings = _settings;
    _savedFilePath = hasSettings ? _documentPath : std::filesystem::path();

    _history.reset(_settings);
    _editName.clear();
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

        if (beginBarMenu("Edit")) {
            menuOpen = true;
            editMenu();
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

        if (beginBarMenu("Presets")) {
            menuOpen = true;
            presetsMenu();
            ImGui::EndMenu();
        }

        if (beginBarMenu("View")) {
            menuOpen = true;

            if (ImGui::MenuItem(ICON_MD_ZOOM_IN    " Zoom In",       "Ctrl++", nullptr, hasImage))                 { _imageViewer.zoomIn(); }
            if (ImGui::MenuItem(ICON_MD_ZOOM_OUT   " Zoom Out",      "Ctrl+-", nullptr, hasImage))                 { _imageViewer.zoomOut(); }
            ImGui::Separator();
            if (ImGui::MenuItem(ICON_MD_FIT_SCREEN " Fit on Screen", "Ctrl+0", nullptr, hasImage))                 { _imageViewer.fitView(); }
            if (ImGui::MenuItem(ICON_MD_PHOTO_SIZE_SELECT_ACTUAL " Actual Pixels (100%)", "Ctrl+1", nullptr, hasImage)) { _imageViewer.actualPixels(); }
            ImGui::Separator();
            if (ImGui::MenuItem(ICON_MD_COMPARE    " Show Original", "B", _showOriginal, documentReady()))         { setShowOriginal(!_showOriginal); }
            hdrMenuItem();
            if (ImGui::MenuItem(ICON_MD_HISTORY    " History",       nullptr, _showHistory))                       { _showHistory = !_showHistory; }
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
    if (ImGui::MenuItem(ICON_MD_HDR_ON     " HDR Display",   nullptr, hdrEnabled(), hdrAvailable() || hdrEnabled())) {
        setHdrEnabled(!hdrEnabled());
        ImGui::MarkIniSettingsDirty();
    }

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
        if (hdrAvailable()) {
            ImGui::SetTooltip(
                "Shows the highlights brighter than the white of the interface\n"
                "The histogram and the exported images stay SDR"
            );
        }
        else {
            ImGui::SetTooltip(
                "The display is not in HDR mode: the image is shown in SDR\n"
                "HDR is turned on in the display settings of Windows"
            );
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
        int enabled = 0;

        if (std::sscanf(line, "HDR=%d", &enabled) == 1) {
            static_cast<GUI*>(entry)->setHdrEnabled(enabled != 0);
        }
    };

    handler.WriteAllFn = [](ImGuiContext*, ImGuiSettingsHandler* handler, ImGuiTextBuffer* buffer) {
        const GUI* gui = static_cast<const GUI*>(handler->UserData);

        buffer->appendf("[%s][Main]\n", handler->TypeName);
        buffer->appendf("HDR=%d\n\n", gui->hdrEnabled() ? 1 : 0);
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

    if (toolbarButton(ICON_MD_UNDO,    "Undo",          "Ctrl+Z", buttonSize, documentReady() && _history.canUndo())) { undo(); }
    if (toolbarButton(ICON_MD_REDO,    "Redo",          "Ctrl+Y", buttonSize, documentReady() && _history.canRedo())) { redo(); }
    if (toolbarButton(ICON_MD_COMPARE, "Show Original", "B",      buttonSize, documentReady(), _showOriginal))        { setShowOriginal(!_showOriginal); }

    // Only with a HDR display
    if (hdrAvailable() && toolbarButton(ICON_MD_HDR_ON, "HDR Display", nullptr, buttonSize, true, hdrEnabled())) {
        setHdrEnabled(!hdrEnabled());
        ImGui::MarkIniSettingsDirty();
    }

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

    // Name of the image, marked when it has unsaved changes.
    if (documentReady()) {
        ImGui::SameLine(0.0f, ImGui::GetFontSize());
        ImGui::TextDisabled("%s%s", _documentPath.filename().u8string().c_str(), hasUnsavedChanges() ? " *" : "");
    }

    ImGui::EndChild();

    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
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

        if (selectedMask()) {
            if (ImGui::Shortcut(ImGuiKey_O, global)) { _showMaskOverlay = !_showMaskOverlay; }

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
    if (ImGui::Begin("Controls")) {
        // Nothing to adjust without an image. This also keeps the renderer
        // parameters untouched while a document is being loaded, or while the
        // original image is shown.
        ImGui::BeginDisabled(!documentReady() || _showOriginal);

        ImGui::SeparatorText("Crop");

        _imageViewer.cropControls();

        // Same sections and order as the Basic panel of Lightroom.
        ImGui::SeparatorText("White Balance");

        if (adjustmentSlider("Temperature",     &_settings.temperature,  &TEMPERATURE_GRADIENT)) { _imageProcessingRenderer->setTemperature(_settings.temperature); }
        if (adjustmentSlider("Tint",            &_settings.tint,         &TINT_GRADIENT))        { _imageProcessingRenderer->setTint(_settings.tint); }

        ImGui::SeparatorText("Tone");

        if (sliderWithDefault("Exposure",      &_settings.exposure,     0.0f, -8.0f, 8.0f, "%+.2f")) { _imageProcessingRenderer->setExposure(_settings.exposure); }
        if (adjustmentSlider("Contrast",        &_settings.contrast))    { _imageProcessingRenderer->setContrast(_settings.contrast); }
        if (adjustmentSlider("Highlights",      &_settings.highlights))  { _imageProcessingRenderer->setHighlights(_settings.highlights); }
        if (adjustmentSlider("Shadows",         &_settings.shadows))     { _imageProcessingRenderer->setShadows(_settings.shadows); }
        if (adjustmentSlider("Whites",          &_settings.whites))      { _imageProcessingRenderer->setWhites(_settings.whites); }
        if (adjustmentSlider("Blacks",          &_settings.blacks))      { _imageProcessingRenderer->setBlacks(_settings.blacks); }

        ImGui::SeparatorText("Presence");

        if (adjustmentSlider("Texture",         &_settings.texture))     { _imageProcessingRenderer->setTexture(_settings.texture); }
        if (adjustmentSlider("Clarity",         &_settings.clarity))     { _imageProcessingRenderer->setClarity(_settings.clarity); }
        if (adjustmentSlider("Vibrance",        &_settings.vibrance))    { _imageProcessingRenderer->setVibrance(_settings.vibrance); }
        if (adjustmentSlider("Saturation",      &_settings.saturation))  { _imageProcessingRenderer->setSaturation(_settings.saturation); }

        ImGui::Separator();

        if (sliderWithDefault("Gamma",         &_settings.gamma,        1.0f, 0.1f, 4.0f))   { _imageProcessingRenderer->setGamma(_settings.gamma); }

        if (ImGui::Combo("Tone Mapping", &_settings.toneMapping, "None\0AgX\0AgX Punchy\0ACES Filmic\0")) {
            _imageProcessingRenderer->setToneMapping((ToneMapping)_settings.toneMapping);
        }

        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
            ImGui::SetTooltip(
                "Brings the highlights back into the range of the display\n"
                "None: bright colors are clipped\n"
                "AgX: soft contrast, bright colors fade smoothly to white\n"
                "AgX Punchy: AgX with more contrast and saturation\n"
                "ACES Filmic: strong contrast, deep blacks\n"
                "In HDR, the highlights fill the range of the HDR display instead\n"
                "Not applied to the OpenEXR and 32 bits TIFF files, which stay HDR"
            );
        }

        toneCurveControls();
        colorMixerControls();
        effectsControls();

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

        if (sliderWithDefault("Blur",          &_settings.depthOfFieldBlur,  0.0f, 0.0f, 1.0f))   { _imageProcessingRenderer->setDepthOfFieldBlur(_settings.depthOfFieldBlur); }
        if (sliderWithDefault("Focus Range",   &_settings.depthOfFieldRange, 0.0f, 0.0f, 0.95f))  { _imageProcessingRenderer->setDepthOfFieldRange(_settings.depthOfFieldRange); }

        if (ImGui::Combo("Rendering", &_settings.depthOfFieldMode, "Hybrid\0Layered\0")) {
            _imageProcessingRenderer->setDepthOfFieldLayered(_settings.depthOfFieldMode == 1);
        }

        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
            ImGui::SetTooltip(
                "Hybrid: fast, bright highlights scattered with the aperture shape\n"
                "Layered: depth layers composited from back to front, better occlusions, slower"
            );
        }

        ImGui::EndDisabled();

        apertureControls();

        ImGui::SeparatorText("Fog");

        if (_documentLoaded && !_hasZBuffer) {
            ImGui::TextDisabled("No depth layer in this image");
        }

        ImGui::BeginDisabled(!_hasZBuffer);
        ImGui::PushID("Fog");

        if (sliderWithDefault("Amount",        &_settings.fogAmount,   0.0f, 0.0f, 1.0f))    { _imageProcessingRenderer->setFogAmount(_settings.fogAmount); }
        if (sliderWithDefault("Distance",      &_settings.fogDistance, 0.5f, 0.0f, 1.0f))    { _imageProcessingRenderer->setFogDistance(_settings.fogDistance); }

        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("Where the fog gets thick, from the nearest object (0) to the farthest one (1)");
        }

        if (sliderWithDefault("Softness",      &_settings.fogSoftness, 0.25f, 0.0f, 1.0f))   { _imageProcessingRenderer->setFogSoftness(_settings.fogSoftness); }

        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("Spreads the fog over the whole scene: 0 for a wall of fog, 0.25 for a real, uniform fog");
        }

        if (sliderWithDefault("Sky",           &_settings.fogSky,      0.0f, 0.0f, 1.0f))    { _imageProcessingRenderer->setFogSky(_settings.fogSky); }

        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
            ImGui::SetTooltip("Fog in front of the stars: high values for an atmosphere, 0 for dust around the objects");
        }

        if (ImGui::ColorEdit3("Color", &_settings.fogColor.x, ImGuiColorEditFlags_NoInputs))  { _imageProcessingRenderer->setFogColor(_settings.fogColor); }

        ImGui::PopID();
        ImGui::EndDisabled();

        ImGui::EndDisabled();
    }

    ImGui::End();
}


void GUI::toneCurveControls()
{
    if (!ImGui::CollapsingHeader("Tone Curve")) {
        return;
    }

    if (_toneCurveEditor.draw(_settings.toneCurves, _histogram->data())) {
        _imageProcessingRenderer->setToneCurves(_settings.toneCurves);
    }
}


void GUI::colorMixerControls()
{
    if (!ImGui::CollapsingHeader("Color Mixer") || !ImGui::BeginTabBar("ColorMixer")) {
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
        if (ImGui::BeginTabItem(tab.label)) {
            for (size_t i = 0; i < COLOR_MIXER_COLORS; ++i) {
                changed |= adjustmentSlider(MIXER_COLOR_LABELS[i], &tab.values[i], &tab.gradients[i]);
            }

            ImGui::EndTabItem();
        }
    }

    ImGui::EndTabBar();

    if (changed) {
        _imageProcessingRenderer->setColorMixer(_settings.mixerHue, _settings.mixerSaturation, _settings.mixerLuminance);
    }
}


void GUI::effectsControls()
{
    ImGui::SeparatorText("Effects");

    if (sliderWithDefault("Bloom Factor",  &_settings.bloomMix,     0.0f, 0.0f, 0.2f))    { _imageProcessingRenderer->setBloomMix(_settings.bloomMix); }
    if (sliderWithDefault("Halation",      &_settings.halation,     0.0f, 0.0f, 1.0f))    { _imageProcessingRenderer->setHalation(_settings.halation); }

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
        ImGui::SetTooltip("Red glow of the film around the bright lights");
    }

    // A circular aperture does not make any spike.
    ImGui::BeginDisabled(!_settings.apertureBlades);

    bool spikesChanged = sliderWithDefault("Spikes", &_settings.diffractionSpikes, 0.0f, 0.0f, 1.0f);

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip(
            "Diffraction: star shaped rays around the bright lights, from the blades of the aperture:\n"
            "as many as the blades for an even number, twice as many for an odd one.\n"
            "See the Aperture section"
        );
    }

    ImGui::BeginDisabled(_settings.diffractionSpikes == 0.0f);
    spikesChanged |= sliderWithDefault("Length", &_settings.diffractionLength, 0.5f, 0.0f, 1.0f);
    ImGui::EndDisabled();

    ImGui::EndDisabled();

    if (spikesChanged) {
        _imageProcessingRenderer->setDiffractionSpikes(_settings.diffractionSpikes, _settings.diffractionLength);
    }

    ImGui::BeginDisabled(_settings.halation == 0.0f && (_settings.diffractionSpikes == 0.0f || !_settings.apertureBlades));

    if (sliderWithDefault("Threshold", &_settings.glareThreshold, 0.8f, 0.0f, 4.0f, "%.2f")) { _imageProcessingRenderer->setGlareThreshold(_settings.glareThreshold); }

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("Brightness from which a light makes halation and spikes");
    }

    ImGui::EndDisabled();

    if (sliderWithDefault("Aberration", &_settings.chromaticAberration, 0.0f, 0.0f, 1.0f)) { _imageProcessingRenderer->setChromaticAberration(_settings.chromaticAberration); }

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
        ImGui::SetTooltip("Chromatic aberration: color fringes toward the borders of the image");
    }

    // Vignette
    bool vignetteChanged = adjustmentSlider("Vignette", &_settings.vignette);

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
        ImGui::SetTooltip("Darkens or lightens the corners of the cropped image");
    }

    ImGui::BeginDisabled(_settings.vignette == 0.0f);

    vignetteChanged |= sliderWithDefault("Midpoint",    &_settings.vignetteMidpoint,    0.5f,  0.0f, 1.0f);
    vignetteChanged |= sliderWithDefault("Feather",     &_settings.vignetteFeather,     0.5f,  0.0f, 1.0f);
    vignetteChanged |= adjustmentSlider ("Roundness",   &_settings.vignetteRoundness);

    ImGui::EndDisabled();

    if (vignetteChanged) {
        _imageProcessingRenderer->setVignette(
            _settings.vignette,
            _settings.vignetteMidpoint,
            _settings.vignetteFeather,
            _settings.vignetteRoundness
        );
    }

    // Grain
    bool grainChanged = sliderWithDefault("Grain", &_settings.grain, 0.0f, 0.0f, 1.0f);

    ImGui::BeginDisabled(_settings.grain == 0.0f);

    grainChanged |= sliderWithDefault("Size",       &_settings.grainSize,       1.5f, 1.0f, 8.0f, "%.1f px");
    grainChanged |= sliderWithDefault("Roughness",  &_settings.grainRoughness,  0.5f, 0.0f, 1.0f);

    ImGui::EndDisabled();

    if (grainChanged) {
        _imageProcessingRenderer->setGrain(_settings.grain, _settings.grainSize, _settings.grainRoughness);
    }
}


void GUI::apertureControls()
{
    ImGui::SeparatorText("Aperture");

    // Aperture shape: a polygon with one side per diaphragm blade, as
    // with a real lens, or a disc.
    if (ImGui::Checkbox("Aperture Blades", &_settings.apertureBlades)) {
        _imageProcessingRenderer->setApertureBladeCount(_settings.apertureBlades ? _settings.apertureBladeCount : 0);
    }

    ImGui::BeginDisabled(!_settings.apertureBlades);

    if (sliderWithDefault("Blades",        &_settings.apertureBladeCount, 7, 3, 16))       { _imageProcessingRenderer->setApertureBladeCount(_settings.apertureBladeCount); }
    if (sliderWithDefault("Blade Rotation", &_settings.apertureRotation, 0.0f, 0.0f, 180.0f, "%.0f deg")) { _imageProcessingRenderer->setApertureRotation(_settings.apertureRotation); }
    if (sliderWithDefault("Blade Curvature", &_settings.apertureCurvature, 0.0f, 0.0f, 1.0f))  { _imageProcessingRenderer->setApertureBladeCurvature(_settings.apertureCurvature); }

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("Rounds the blades: 0 for straight edges, 1 for a circular aperture");
    }

    ImGui::EndDisabled();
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

    _masksPanelVisible = ImGui::Begin("Masks") && documentReady();

    if (_masksPanelVisible) {
        ImGui::BeginDisabled(_showOriginal);

        masksList();

        if (LocalMask* mask = selectedMask()) {
            maskShapeControls(*mask);
            maskAdjustmentControls(*mask);
        }

        ImGui::EndDisabled();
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

    if (ImGui::Button(ICON_MD_ADD " Add Mask")) {
        ImGui::OpenPopup("Add Mask");
    }

    ImGui::EndDisabled();

    ImGui::SameLine();
    ImGui::BeginDisabled(!selectedMask());
    ImGui::Checkbox("Show Overlay", &_showMaskOverlay);
    ImGui::EndDisabled();

    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("Shows the selected mask in red over the image (O)");
    }

    if (ImGui::BeginPopup("Add Mask")) {
        // The depth is only in the images of recent versions of ED Screenshot.
        if (ImGui::MenuItem(ICON_MD_AUTO_AWESOME " Space",            nullptr, false, _hasZBuffer)) { addMask(LocalMaskType::Space); }
        if (ImGui::MenuItem(ICON_MD_ROCKET       " Ships & Planets",  nullptr, false, _hasZBuffer)) { addMask(LocalMaskType::Space, true); }
        if (ImGui::MenuItem(ICON_MD_LAYERS       " Depth Range",      nullptr, false, _hasZBuffer)) { addMask(LocalMaskType::Depth); }
        ImGui::Separator();
        if (ImGui::MenuItem(ICON_MD_GRADIENT     " Linear Gradient"))  { addMask(LocalMaskType::Linear); }
        if (ImGui::MenuItem(ICON_MD_TONALITY     " Radial Gradient"))  { addMask(LocalMaskType::Radial); }
        if (ImGui::MenuItem(ICON_MD_BRUSH        " Brush",            nullptr, false, brushCount < BRUSH_MASKS_MAX)) { addMask(LocalMaskType::Brush); }
        ImGui::EndPopup();
    }

    if (masks.empty()) {
        ImGui::TextDisabled("Adjust a part of the image only");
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
            std::string((space && mask.invert) ? "Ships & Planets" : localMaskTypeName((LocalMaskType)mask.type)) +
            " " + std::to_string(++numbers[mask.type]);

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
    ImGui::SeparatorText("Mask");

    bool changed = false;

    switch ((LocalMaskType)mask.type) {
        case LocalMaskType::Depth:
            if (sliderWithDefault("Near", &mask.depthNear, 0.0f, 0.0f, 1.0f)) {
                mask.depthFar = std::max(mask.depthFar, mask.depthNear);
                changed = true;
            }

            if (sliderWithDefault("Far", &mask.depthFar, 1.0f, 0.0f, 1.0f)) {
                mask.depthNear = std::min(mask.depthNear, mask.depthFar);
                changed = true;
            }

            changed |= sliderWithDefault("Feather", &mask.depthFeather, 0.05f, 0.0f, 0.5f);

            ImGui::TextDisabled("Click on the image to pick a depth.");
            break;

        case LocalMaskType::Linear:
            ImGui::TextDisabled("Drag on the image to move the gradient.");
            break;

        case LocalMaskType::Radial:
            changed |= sliderWithDefault("Feather", &mask.radialFeather, 0.5f, 0.0f, 1.0f);
            break;

        case LocalMaskType::Brush: {
            MaskTool::Brush& brush = _maskTool.brush();
            int mode = brush.erase ? 1 : 0;

            ImGui::RadioButton("Paint", &mode, 0);
            ImGui::SameLine();
            ImGui::RadioButton("Erase", &mode, 1);
            ImGui::SameLine();
            brush.erase = mode == 1;

            ImGui::BeginDisabled(mask.strokes.empty());

            if (ImGui::SmallButton("Clear")) {
                mask.strokes.clear();
                changed = true;
            }

            ImGui::EndDisabled();

            float size = brush.radius * 100.0f;

            if (sliderWithDefault("Size", &size, 5.0f, 100.0f * MaskTool::MinBrushRadius, 100.0f * MaskTool::MaxBrushRadius, "%.1f")) {
                brush.radius = size / 100.0f;
            }

            sliderWithDefault("Feather", &brush.feather, 0.5f, 0.0f, 1.0f);
            sliderWithDefault("Flow",    &brush.flow,    1.0f, 0.01f, 1.0f);

            ImGui::TextDisabled("Alt to erase, Ctrl + wheel for the size.");
            break;
        }

        default:
            break;
    }

    changed |= ImGui::Checkbox("Invert", &mask.invert);

    if (changed) {
        // Show what the mask covers, until it changes the image.
        _showMaskOverlay |= !mask.hasAdjustments();
        applyMasks();
    }
}


void GUI::maskAdjustmentControls(LocalMask& mask)
{
    // Same sections and order as the controls panel.
    ImGui::SeparatorText("Adjustments");

    bool changed = false;

    changed |= sliderWithDefault("Amount",     &mask.amount, 1.0f, 0.0f, 1.0f);
    ImGui::Separator();
    changed |= adjustmentSlider("Temperature", &mask.temperature, &TEMPERATURE_GRADIENT);
    changed |= adjustmentSlider("Tint",        &mask.tint,        &TINT_GRADIENT);
    ImGui::Separator();
    changed |= sliderWithDefault("Exposure",   &mask.exposure, 0.0f, -8.0f, 8.0f, "%+.2f");
    changed |= adjustmentSlider("Contrast",    &mask.contrast);
    changed |= adjustmentSlider("Highlights",  &mask.highlights);
    changed |= adjustmentSlider("Shadows",     &mask.shadows);
    changed |= adjustmentSlider("Whites",      &mask.whites);
    changed |= adjustmentSlider("Blacks",      &mask.blacks);
    ImGui::Separator();
    changed |= adjustmentSlider("Texture",     &mask.texture);
    changed |= adjustmentSlider("Clarity",     &mask.clarity);
    changed |= adjustmentSlider("Vibrance",    &mask.vibrance);
    changed |= adjustmentSlider("Saturation",  &mask.saturation);

    if (changed) {
        // The overlay would hide the result.
        _showMaskOverlay = false;
        applyMasks();
    }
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
    if (ImGui::Begin("Histogram")) {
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
        // The tool of the selected mask, while its panel is visible.
        LocalMask* mask = (_masksPanelVisible && !_showOriginal) ? selectedMask() : nullptr;

        _maskTool.setMask(mask, _pDocument);
        _imageViewer.setTool(mask ? &_maskTool : nullptr);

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
            const ImVec2 textSize = ImGui::CalcTextSize("Original");
            const ImVec2 max(min.x + textSize.x + 2.0f * style.FramePadding.x, min.y + textSize.y + 2.0f * style.FramePadding.y);

            ImDrawList* drawList = ImGui::GetWindowDrawList();
            drawList->AddRectFilled(min, max, IM_COL32(0, 0, 0, 180), style.FrameRounding);
            drawList->AddText(ImVec2(min.x + style.FramePadding.x, min.y + style.FramePadding.y), IM_COL32_WHITE, "Original");
        }
    }

    ImGui::End();
}


void GUI::editMenu()
{
    const bool ready = documentReady();

    if (ImGui::MenuItem(ICON_MD_UNDO " Undo", "Ctrl+Z", nullptr, ready && _history.canUndo())) { undo(); }
    if (ImGui::MenuItem(ICON_MD_REDO " Redo", "Ctrl+Y", nullptr, ready && _history.canRedo())) { redo(); }
    ImGui::Separator();
    if (ImGui::MenuItem(ICON_MD_CONTENT_COPY  " Copy Settings",  "Ctrl+Shift+C", nullptr, ready)) { copySettings(); }
    if (ImGui::MenuItem(ICON_MD_CONTENT_PASTE " Paste Settings", "Ctrl+Shift+V", nullptr, ready)) { pasteSettings(); }
    ImGui::Separator();
    if (ImGui::MenuItem(ICON_MD_RESTART_ALT   " Reset Adjustments", nullptr, nullptr, ready)) {
        setAdjustments(_defaultSettings, "Reset Adjustments");
    }
    ImGui::Separator();
    if (ImGui::BeginMenu(trLabel(ICON_MD_SETTINGS, "Preferences"))) {
        if (ImGui::BeginMenu(trLabel(ICON_MD_LANGUAGE, "Language"))) {
            languageMenuItems();
            ImGui::EndMenu();
        }

        ImGui::EndMenu();
    }
}


void GUI::presetsMenu()
{
    const bool ready = documentReady();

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
        ImGui::TextDisabled("No preset yet");
    }

    ImGui::Separator();

    if (ImGui::MenuItem(ICON_MD_SAVE " Save Preset...", nullptr, nullptr, ready)) {
        _openSavePresetPopup = true;
    }

    if (ImGui::BeginMenu(ICON_MD_DELETE " Delete Preset", !_presets.names().empty())) {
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
        setErrorMessage(e.what());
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

    if (ImGui::BeginPopupModal("Save Preset", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("The crop and the focus point are not part of the preset.");

        if (ImGui::IsWindowAppearing()) {
            ImGui::SetKeyboardFocusHere();
        }

        const bool entered = ImGui::InputText("Name", _presetName, sizeof(_presetName), ImGuiInputTextFlags_EnterReturnsTrue);

        const std::string name = _presetName;
        const bool valid = PresetLibrary::isValidName(name);

        // The line is always there so that the layout does not move.
        if (!name.empty() && !valid) {
            ImGui::TextDisabled("This name cannot be used for a file");
        }
        else if (_presets.contains(name)) {
            ImGui::TextDisabled("The existing preset will be replaced");
        }
        else {
            ImGui::NewLine();
        }

        ImGui::BeginDisabled(!valid);
        const bool save = ImGui::Button("Save");
        ImGui::EndDisabled();

        ImGui::SameLine();

        const bool cancel = ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false);

        if (cancel) {
            ImGui::CloseCurrentPopup();
        }
        else if (valid && (save || entered)) {
            try {
                _presets.save(name, _settings);
            }
            catch (const std::exception& e) {
                setErrorMessage("Failed to save preset: " + std::string(e.what()));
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

    if (ImGui::Begin("History", &_showHistory)) {
        if (!documentReady()) {
            ImGui::TextDisabled("No image");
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

                if (ImGui::Selectable(steps[i].name.c_str(), i == _history.currentStep())) {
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

    renderer.setTemperature(settings.temperature);
    renderer.setTint(settings.tint);
    renderer.setExposure(settings.exposure);
    renderer.setContrast(settings.contrast);
    renderer.setHighlights(settings.highlights);
    renderer.setShadows(settings.shadows);
    renderer.setWhites(settings.whites);
    renderer.setBlacks(settings.blacks);
    renderer.setTexture(settings.texture);
    renderer.setClarity(settings.clarity);
    renderer.setVibrance(settings.vibrance);
    renderer.setSaturation(settings.saturation);
    renderer.setGamma(settings.gamma);
    renderer.setToneMapping((ToneMapping)settings.toneMapping);

    renderer.setToneCurves(settings.toneCurves);
    renderer.setColorMixer(settings.mixerHue, settings.mixerSaturation, settings.mixerLuminance);

    renderer.setBloomMix(settings.bloomMix);
    renderer.setHalation(settings.halation);
    renderer.setDiffractionSpikes(settings.diffractionSpikes, settings.diffractionLength);
    renderer.setGlareThreshold(settings.glareThreshold);
    renderer.setChromaticAberration(settings.chromaticAberration);
    renderer.setVignette(settings.vignette, settings.vignetteMidpoint, settings.vignetteFeather, settings.vignetteRoundness);
    renderer.setGrain(settings.grain, settings.grainSize, settings.grainRoughness);

    renderer.setDepthOfFieldBlur(settings.depthOfFieldBlur);
    renderer.setDepthOfFieldRange(settings.depthOfFieldRange);
    renderer.setDepthOfFieldLayered(settings.depthOfFieldMode == 1);
    renderer.setApertureBladeCount(settings.apertureBlades ? settings.apertureBladeCount : 0);
    renderer.setApertureRotation(settings.apertureRotation);
    renderer.setApertureBladeCurvature(settings.apertureCurvature);

    renderer.setFogAmount(settings.fogAmount);
    renderer.setFogDistance(settings.fogDistance);
    renderer.setFogSoftness(settings.fogSoftness);
    renderer.setFogColor(settings.fogColor);
    renderer.setFogSky(settings.fogSky);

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
        setErrorMessage("There are no settings to paste: copy them from another image first.");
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
    if (!documentReady()) {
        return;
    }

    if (_savedFilePath.empty()) {
        eventSaveAsFile(parent);
    }
    else {
        saveDocument(_savedFilePath);
    }
}


void GUI::eventSaveAsFile(SDL_Window* parent)
{
    if (!documentReady()) {
        return;
    }

    // Starts from the opened file: writing over it keeps its image as is.
    const std::string defaultPath = _documentPath.u8string();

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
    bool saveCancelled = false;

    {
        std::scoped_lock lock(_dialogMutex);

        if (!_dialogOpenPath.empty()) {
            _pendingOpenPath.swap(_dialogOpenPath);
            _dialogOpenPath.clear();
        }

        savePath.swap(_dialogSavePath);
        exportPath.swap(_dialogExportPath);
        saveCancelled = std::exchange(_dialogSaveCancelled, false);
    }

    std::optional<SaveResult> saveResult;

    {
        std::scoped_lock lock(_saveMutex);
        saveResult.swap(_saveResult);
    }

    if (saveResult) {
        _saving = false;

        if (saveResult->success && saveResult->documentIndex == _documentIndex) {
            _savedSettings = saveResult->settings;
            _savedFilePath = saveResult->filepath;
            _documentPath  = saveResult->filepath;
        }

        saveCancelled |= !saveResult->success;
    }

    // Never close the document on a failed or cancelled save.
    if (saveCancelled && _closeConfirmation == CloseConfirmation::Saving) {
        cancelClose();
    }

    if (!savePath.empty()) {
        saveDocument(savePath);
    }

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

    if ((_quitRequested || !_pendingOpenPath.empty()) && confirmClose()) {
        if (_quitRequested) {
            GUIBase::quit();
        }
        else if (openDocument(_pendingOpenPath)) {
            _pendingOpenPath.clear();
            _closeConfirmation = CloseConfirmation::None;
        }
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

    if (_closeConfirmation == CloseConfirmation::None) {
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
}


void GUI::unsavedChangesPopup()
{
    const char* title = "Unsaved Changes";

    if (_closeConfirmation == CloseConfirmation::Asking && !ImGui::IsPopupOpen(title)) {
        ImGui::OpenPopup(title);
    }

    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));

    if (ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Save the changes made to %s?", _documentPath.filename().u8string().c_str());
        ImGui::TextUnformatted("Its settings will be lost otherwise.");
        ImGui::Spacing();

        if (ImGui::Button("Save")) {
            _closeConfirmation = CloseConfirmation::Saving;
            requestSaveFile();
        }

        ImGui::SetItemDefaultFocus();
        ImGui::SameLine();

        if (ImGui::Button("Don't Save")) {
            _closeConfirmation = CloseConfirmation::Discard;
        }

        ImGui::SameLine();

        if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            cancelClose();
        }

        if (_closeConfirmation != CloseConfirmation::Asking) {
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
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

        delete _processedImageDisplay;
        _processedImageDisplay = nullptr;

        ImGui_ImplVulkan_RemoveTexture(_imageDescriptorSet);
        _imageDescriptorSet = VK_NULL_HANDLE;

        ImGui_ImplVulkan_RemoveTexture(_displayDescriptorSet);
        _displayDescriptorSet = VK_NULL_HANDLE;

        _savedFilePath.clear();
    }

    ++_documentIndex;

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
            _documentPath = filepath;
            _documentSettings = io::Image::load_settings(filepath);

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


void GUI::saveDocument(const std::filesystem::path& filepath)
{
    // One save at a time: they could write the same file.
    if (_saving || !documentReady()) {
        return;
    }

    const std::string ext = io::lowercaseExtension(filepath);

    if (ext != ".exr" && ext != ".tiff" && ext != ".tif") {
        setErrorMessage("The image is saved with its settings in TIFF or EXR format.\nUse Export for the other formats.");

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

    std::thread([this, save]() mutable {
        BackgroundTaskGuard guard{ _backgroundTasks };

        // The file is written aside then moved in place: a failure never
        // damages an existing file, which may be the original capture.
        std::filesystem::path temporaryPath = save.filepath;
        temporaryPath += ".tmp";

        try {
            std::vector<float> rgb;
            std::vector<float> z;
            uint32_t width = 0;
            uint32_t height = 0;

            {
                std::scoped_lock lock(_documentMutex);

                rgb = downloadImage(_pDocument->imageRGB());
                z = _pDocument->zbuffer();
                width  = _pDocument->width();
                height = _pDocument->height();
            }

            const std::string settings = serializeSettings(save.settings, SettingsScope::All);

            if (io::lowercaseExtension(save.filepath) == ".exr") {
                io::Image::save_exr(temporaryPath, rgb, z, width, height, settings);
            }
            else {
                io::Image::save_tiff(temporaryPath, rgb, z, width, height, settings);
            }

            std::filesystem::rename(temporaryPath, save.filepath);
            save.success = true;
        }
        catch (const std::exception& e) {
            std::error_code error;
            std::filesystem::remove(temporaryPath, error);

            setErrorMessage("Failed to save image: " + std::string(e.what()));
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
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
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


void GUI::exportDocument(std::filesystem::path filepath)
{
    // The extension decides of the format of the file: append the one of the
    // chosen format unless the file already has it.
    const std::string ext = io::lowercaseExtension(filepath);
    const std::string pattern = exportFilters[_exportFormat].pattern;

    if (ext.size() < 2 || (";" + pattern + ";").find(";" + ext.substr(1) + ";") == std::string::npos) {
        filepath += "." + pattern.substr(0, pattern.find(';'));
    }

    if (exportsHDR()) {
        exportHDR(filepath);
    }
    else {
        io::ExportOptions options = _exportOptions;
        options.longEdge = _exportResize ? (uint32_t)_exportLongEdge : 0;

        exportLDR(filepath, options);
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
