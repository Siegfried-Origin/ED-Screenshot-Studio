#include <app/GUI.h>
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
#include <cmath>
#include <sstream>
#include <thread>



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

    //const std::filesystem::path testImage = "C:\\samples\\test.tiff";
    //openDocument(testImage);
}


GUI::~GUI()
{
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

    ImGuiIO& io = ImGui::GetIO();

    beginMainWindow();
    menuBar();

    // Host a dockspace inside the main window so the image viewer and any
    // future panels can be docked around each other.
    const ImGuiID dockSpaceId = ImGui::GetID("MainDockSpace");
    ImGui::DockSpace(dockSpaceId);

    // On first launch (no saved ImGui settings) dock the viewer into the
    // main area of the dockspace and the controls panel to its left.
    if (!_dockLayoutInitialized) {
        _dockLayoutInitialized = true;

        if (ImGui::DockBuilderGetNode(dockSpaceId) == nullptr) {
            ImGui::DockBuilderRemoveNode(dockSpaceId);
            ImGui::DockBuilderAddNode(dockSpaceId, ImGuiDockNodeFlags_DockSpace);
            ImGui::DockBuilderSetNodeSize(dockSpaceId, ImGui::GetMainViewport()->Size);

            // Split off a left column for the controls; the remainder holds
            // the viewer.
            ImGuiID viewerNode = dockSpaceId;
            const ImGuiID controlsNode = ImGui::DockBuilderSplitNode(
                viewerNode, ImGuiDir_Left, 0.25f, nullptr, &viewerNode);

            ImGui::DockBuilderDockWindow("Controls", controlsNode);
            ImGui::DockBuilderDockWindow("Viewer", viewerNode);
            ImGui::DockBuilderFinish(dockSpaceId);
        }
    }

    controlsPanel();

    if (hasImage) {
        imageViewer();
    }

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
        std::unique_lock<std::mutex> lockQueue(_queueMutexes[Queue::Transfer]);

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

    // Reset access for processed imags
    _processedImageHDR->resetImageAccess();
    _processedImageLDR->resetImageAccess();

    _imageProcessingRenderer->cmdRender(
        commandBuffer,
        *_processedImageHDR,
        *_processedImageLDR
    );

    _processedImageLDR->cmdBarrierTransition(
        commandBuffer,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        VK_ACCESS_SHADER_READ_BIT,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
    );

    return true;
}


void GUI::beginMainWindow()
{
    ImGuiViewport* pViewport = ImGui::GetMainViewport();

    if (borderlessWindow()) {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
        // Keep the fullscreen title bar square so its corners align with the
        // square OS window edges, while other windows keep their rounding.
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);

        ImGui::SetNextWindowSize(ImVec2(pViewport->Size.x, _titlebarHeight));
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::Begin("Title", nullptr,
            ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoDecoration);

        ImGui::SetScrollY(0.0f);
        ImGui::SetScrollX(0.0f);

        const ImGuiStyle& style = ImGui::GetStyle();
        const float titleMarginLeft = 8.f;
        const float buttonWidth = _buttonWidth;
        const ImVec2 buttonSize(buttonWidth, _titlebarHeight);

        // Center title vertically
        ImGui::PushFont(NULL, style.FontSizeBase * 1.2f);
        ImGui::SetCursorPos(ImVec2(titleMarginLeft, .5f * (_titlebarHeight - ImGui::GetFontSize())));
        ImGui::Text("%s", APP_NAME_STR);
        ImGui::PopFont();

        // Minimize & Resize buttons
        ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(255, 255, 255, 20));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(255, 255, 255, 50));
        {
            ImGui::SetCursorPos(ImVec2(pViewport->Size.x - 3 * buttonWidth, 0.));
            if (ImGui::Button(ICON_MD_MINIMIZE, buttonSize)) { minimizeWindow(); }

            ImGui::SetCursorPos(ImVec2(pViewport->Size.x - 2 * buttonWidth, 0.));
            if (ImGui::Button(ICON_MD_CHECK_BOX_OUTLINE_BLANK, buttonSize)) { maximizeRestoreWindow(); }
        }
        ImGui::PopStyleColor(3);

        // Close button
        ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(255, 0, 0, 125));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(255, 50, 50, 200));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(255, 0, 0, 255));
        {
            ImGui::SetCursorPos(ImVec2(pViewport->Size.x - buttonWidth, 0.));
            if (ImGui::Button(ICON_MD_CLOSE, buttonSize)) { quit(); }
        }
        ImGui::PopStyleColor(3);

        // Title separator
        ImU32 col = ImGui::GetColorU32(ImGuiCol_Separator);

        ImGui::GetWindowDrawList()->AddLine(
            ImVec2(0, _titlebarHeight),
            ImVec2(pViewport->Size.x, _titlebarHeight),
            col, 1.0f
        );

        ImGui::End();
        ImGui::PopStyleVar(4);

        ImGui::SetNextWindowSize(ImVec2(pViewport->Size.x, pViewport->Size.y - _titlebarHeight));
        ImGui::SetNextWindowPos(ImVec2(0, _titlebarHeight));
    }
    else {
        ImGui::SetNextWindowSize(pViewport->Size);
        ImGui::SetNextWindowPos(ImVec2(0, 0));
    }

    // The Main window fills the whole viewport, so keep it square.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::Begin("Main", nullptr,
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_MenuBar |
        ImGuiWindowFlags_NoResize);
    ImGui::PopStyleVar(2);
}


void GUI::endMainWindow()
{
    ImGui::End();
}


void GUI::menuBar()
{
    if (ImGui::BeginMenuBar()) {
        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("Open...",      "Ctrl+O"))                                  { requestOpenFile(); }
            if (ImGui::MenuItem("Save",         "Ctrl+S",       nullptr, _documentLoaded))  { requestSaveFile(); }
            if (ImGui::MenuItem("Save As...",   "Ctrl+Shift+S", nullptr, _documentLoaded))  { requestSaveAsFile(); }
            ImGui::Separator();
            if (ImGui::MenuItem("Exit", "Alt+F4")) { quit(); }
            ImGui::EndMenu();
        }
        ImGui::EndMenuBar();
    }
}


void GUI::controlsPanel()
{
    if (ImGui::Begin("Controls")) {
        //ImGui::SeparatorText("Tonemap");

        if (ImGui::SliderFloat("Exposure",      &_exposure,     -8.0f, 8.0f))   { _imageProcessingRenderer->setExposure(_exposure); }
        if (ImGui::SliderFloat("Contrast",      &_contrast,     -1.0f, 1.0f))   { _imageProcessingRenderer->setContrast(_contrast); }

        ImGui::SeparatorText("Tone");

        if (ImGui::SliderFloat("Highlights",    &_highlights,   -1.0f, 1.0f))   { _imageProcessingRenderer->setHighlights(_highlights); }
        if (ImGui::SliderFloat("Shadows",       &_shadows,      -1.0f, 1.0f))   { _imageProcessingRenderer->setShadows(_shadows); }
        if (ImGui::SliderFloat("White",         &_white,         0.55f, 3.0f))  { _imageProcessingRenderer->setWhite(_white); }
        if (ImGui::SliderFloat("Black",         &_black,        -3.0f, 0.45f))  { _imageProcessingRenderer->setBlack(_black); }

        ImGui::SeparatorText("Color");

        if (ImGui::SliderFloat("Clarity",       &_clarity,      -1.0f, 1.0f))   { _imageProcessingRenderer->setClarity(_clarity); }
        if (ImGui::SliderFloat("Vibrance",      &_vibrance,     -1.0f, 1.0f))   { _imageProcessingRenderer->setVibrance(_vibrance); }
        if (ImGui::SliderFloat("Saturation",    &_saturation,   -1.0f, 1.0f))   { _imageProcessingRenderer->setSaturation(_saturation); }

        ImGui::Separator();

        if (ImGui::SliderFloat("Gamma",         &_gamma,         0.1f, 4.0f))   { _imageProcessingRenderer->setGamma(_gamma); }

        ImGui::SeparatorText("Effects");

        if (ImGui::SliderFloat("Bloom Factor", &_bloomMix,      0.0f, 0.2f))    { _imageProcessingRenderer->setBloomMix(_bloomMix); }
        if (ImGui::Checkbox("SMAA",            &_smaaEnabled))                  { _imageProcessingRenderer->setSMAAEnabled(_smaaEnabled); }
#if 0 // SMAA tuning, debug only
        ImGui::BeginDisabled(!_smaaEnabled);
        if (ImGui::SliderFloat("SMAA Threshold", &_smaaThreshold, 0.01f, 0.2f, "%.3f")) { _imageProcessingRenderer->setSMAAThreshold(_smaaThreshold); }
        if (ImGui::SliderFloat("SMAA Corner Rounding", &_smaaCornerRounding, 0.0f, 100.0f, "%.0f")) { _imageProcessingRenderer->setSMAACornerRounding(_smaaCornerRounding); }
        ImGui::BeginDisabled(!_imageProcessingRenderer->smaaUsesDepth());
        if (ImGui::SliderFloat("SMAA Depth Threshold", &_smaaPredicationThreshold, 0.001f, 0.1f, "%.3f", ImGuiSliderFlags_Logarithmic)) { _imageProcessingRenderer->setSMAAPredicationThreshold(_smaaPredicationThreshold); }
        ImGui::EndDisabled();
        ImGui::EndDisabled();
#endif
    }

    ImGui::End();
}


void GUI::imageViewer()
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    const bool open = ImGui::Begin("Viewer");
    ImGui::PopStyleVar();

    if (open) {
        const ImVec2 canvasPos  = ImGui::GetCursorScreenPos();
        const ImVec2 canvasSize = ImGui::GetContentRegionAvail();

        const float imageWidth  = (float)_pDocument->imageRGB().width();
        const float imageHeight = (float)_pDocument->imageRGB().height();

        const bool canvasValid = canvasSize.x > 0.0f && canvasSize.y > 0.0f;

        auto fitToCanvas = [&]() {
            const float fitZoom = std::min(
                canvasSize.x / imageWidth,
                canvasSize.y / imageHeight
            );

            _viewZoom = fitZoom;
            _viewOffset = ImVec2(
                0.5f * (canvasSize.x - imageWidth * fitZoom),
                0.5f * (canvasSize.y - imageHeight * fitZoom)
            );
        };

        if (canvasValid) {
            if (!_viewInitialized) {
                // First display: fit the image to the available area while
                // keeping aspect ratio and center it.
                fitToCanvas();
                _viewInitialized = true;
            }
            else if (canvasSize.x != _prevCanvasSize.x ||
                     canvasSize.y != _prevCanvasSize.y) {
                // The window (canvas) was resized.
                if (_viewFitting) {
                    // Keep fitting the viewport upon resize.
                    fitToCanvas();
                }
                else {
                    // Preserve the same viewport: keep the image-space point
                    // that was at the canvas center anchored to the new
                    // canvas center.
                    _viewOffset.x += 0.5f * (canvasSize.x - _prevCanvasSize.x);
                    _viewOffset.y += 0.5f * (canvasSize.y - _prevCanvasSize.y);
                }
            }

            _prevCanvasSize = canvasSize;
        }

        // Invisible button captures interaction over the whole canvas and
        // clips drawing to its bounds.
        ImGui::InvisibleButton(
            "ViewerCanvas",
            canvasSize,
            ImGuiButtonFlags_MouseButtonLeft
        );

        const bool hovered = ImGui::IsItemHovered();
        const ImGuiIO& io = ImGui::GetIO();

        // Pan: translate the offset by the raw mouse delta so the pixel under
        // the cursor stays exactly under the cursor while dragging.
        if (ImGui::IsItemActive() &&
            ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            _viewOffset.x += io.MouseDelta.x;
            _viewOffset.y += io.MouseDelta.y;
            _viewFitting = false;
        }

        // Zoom: scale about the cursor so the pointed pixel remains fixed.
        if (hovered && io.MouseWheel != 0.0f) {
            // Lower bound so the image's largest dimension never shrinks
            // below _viewMinImageSize on screen.
            const float minZoom =
                _viewMinImageSize / std::max(imageWidth, imageHeight);

            const float requestedZoom = _viewZoom * powf(1.1f, io.MouseWheel);
            const float newZoom = std::clamp(
                requestedZoom,
                std::min(minZoom, _viewMaxZoom),
                _viewMaxZoom
            );

            // Effective factor after clamping, so the pointed pixel stays
            // fixed even when the zoom hits a bound.
            const float zoomFactor = newZoom / _viewZoom;

            // Cursor position within the canvas.
            const ImVec2 cursor(
                io.MousePos.x - canvasPos.x,
                io.MousePos.y - canvasPos.y
            );

            // Keep the image-space point under the cursor invariant:
            // offset' = cursor - (cursor - offset) * (newZoom / oldZoom)
            _viewOffset.x = cursor.x - (cursor.x - _viewOffset.x) * zoomFactor;
            _viewOffset.y = cursor.y - (cursor.y - _viewOffset.y) * zoomFactor;

            _viewZoom = newZoom;
            _viewFitting = false;
        }

        // Keep the image within the canvas and the zoom within bounds. This
        // also corrects the view after a window resize.
        clampView(canvasSize, imageWidth, imageHeight);

        // Draw the image at the current pan/zoom, clipped to the canvas.
        const ImVec2 imageMin(
            canvasPos.x + _viewOffset.x,
            canvasPos.y + _viewOffset.y
        );
        const ImVec2 imageMax(
            imageMin.x + imageWidth * _viewZoom,
            imageMin.y + imageHeight * _viewZoom
        );

        ImDrawList* drawList = ImGui::GetWindowDrawList();
        drawList->PushClipRect(
            canvasPos,
            ImVec2(canvasPos.x + canvasSize.x, canvasPos.y + canvasSize.y),
            true
        );
        drawList->AddImage(
            (ImTextureID)_imageDescriptorSet,
            imageMin,
            imageMax
        );
        drawList->PopClipRect();
    }

    ImGui::End();
}


void GUI::clampView(
    const ImVec2& canvasSize,
    float imageWidth,
    float imageHeight)
{
    if (canvasSize.x <= 0.0f || canvasSize.y <= 0.0f) {
        return;
    }

    // Clamp the zoom so a single image pixel is at most _viewMaxZoom screen
    // pixels, and the largest image dimension is at least _viewMinImageSize
    // screen pixels.
    const float minZoom =
        _viewMinImageSize / std::max(imageWidth, imageHeight);

    _viewZoom = std::clamp(
        _viewZoom,
        std::min(minZoom, _viewMaxZoom),
        _viewMaxZoom
    );

    // Constrain the offset so no image border leaves its corresponding
    // canvas side. Per axis:
    // - If the image is larger than the canvas, the offset must stay within
    //   [canvas - imageSize, 0] (borders pinned outside the visible area).
    // - If the image is smaller, it is kept fully inside [0, canvas - size].
    auto clampAxis = [](float offset, float imageSize, float canvasSize) {
        const float minOffset = std::min(0.0f, canvasSize - imageSize);
        const float maxOffset = std::max(0.0f, canvasSize - imageSize);
        return std::clamp(offset, minOffset, maxOffset);
    };

    _viewOffset.x = clampAxis(
        _viewOffset.x, imageWidth * _viewZoom, canvasSize.x);
    _viewOffset.y = clampAxis(
        _viewOffset.y, imageHeight * _viewZoom, canvasSize.y);
}


void GUI::eventFileDropped(const std::filesystem::path& filepath)
{
    std::string ext = filepath.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

    if (ext == ".tiff" || ext == ".exr") {
        try {
            openDocument(filepath);
        }
        catch (const std::exception& e) {
            //std::cerr << "Failed to load image: " << e.what() << std::endl;
        }
    }
}


void GUI::eventOpenFile(SDL_Window* parent)
{
    // Open file dialog
    SDL_DialogFileFilter filters[] = {
        { "TIFF", "tiff" },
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


void SDLCALL GUI::onFileOpen(
    void* userdata,
    const char* const* filelist,
    int filter)
{
    if (!userdata || !filelist || !filelist[0]) {
        return;
    }

    GUI* pGUI = static_cast<GUI*>(userdata);
    pGUI->openDocument(std::filesystem::path(filelist[0]));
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

    std::filesystem::path filepath(filelist[0]);

    if (filepath.extension().empty()) {
        // Append the default extension for the selected filter.
        if (filter >= 0 && filter < SDL_arraysize(saveFilters)) {
            filepath += "." + std::string(saveFilters[filter].pattern);
        }
    }

    pGUI->exportAs(filepath);
}


void GUI::openDocument(const std::filesystem::path& filepath)
{
    if (_pDocument) {
        std::scoped_lock lock(_documentMutex);
        _documentLoaded = false;

        {
            std::scoped_lock lockGfx(_queueMutexes[Queue::Graphics]);
            std::scoped_lock lockTransfer(_queueMutexes[Queue::Transfer]);

            const VkFence waitFences[] = { _fences[Queue::Transfer], _fences[Queue::Graphics] };

            VK_THROW_IF_FAILED(vkWaitForFences(
                device().device(),
                C_ARRAY_SIZE(waitFences), waitFences,
                VK_TRUE,
                UINT64_MAX)
            );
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
    try {
        std::thread([this, filepath]() {
            std::scoped_lock lock(_documentMutex);
            _documentLoaded = false;

            // Wait for the graphics queue to finish, the next frame will not use
            // the image until loaded
            {
                for(;;) {
                    std::scoped_lock lock(_queueMutexes[Queue::Graphics]);
                    VkResult graphicsFenceStatus = vkWaitForFences(device().device(), 1, &_fences[Queue::Graphics], VK_TRUE, 0);

                    if (graphicsFenceStatus == VK_SUCCESS) {
                        break;
                    }

                    std::this_thread::yield();
                }
            }

            {
                std::scoped_lock lock(_queueMutexes[Queue::Transfer]);

                _pDocument = new Document(
                    device(),
                    _commandBuffers[Queue::Transfer],
                    _fences[Queue::Transfer],
                    device().queue(Queue::Transfer),
                    filepath
                );

                _imageProcessingRenderer->setDocument(
                    _commandBuffers[Queue::Transfer],
                    _fences[Queue::Transfer],
                    device().queue(Queue::Transfer),
                    *_pDocument
                );
            }

            // Initialize the control values from the renderer's current parameters.
            _exposure   = _imageProcessingRenderer->exposure();
            _contrast   = _imageProcessingRenderer->contrast();
            _highlights = _imageProcessingRenderer->highlights();
            _shadows    = _imageProcessingRenderer->shadows();
            _white      = _imageProcessingRenderer->white();
            _black      = _imageProcessingRenderer->black();
            _clarity    = _imageProcessingRenderer->clarity();
            _vibrance   = _imageProcessingRenderer->vibrance();
            _saturation = _imageProcessingRenderer->saturation();
            _gamma      = _imageProcessingRenderer->gamma();

            _bloomMix   = _imageProcessingRenderer->bloomMix();
            _smaaEnabled = _imageProcessingRenderer->smaaEnabled();
            _smaaThreshold = _imageProcessingRenderer->smaaThreshold();
            _smaaPredicationThreshold = _imageProcessingRenderer->smaaPredicationThreshold();
            _smaaCornerRounding = _imageProcessingRenderer->smaaCornerRounding();

            _hasSavedFilePath = false;
            _savedFilePath = "";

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
                VK_FORMAT_R8G8B8A8_UNORM,
                _pDocument->imageRGB().width(),
                _pDocument->imageRGB().height()
            );

            _imageDescriptorSet = ImGui_ImplVulkan_AddTexture(
                _processedImageLDR->imageView(),
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
            );

            _viewInitialized = false;
            _documentLoaded = true;
        }).detach();
    }
    catch (const std::exception& e) {
        _hasErrorMessage = true;
        _errorMessage = "Failed to load image: " + std::string(e.what());
    }
}


void GUI::exportAs(const std::filesystem::path& filepath)
{
    if (filepath.extension() == ".png" ||
        filepath.extension() == ".jpg" ||
        filepath.extension() == ".jpeg" ||
        filepath.extension() == ".bmp" ||
        filepath.extension() == ".tga")
    {
        _hasSavedFilePath = true;
        _savedFilePath = filepath;
        exportLDR(filepath);
    }
    else if (
        filepath.extension() == ".exr" ||
        filepath.extension() == ".tiff")
    {
        _hasSavedFilePath = true;
        _savedFilePath = filepath;
        exportHDR(filepath);
    }
}


void GUI::exportLDR(const std::filesystem::path& filepath)
{
    std::thread([this, filepath]() {
        std::scoped_lock lock(_documentMutex);

        if (!_documentLoaded || !_processedImageLDR) {
            return;
        }

        // Wait for the graphics queue to finish
        {
            for (;;) {
                std::scoped_lock lock(_queueMutexes[Queue::Graphics]);
                VkResult graphicsFenceStatus = vkWaitForFences(device().device(), 1, &_fences[Queue::Graphics], VK_TRUE, 0);

                if (graphicsFenceStatus == VK_SUCCESS) {
                    break;
                }

                std::this_thread::yield();
            }
        }
        
        // Transfer image to CPU
        std::vector<uint8_t> imageData(_processedImageLDR->width() * _processedImageLDR->height() * 4);

        {
            std::scoped_lock lock(_queueMutexes[Queue::Transfer]);

            vkWaitForFences(device().device(), 1, &_fences[Queue::Transfer], VK_TRUE, UINT64_MAX);
            vkResetFences(device().device(), 1, &_fences[Queue::Transfer]);

            _processedImageLDR->resetImageAccess();

            GPU::Buffer transferBuffer(
                device(),
                _processedImageLDR->width() * _processedImageLDR->height() * 4,
                VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
            );

            const VkCommandBufferBeginInfo beginInfo = {
                VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr
            };

            vkBeginCommandBuffer(_commandBuffers[Queue::Transfer], &beginInfo);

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

            vkEndCommandBuffer(_commandBuffers[Queue::Transfer]);

            const VkSubmitInfo submitInfo = {
                VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr,
                0, nullptr, nullptr,                                                // waitSemaphoreCount, pWaitSemaphores, pWaitDstStageMask
                1, &_commandBuffers[Queue::Transfer],                               // commandBufferCount, pCommandBuffers
                0, nullptr                                                          // signalSemaphoreCount, pSignalSemaphores
            };

            vkQueueSubmit(device().queue(Queue::Transfer), 1, &submitInfo, _fences[Queue::Transfer]);

            vkWaitForFences(device().device(), 1, &_fences[Queue::Transfer], VK_TRUE, UINT64_MAX);

            transferBuffer.bind();
            const uint8_t* mappedData = static_cast<const uint8_t*>(transferBuffer.mappedMemory());
            std::memcpy(imageData.data(), mappedData, imageData.size());
        }

        // Save image to disk
        try {
            io::Image::save_image_ldr(
                filepath,
                imageData,
                _processedImageLDR->width(),
                _processedImageLDR->height()
            );
        }
        catch (const std::exception& e) {
            _hasErrorMessage = true;
            _errorMessage = "Failed to save image: " + std::string(e.what());
        }
    }).detach();
}


void GUI::exportHDR(const std::filesystem::path& filepath)
{
    std::thread([this, filepath]() {
        std::scoped_lock lock(_documentMutex);

        if (!_documentLoaded || !_processedImageLDR) {
            return;
        }

        // Wait for the graphics queue to finish
        {
            for (;;) {
                std::scoped_lock lock(_queueMutexes[Queue::Graphics]);
                VkResult graphicsFenceStatus = vkWaitForFences(device().device(), 1, &_fences[Queue::Graphics], VK_TRUE, 0);

                if (graphicsFenceStatus == VK_SUCCESS) {
                    break;
                }

                std::this_thread::yield();
            }
        }

        // Transfer image to CPU
        std::vector<float> imageDataRGB(_processedImageHDR->width() * _processedImageHDR->height() * 4);
        std::vector<float> imageDataZ  (_processedImageHDR->width() * _processedImageHDR->height());

        {
            std::scoped_lock lock(_queueMutexes[Queue::Transfer]);

            vkWaitForFences(device().device(), 1, &_fences[Queue::Transfer], VK_TRUE, UINT64_MAX);
            vkResetFences(device().device(), 1, &_fences[Queue::Transfer]);

            _processedImageHDR->resetImageAccess();

            GPU::Buffer transferBuffer(
                device(),
                _processedImageHDR->width() * _processedImageHDR->height() * 4 * sizeof(float),
                VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
            );

            const VkCommandBufferBeginInfo beginInfo = {
                VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
                VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr
            };

            vkBeginCommandBuffer(_commandBuffers[Queue::Transfer], &beginInfo);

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

            vkEndCommandBuffer(_commandBuffers[Queue::Transfer]);

            const VkSubmitInfo submitInfo = {
                VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr,
                0, nullptr, nullptr,                                                // waitSemaphoreCount, pWaitSemaphores, pWaitDstStageMask
                1, &_commandBuffers[Queue::Transfer],                               // commandBufferCount, pCommandBuffers
                0, nullptr                                                          // signalSemaphoreCount, pSignalSemaphores
            };

            vkQueueSubmit(device().queue(Queue::Transfer), 1, &submitInfo, _fences[Queue::Transfer]);

            vkWaitForFences(device().device(), 1, &_fences[Queue::Transfer], VK_TRUE, UINT64_MAX);

            transferBuffer.bind();
            const uint8_t* mappedData = static_cast<const uint8_t*>(transferBuffer.mappedMemory());
            std::memcpy(imageDataRGB.data(), mappedData, imageDataRGB.size() * sizeof(float));
        }

        // Save image to disk
        try {
            if (filepath.extension() == ".exr") {
                io::Image::save_exr(
                    filepath,
                    imageDataRGB,
                    imageDataZ,
                    _processedImageHDR->width(),
                    _processedImageHDR->height()
                );
            }
            else if (filepath.extension() == ".tiff") {
                io::Image::save_tiff(
                    filepath,
                    imageDataRGB,
                    imageDataZ,
                    _processedImageHDR->width(),
                    _processedImageHDR->height()
                );
            }
            else {
                throw std::runtime_error("Unsupported file extension for HDR export.");
            }
        }
        catch (const std::exception& e) {
            _hasErrorMessage = true;
            _errorMessage = "Failed to save image: " + std::string(e.what());
        }
    }).detach();
}
