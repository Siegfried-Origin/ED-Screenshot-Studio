#include <app/GUIBase.h>
#include <app/BorderlessWindow.h>
#include <app/Preferences.h>

#include <fonts/icons.h>
#include <fonts/inter.h>
#include <fonts/IconsMaterialDesign.h>
#include <resources/icon.png.h>

#include <vkutils/util.h>

#include <SDL3/SDL_vulkan.h>
#include <imgui_internal.h>
#include <backends/imgui_impl_sdl3.h>
#include <backends/imgui_impl_vulkan.h>

#include <cstring>
#include <sstream>
#include <stdexcept>
#include <utility>

#include <config.h>


namespace {

// On Windows, SDL uses the icon of the executable, which has all the sizes. Not
// worth a failure elsewhere: some systems have no icon for the windows.
void setWindowIcon([[maybe_unused]] SDL_Window* window)
{
#ifndef WIN32
    if (SDL_Surface* icon = SDL_LoadPNG_IO(SDL_IOFromConstMem(ICON_PNG, sizeof(ICON_PNG)), true)) {
        SDL_SetWindowIcon(window, icon);
        SDL_DestroySurface(icon);
    }
#endif
}

} // namespace


GUIBase::GUIBase()
    : _updateChecker([this]() { wakeUp(); })
{
    createSDL();
    createVulkan();
    createImGui();
}


GUIBase::~GUIBase()
{
    // It must not wake up the main loop once SDL is closed.
    _updateChecker.cancel();

    destroyImGui();
    destroyVulkan();
    destroySDL();
}


void GUIBase::run()
{
    SDL_Event event;

    SDL_AddEventWatch(sdlEventWatch, this);

    while (!_quit) {
        // Nothing to draw while minimized: sleep until the next event instead
        // of spinning on a swapchain that cannot be acquired.
        if (SDL_GetWindowFlags(_window) & SDL_WINDOW_MINIMIZED) {
            SDL_WaitEvent(nullptr);
        }
        else {
            waitWhileIdle();
        }

        if (_requestResize) {
            onWindowResized();
        }

        while (SDL_PollEvent(&event)) {
            _lastActivityNS = SDL_GetTicksNS();

            switch (event.type) {
                case SDL_EVENT_QUIT:
                    quit();
                    break;
                case SDL_EVENT_DROP_FILE:
                    // SDL strings are UTF-8
                    eventFileDropped(std::filesystem::u8path(event.drop.data));
                    break;
                case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
                    {
                        _displayScale = SDL_GetWindowDisplayScale(_window);
                        applyDisplayScale();
                    }
                    break;
                case SDL_EVENT_WINDOW_RESIZED:
                    _requestResize = true;

                    if (!(SDL_GetWindowFlags(_window) & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED))) {
                        _windowPlacement.width  = event.window.data1;
                        _windowPlacement.height = event.window.data2;
                    }
                    break;
                // The brightness of the SDR content is changed in the Windows
                // settings, without any event: check it when coming back.
                case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
                case SDL_EVENT_WINDOW_HDR_STATE_CHANGED:
                case SDL_EVENT_WINDOW_FOCUS_GAINED:
                    updateDisplayLuminance();
                    break;

                // Shortcuts, but behind a dialog which must be answered first
                case SDL_EVENT_KEY_DOWN:
                    if ((event.key.mod & SDL_KMOD_CTRL) && !event.key.repeat && !ImGui::GetTopMostPopupModal()) {
                        // Ctrl + O Open file dialog
                        if (event.key.key == SDLK_O) {
                            requestOpenFile();
                        }
                        // Ctrl + Shift + S Save As file
                        else if (event.key.key == SDLK_S &&
                                (event.key.mod & SDL_KMOD_SHIFT)) {
                            requestSaveAsFile();
                        }
                        // Ctrl + S Save file
                        else if (event.key.key == SDLK_S) {
                            requestSaveFile();
                        }
                    }
                    break;
            }

            ImGui_ImplSDL3_ProcessEvent(&event);

            // The keys of a shortcut may all be released before the end of a
            // slow frame: this frame must see it with its modifiers.
            if (event.type == SDL_EVENT_KEY_DOWN && (event.key.mod & SDL_KMOD_CTRL) && !event.key.repeat) {
                break;
            }
        }

        if (_liveResizeException) {
            std::rethrow_exception(std::exchange(_liveResizeException, nullptr));
        }

        // Trigger opening file dialog if requested
        if (_requestOpenFile) {
            _requestOpenFile = false;
            eventOpenFile(_window);
        }

        if (_requestSaveFile) {
            _requestSaveFile = false;
            eventSaveFile(_window);
        }

        if (_requestSaveAsFile) {
            _requestSaveAsFile = false;
            eventSaveAsFile(_window);
        }

        if (_requestExportFile) {
            _requestExportFile = false;
            eventExportFile(_window);
        }

        eventBeforeFrame();
        renderFrame();
    }

    SDL_RemoveEventWatch(sdlEventWatch, this);

    _windowPlacement.maximized = (SDL_GetWindowFlags(_window) & SDL_WINDOW_MAXIMIZED) != 0;
    _windowPlacement.save();
}


void GUIBase::waitWhileIdle()
{
    const Uint64 now = SDL_GetTicksNS();

    // The cursor of a text field blinks.
    if (_requestResize || isBusy() || ImGui::GetIO().WantTextInput) {
        _lastActivityNS = now;
    }

    if (now - _lastActivityNS >= IdleDelayNS) {
        SDL_WaitEventTimeout(nullptr, IdleFrameIntervalMS);
    }
}


void GUIBase::wakeUp()
{
    SDL_Event event;
    SDL_zero(event);
    event.type = _wakeUpEvent;

    SDL_PushEvent(&event);
}


void GUIBase::setHdrEnabled(bool enabled)
{
    if (enabled != _hdrEnabled) {
        _hdrEnabled = enabled;
        _requestResize = true;
    }
}


void GUIBase::updateDisplayLuminance()
{
    const DisplayLuminance luminance = queryDisplayLuminance(_window);

    if (luminance != _displayLuminance) {
        SDL_Log(
            "Display: %s, SDR white %.0f nits, peak %.0f nits",
            luminance.hdr ? "HDR" : "SDR", luminance.sdrWhite, luminance.peak
        );

        // The swapchain may need another format.
        _displayLuminance = luminance;
        _requestResize = true;
    }
}


void GUIBase::renderFrame()
{
    _inFrame = true;

    {
        std::scoped_lock lock(queueMutex(Queue::Graphics));
        VK_THROW_IF_FAILED(vkWaitForFences(device().device(), 1, &_fences[Queue::Graphics], VK_TRUE, UINT64_MAX));
    }

    // Acquire an image
    uint32_t iSwapchainImage = 0;
    VkSemaphore semaphoreImageAcquired = VK_NULL_HANDLE;
    VkSemaphore semaphoreTimeline = VK_NULL_HANDLE;
    uint64_t signalTimelineValue = 0;
    VkSemaphore semaphoreRenderReady = VK_NULL_HANDLE;

    VkResult acquireOk = _pSwapchain->acquireNextImage(
        &iSwapchainImage,
        &semaphoreImageAcquired,
        &semaphoreRenderReady,
        &semaphoreTimeline,
        &signalTimelineValue
    );

    if (acquireOk != VK_SUCCESS) {
        _requestResize = true;
        _inFrame = false;
        return;
    }

    {
        std::scoped_lock lock(queueMutex(Queue::Graphics));
        VK_THROW_IF_FAILED(vkResetFences(_pDevice->device(), 1, &_fences[Queue::Graphics]));
    }

    //if (_minimized) {
    //    SDL_Delay(100);
    //    continue;
    //}

    const VkCommandBufferBeginInfo commandBufferBeginInfo = {
        VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,   // sType, pNext
        VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr    // flags, pInheritanceInfo
    };

    VK_THROW_IF_FAILED(vkBeginCommandBuffer(_commandBuffers[Queue::Graphics], &commandBufferBeginInfo));

    ImGui_ImplVulkan_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();

    render(
        _commandBuffers[Queue::Graphics],
        _pSwapchain->image(iSwapchainImage),
        _pSwapchain->imageView(iSwapchainImage),
        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
    );

    ImGui::Render();
    ImGui::UpdatePlatformWindows();
    ImGui::RenderPlatformWindowsDefault();

    cmdRenderImGui(_commandBuffers[Queue::Graphics], iSwapchainImage);

    // No barrier needed in SDR: the render pass leaves the swapchain image in
    // its present layout (see createVulkanRenderPass()).
    if (_pHdrOutput) {
        _pHdrOutput->cmdRender(
            _commandBuffers[Queue::Graphics],
            _pSwapchain->image(iSwapchainImage),
            _pSwapchain->imageView(iSwapchainImage),
            _displayLuminance.sdrWhite
        );
    }

    // ------------------------------------------------------------------------
    // Submit command buffer
    // ------------------------------------------------------------------------

    VK_THROW_IF_FAILED(vkEndCommandBuffer(_commandBuffers[Queue::Graphics]));

    const VkPipelineStageFlags waitStage = {
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT
    };

    const VkSemaphore signalSemaphores[] = { semaphoreRenderReady, semaphoreTimeline };
    const uint64_t signalSemaphoreValues[] = { 0, signalTimelineValue };

    const VkTimelineSemaphoreSubmitInfo timelineInfo = {
        VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO, nullptr,  // sType, pNext
        0, nullptr,                                                 // pWaitSemaphoreValues
        C_ARRAY_SIZE(signalSemaphoreValues),                        // signalSemaphoreValueCount
        signalSemaphoreValues,                                      // pSignalSemaphoreValues
    };

    const VkSubmitInfo submitInfo = {
        VK_STRUCTURE_TYPE_SUBMIT_INFO, &timelineInfo,   // sType, pNext
        1, &semaphoreImageAcquired, &waitStage,         // waitSemaphores, pWaitDstStageMask
        1, &_commandBuffers[Queue::Graphics],           // commandBuffers
        C_ARRAY_SIZE(signalSemaphores),                 // signalSemaphoreCount
        signalSemaphores                                // signalSemaphores
    };

    {
        std::scoped_lock lock(queueMutex(Queue::Graphics));
        VK_THROW_IF_FAILED(vkQueueSubmit(_pDevice->queue(Queue::Graphics), 1, &submitInfo, _fences[Queue::Graphics]));
    }

    {
        std::scoped_lock lock(queueMutex(Queue::Graphics));
        _pSwapchain->present(_pDevice->queue(Queue::Graphics));
    }

    _inFrame = false;
}


void GUIBase::onLiveResize()
{
    if (_inFrame) {
        return;
    }

    int width, height;
    SDL_GetWindowSizeInPixels(_window, &width, &height);

    // Only redraw when the size changed: when the window is just moved, the
    // compositor keeps showing the last frame.
    if (width == _width && height == _height) {
        return;
    }

    const Uint64 now = SDL_GetTicksNS();

    if (now - _lastLiveResizeFrameNS < LiveResizeFrameIntervalNS) {
        return;
    }

    _lastLiveResizeFrameNS = now;

    onWindowResized();
    renderFrame();
}



void GUIBase::minimizeWindow()
{
    SDL_MinimizeWindow(_window);
}


void GUIBase::showWindow()
{
    if (SDL_GetWindowFlags(_window) & SDL_WINDOW_MINIMIZED) {
        SDL_RestoreWindow(_window);
    }

    SDL_RaiseWindow(_window);
}


void GUIBase::maximizeRestoreWindow()
{
    // Query the actual state: the OS may have changed it behind our back
    // (double-click on the caption, snapping, dragging a maximized window...)
    const bool isMaximized = (SDL_GetWindowFlags(_window) & SDL_WINDOW_MAXIMIZED) != 0;

    if (isMaximized) {
        SDL_RestoreWindow(_window);
    }
    else {
        SDL_MaximizeWindow(_window);
    }
}



void GUIBase::createSDL()
{
    // Before the initialization, which may already use the identifier.
    SDL_SetAppMetadata(APP_NAME_STR, APP_VERSION_STR, APP_IDENTIFIER_STR);

    // Init SDL
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::stringstream ss;
        ss << "Could not initialize SDL: " << SDL_GetError();
        throw std::runtime_error(ss.str());
    }

    _wakeUpEvent = SDL_RegisterEvents(1);

    if (_wakeUpEvent == 0) {
        throw std::runtime_error("Could not register an SDL event");
    }

    _windowPlacement = WindowPlacement::load();

    _window = SDL_CreateWindow(
        APP_NAME_STR,
        _windowPlacement.width, _windowPlacement.height,
        SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_BORDERLESS | SDL_WINDOW_HIGH_PIXEL_DENSITY
    );

    if (!_window) {
        std::stringstream ss;
        ss << "Could not create a window: " << SDL_GetError();
        throw std::runtime_error(ss.str());
    }

    setWindowIcon(_window);
    SDL_SetWindowHitTest(_window, sdlHitTest, this);

    // Do not cover the taskbar when maximized.
    fixBorderlessMaximize(_window);

    SDL_SetWindowPosition(_window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);

    if (_windowPlacement.maximized) {
        SDL_MaximizeWindow(_window);
    }

    // Get the actual window size (may be different from requested size due to DPI scaling)
    SDL_GetWindowSizeInPixels(_window, &_width, &_height);
    _displayScale = SDL_GetWindowDisplayScale(_window);
}


void GUIBase::destroySDL()
{
    if (_window) {
        SDL_DestroyWindow(_window);
        _window = nullptr;
    }

    SDL_Quit();
}


void GUIBase::createVulkan()
{
    createVulkanInstance();
    createVulkanDevice();
    createVulkanSwapchain();
    updateHdrOutput();
    createVulkanRenderPass();
    createVulkanFramebuffers();
    createVulkanCommandBuffers();
}


void GUIBase::destroyVulkan()
{
    destroyVulkanCommandBuffers();
    destroyVulkanFramebuffers();
    destroyVulkanRenderPass();
    destroyHdrOutput();
    destroyVulkanSwapchain();
    destroyVulkanDevice();
    destroyVulkanInstance();
}


void GUIBase::createVulkanInstance()
{
    // Query SDL for required Vulkan instance extensions
    uint32_t sdlINstsanceExtensionsCount = 0;
    const char* const* sdlInstanceExt = SDL_Vulkan_GetInstanceExtensions(&sdlINstsanceExtensionsCount);

    if (!sdlInstanceExt) {
        std::stringstream ss;
        ss << "Could not load required instance extensions: " << SDL_GetError();
        throw std::runtime_error(ss.str());
    }

    std::vector<const char*> enabledLayers;
    std::vector<const char*> instanceExtensions;

    for (uint32_t i = 0; i < sdlINstsanceExtensionsCount; i++) {
        instanceExtensions.push_back(sdlInstanceExt[i]);
    }

    // Gives access to the HDR formats of the swapchain
    if (GPU::Instance::supportsExtension(VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME)) {
        instanceExtensions.push_back(VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME);
    }

    // Activate validation layer in debug builds
#ifndef NDEBUG
    enabledLayers.push_back("VK_LAYER_KHRONOS_validation");
    SDL_Log("Enabling Vulkan validation layer");
    instanceExtensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
#endif // _DEBUG

    _pInstance = new GPU::Instance(enabledLayers, instanceExtensions);
}


void GUIBase::destroyVulkanInstance()
{
#ifndef NDEBUG
    PFN_vkDestroyDebugUtilsMessengerEXT vkDestroyDebugUtilsMessengerEXT =
        (PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(_pInstance->instance(), "vkDestroyDebugUtilsMessengerEXT");

    vkDestroyDebugUtilsMessengerEXT(_pInstance->instance(), _debugUtilsMessenger, nullptr);
#endif // _DEBUG
    SDL_Vulkan_DestroySurface(_pInstance->instance(), _surface, nullptr);

    delete _pInstance;
    _pInstance = nullptr;
}


void GUIBase::createVulkanDevice()
{
    // Redirect Vulkan validation layer messages to SDL Log
#ifndef NDEBUG
    const VkDebugUtilsMessengerCreateInfoEXT debugUtilsMessengerCreateInfo = {
        VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT, nullptr, 0,    // sType, pNext, flags
        //VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT |                     // messageSeverity
        //VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
        VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |                           // messageType
        VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
        VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,// |
        //VK_DEBUG_UTILS_MESSAGE_TYPE_DEVICE_ADDRESS_BINDING_BIT_EXT,
        GUIBase::debugCallback                                                  // pfnUserCallback
    };

    PFN_vkCreateDebugUtilsMessengerEXT vkCreateDebugUtilsMessengerEXT =
        (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(_pInstance->instance(), "vkCreateDebugUtilsMessengerEXT");

    VK_THROW_IF_FAILED(vkCreateDebugUtilsMessengerEXT(_pInstance->instance(), &debugUtilsMessengerCreateInfo, nullptr, &_debugUtilsMessenger));
    SDL_Log("Vulkan validation layers activated");
#endif // _DEBUG

    // Create Vulkan surface for SDL window
    if (!SDL_Vulkan_CreateSurface(_window, _pInstance->instance(), nullptr, &_surface)) {
        std::stringstream ss;
        ss << "Could not create a Vulkan surface: " << SDL_GetError();
        throw std::runtime_error(ss.str());
    }

    // Find suitable physical device and create logical device
    std::vector<const char*> deviceExtensions = {
        VK_KHR_SWAPCHAIN_EXTENSION_NAME,
        VK_KHR_16BIT_STORAGE_EXTENSION_NAME
    };

    std::vector<VkQueueFlags> queueFlags(Queue::Count);
    // The transfer queue is taken from the graphics family too: images are
    // shared between both queues without queue family ownership transfers.
    // It may be the very same VkQueue on GPUs exposing a single queue, see
    // queueMutex().
    queueFlags[Queue::Graphics] = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
    queueFlags[Queue::Transfer] = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;

    VkPhysicalDevice physicalDevice = _pInstance->findDevice(queueFlags, deviceExtensions, _surface);

    if (physicalDevice == VK_NULL_HANDLE) {
        std::stringstream ss;
        ss << "Could not find a suitable Vulkan device";
        throw std::runtime_error(ss.str());
    }

    // A small log to display the selected device
    VkPhysicalDeviceProperties physicalDeviceProperties;
    vkGetPhysicalDeviceProperties(physicalDevice, &physicalDeviceProperties);
    SDL_Log("Selected device: %s", physicalDeviceProperties.deviceName);
    _gpuName = physicalDeviceProperties.deviceName;

    void* features = GUIBase::allocRequiredFeatures();
    _pDevice = new GPU::Device(_pInstance->instance(), physicalDevice, queueFlags, deviceExtensions, features);
    freeRequiredFeatures(features);

    _pPipelineCache = new GPU::PipelineCache(*_pDevice, preferencesDirectory() / "pipeline_cache.bin");
}


std::mutex& GUIBase::queueMutex(Queue queue)
{
    if (_pDevice->queue(queue) == _pDevice->queue(Queue::Graphics)) {
        return _queueMutexes[Queue::Graphics];
    }

    return _queueMutexes[queue];
}


void GUIBase::destroyVulkanDevice()
{
    delete _pPipelineCache;
    _pPipelineCache = nullptr;

    delete _pDevice;
    _pDevice = nullptr;
}


void GUIBase::createVulkanSwapchain()
{
    updateDisplayLuminance();

    _pSwapchain = new GPU::Swapchain(*_pDevice, _surface, _width, _height, true);
}


void GUIBase::destroyVulkanSwapchain()
{
    delete _pSwapchain;
    _pSwapchain = nullptr;
}


void GUIBase::updateHdrOutput()
{
    if (!_pSwapchain->hdr()) {
        destroyHdrOutput();
        return;
    }

    if (!_pHdrOutput) {
        _pHdrOutput = new HDROutput(*_pDevice, *_pPipelineCache);
    }

    _pHdrOutput->resize(_pSwapchain->width(), _pSwapchain->height(), _pSwapchain->surfaceFormat());
}


void GUIBase::destroyHdrOutput()
{
    delete _pHdrOutput;
    _pHdrOutput = nullptr;
}


void GUIBase::createVulkanCommandBuffers()
{
    // Init Vulkan resources
    for (uint32_t iQueue = 0; iQueue < Queue::Count; iQueue++) {
        const VkCommandPoolCreateInfo commandPoolCreateInfo = {
            VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
            VK_COMMAND_POOL_CREATE_TRANSIENT_BIT | VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
            device().queueFamilyIdx(iQueue)
        };

        VK_THROW_IF_FAILED(vkCreateCommandPool(device().device(), &commandPoolCreateInfo, nullptr, &_commandPools[iQueue]));

        const VkCommandBufferAllocateInfo commandBufferAllocateInfo = {
            VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr,
            _commandPools[iQueue],
            VK_COMMAND_BUFFER_LEVEL_PRIMARY,
            1
        };

        VK_THROW_IF_FAILED(vkAllocateCommandBuffers(device().device(), &commandBufferAllocateInfo, &_commandBuffers[iQueue]));

        // Synchronization for command buffers
        const VkFenceCreateInfo fenceCreateInfo = {
            VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr,               // sType, pNext
            VK_FENCE_CREATE_SIGNALED_BIT                                // flags
        };

        VK_THROW_IF_FAILED(vkCreateFence(device().device(), &fenceCreateInfo, nullptr, &_fences[iQueue]));
    }
}


void GUIBase::destroyVulkanCommandBuffers()
{
    VK_THROW_IF_FAILED(vkWaitForFences(_pDevice->device(), _fences.size(), _fences.data(), VK_TRUE, UINT64_MAX));

    for (uint32_t iQueue = 0; iQueue < Queue::Count; iQueue++) {
        VK_THROW_IF_FAILED(vkQueueWaitIdle(_pDevice->queue(iQueue)));
    }

    for (uint32_t iQueue = 0; iQueue < Queue::Count; iQueue++) {
        vkDestroyFence(_pDevice->device(), _fences[iQueue], nullptr);
        vkDestroyCommandPool(_pDevice->device(), _commandPools[iQueue], nullptr);
    }
}


void GUIBase::createVulkanRenderPass()
{
    const VkAttachmentDescription attachmentDescription = {
        0,                                              // flags
        _pHdrOutput ? HDROutput::imageFormat() : _pSwapchain->format(), // format
        VK_SAMPLE_COUNT_1_BIT,                          // samples
        VK_ATTACHMENT_LOAD_OP_CLEAR,                    // loadOp
        VK_ATTACHMENT_STORE_OP_STORE,                   // storeOp
        VK_ATTACHMENT_LOAD_OP_DONT_CARE,                // stencilLoadOp
        VK_ATTACHMENT_STORE_OP_DONT_CARE,               // stencilStoreOp
        VK_IMAGE_LAYOUT_UNDEFINED,                      // initialLayout
        _pHdrOutput ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL : _pSwapchain->optimalLayout(), // finalLayout
    };

    const VkAttachmentReference colorReference = { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };

    const VkSubpassDescription subpassDescription = {
        0,                                              // flags
        VK_PIPELINE_BIND_POINT_GRAPHICS,                // pipelineBindPoint
        0, nullptr,                                     // pInputAttachments
        1, &colorReference,                             // pColorAttachments
        nullptr,                                        // pResolveAttachments
        nullptr,                                        // pDepthStencilAttachment
        0, nullptr                                      // preserveAttachmentCount
    };

    const VkSubpassDependency subpassDepency = {
        VK_SUBPASS_EXTERNAL, 0,                         // srcSubpass, dstSubpass
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,  // srcStageMask
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,  // dstStageMask
        VK_ACCESS_COLOR_ATTACHMENT_READ_BIT,            // srcAccessMask
        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,           // dstAccessMask
        0                                               // dependencyFlags
    };

    const VkRenderPassCreateInfo renderPassCreateInfo = {
        VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, nullptr, 0,      // sType, pNext, flags
        1, &attachmentDescription,                      // attachments
        1, &subpassDescription,                         // subpasses
        1, &subpassDepency                              // dependencies
    };

    VK_THROW_IF_FAILED(vkCreateRenderPass(_pDevice->device(), &renderPassCreateInfo, nullptr, &_renderPass));
}


void GUIBase::destroyVulkanRenderPass()
{
    vkDestroyRenderPass(_pDevice->device(), _renderPass, nullptr);
    _renderPass = VK_NULL_HANDLE;
}


void GUIBase::createVulkanFramebuffers()
{
    // The HDR output has a single image, for all the swapchain images.
    _framebuffers.resize(_pHdrOutput ? 1 : _pSwapchain->nSwapchainImages());

    for (uint32_t i = 0; i < _framebuffers.size(); i++) {
        const VkImageView attachments[] = {
            _pHdrOutput ? _pHdrOutput->image().imageView() : _pSwapchain->imageView(i)
        };

        const VkFramebufferCreateInfo framebufferCreateInfo = {
            VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, nullptr, 0,  // sType, pNext, flags
            _renderPass,                                            // renderPass
            C_ARRAY_SIZE(attachments), attachments,                 // attachmentCount, pAttachments
            _pSwapchain->width(), _pSwapchain->height(), 1          // width, height, layers
        };

        VK_THROW_IF_FAILED(vkCreateFramebuffer(_pDevice->device(), &framebufferCreateInfo, nullptr, &_framebuffers[i]));
    }
}


void GUIBase::destroyVulkanFramebuffers()
{
    for (uint32_t i = 0; i < _framebuffers.size(); i++) {
        vkDestroyFramebuffer(_pDevice->device(), _framebuffers[i], nullptr);
    }

    _framebuffers.clear();
}


void GUIBase::createImGui()
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO& io = ImGui::GetIO();

    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;     // Enable Keyboard Controls
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;      // Enable Gamepad Controls
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;         // Enable Docking
    //io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;       // Enable Multi-Viewport / Platform Windows

    _imguiIniPath = (preferencesDirectory() / "imgui.ini").u8string();
    io.IniFilename = _imguiIniPath.c_str();

    // Setup Dear ImGui style
    ImGui::StyleColorsDark();
    //ImGui::StyleColorsLight();
    ImGui_ImplSDL3_InitForVulkan(_window);

    ImGuiStyle& style = ImGui::GetStyle();
    style.FontSizeBase = 16.f;

    style.WindowRounding = 0.0f;
    style.Colors[ImGuiCol_WindowBg].w = 1.0f;

    resizeImGui();

    // Inter has its own glyphs in the Private Use Area (U+E000-U+E2DC) which
    // would take precedence over the merged Material icons: leave that area
    // to the icon font.
    static const ImWchar privateUseArea[] = { 0xE000, 0xF8FF, 0 };

    ImFontConfig interConfig;
    interConfig.GlyphExcludeRanges = privateUseArea;

    ImFont* font = io.Fonts->AddFontFromMemoryCompressedTTF(inter_compressed_data, inter_compressed_size, 0.0f, &interConfig);

    {
        ImGuiStyle* style = &ImGui::GetStyle();

        style->WindowPadding = ImVec2(8, 8);
        style->WindowRounding = 5.0f;
        style->FramePadding = ImVec2(5, 5);
        style->FrameRounding = 4.0f;
        style->ItemSpacing = ImVec2(12, 8);
        style->ItemInnerSpacing = ImVec2(8, 6);
        style->IndentSpacing = 25.0f;
        style->ScrollbarSize = 15.0f;
        style->ScrollbarRounding = 9.0f;
        style->GrabMinSize = 5.0f;
        style->GrabRounding = 3.0f;
        style->TabRounding = 4.0f;
        style->WindowMenuButtonPosition = ImGuiDir_None;

        // Dark theme with sober blue accents. The buttons are neutral: only the
        // main action, the active tools and the edited values are blue.
        const ImVec4 accent        = ImVec4(0.20f, 0.48f, 0.82f, 1.00f);
        const ImVec4 accentHovered = ImVec4(0.28f, 0.56f, 0.90f, 1.00f);

        style->Colors[ImGuiCol_Text] = ImVec4(0.86f, 0.86f, 0.86f, 1.00f);
        style->Colors[ImGuiCol_TextDisabled] = ImVec4(0.50f, 0.50f, 0.50f, 1.00f);
        style->Colors[ImGuiCol_WindowBg] = ImVec4(0.13f, 0.13f, 0.13f, 1.00f);
        style->Colors[ImGuiCol_ChildBg] = ImVec4(0.15f, 0.15f, 0.15f, 0.60f);
        style->Colors[ImGuiCol_PopupBg] = ImVec4(0.11f, 0.11f, 0.11f, 0.98f);
        style->Colors[ImGuiCol_Border] = ImVec4(0.28f, 0.28f, 0.28f, 0.55f);
        style->Colors[ImGuiCol_BorderShadow] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
        style->Colors[ImGuiCol_FrameBg] = ImVec4(0.22f, 0.22f, 0.22f, 1.00f);
        style->Colors[ImGuiCol_FrameBgHovered] = ImVec4(0.27f, 0.27f, 0.27f, 1.00f);
        style->Colors[ImGuiCol_FrameBgActive] = ImVec4(accent.x, accent.y, accent.z, 0.55f);
        style->Colors[ImGuiCol_TitleBg] = ImVec4(0.10f, 0.10f, 0.10f, 1.00f);
        style->Colors[ImGuiCol_TitleBgCollapsed] = ImVec4(0.10f, 0.10f, 0.10f, 0.75f);
        style->Colors[ImGuiCol_TitleBgActive] = ImVec4(0.16f, 0.16f, 0.16f, 1.00f);
        style->Colors[ImGuiCol_MenuBarBg] = ImVec4(0.15f, 0.15f, 0.15f, 1.00f);
        style->Colors[ImGuiCol_ScrollbarBg] = ImVec4(0.11f, 0.11f, 0.11f, 1.00f);
        style->Colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.30f, 0.30f, 0.30f, 1.00f);
        style->Colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.38f, 0.38f, 0.38f, 1.00f);
        style->Colors[ImGuiCol_ScrollbarGrabActive] = accent;
        //style->Colors[ImGuiCol_ComboBg] = ImVec4(0.20f, 0.20f, 0.20f, 1.00f);
        style->Colors[ImGuiCol_CheckMark] = accentHovered;
        style->Colors[ImGuiCol_SliderGrab] = accent;
        style->Colors[ImGuiCol_SliderGrabActive] = accentHovered;
        style->Colors[ImGuiCol_Button] = ImVec4(0.24f, 0.24f, 0.24f, 1.00f);
        style->Colors[ImGuiCol_ButtonHovered] = ImVec4(0.31f, 0.31f, 0.31f, 1.00f);
        style->Colors[ImGuiCol_ButtonActive] = ImVec4(0.36f, 0.36f, 0.36f, 1.00f);
        style->Colors[ImGuiCol_Header] = ImVec4(accent.x, accent.y, accent.z, 0.55f);
        style->Colors[ImGuiCol_HeaderHovered] = ImVec4(accent.x, accent.y, accent.z, 0.80f);
        style->Colors[ImGuiCol_HeaderActive] = accent;
        //style->Colors[ImGuiCol_Column] = ImVec4(0.28f, 0.28f, 0.28f, 0.55f);
        //style->Colors[ImGuiCol_ColumnHovered] = ImVec4(accent.x, accent.y, accent.z, 0.78f);
        //style->Colors[ImGuiCol_ColumnActive] = accent;
        style->Colors[ImGuiCol_Separator] = ImVec4(0.28f, 0.28f, 0.28f, 0.55f);
        style->Colors[ImGuiCol_SeparatorHovered] = ImVec4(accent.x, accent.y, accent.z, 0.78f);
        style->Colors[ImGuiCol_SeparatorActive] = accent;
        style->Colors[ImGuiCol_ResizeGrip] = ImVec4(0.28f, 0.28f, 0.28f, 0.25f);
        style->Colors[ImGuiCol_ResizeGripHovered] = ImVec4(accent.x, accent.y, accent.z, 0.78f);
        style->Colors[ImGuiCol_ResizeGripActive] = accent;
        style->Colors[ImGuiCol_Tab] = ImVec4(0.10f, 0.10f, 0.10f, 1.00f);
        style->Colors[ImGuiCol_TabHovered] = ImVec4(0.24f, 0.24f, 0.24f, 1.00f);
        style->Colors[ImGuiCol_TabActive] = ImVec4(0.13f, 0.13f, 0.13f, 1.00f);
        style->Colors[ImGuiCol_TabSelectedOverline] = accentHovered;
        style->Colors[ImGuiCol_TabUnfocused] = ImVec4(0.10f, 0.10f, 0.10f, 1.00f);
        style->Colors[ImGuiCol_TabUnfocusedActive] = ImVec4(0.13f, 0.13f, 0.13f, 1.00f);
        style->Colors[ImGuiCol_DockingPreview] = ImVec4(accent.x, accent.y, accent.z, 0.70f);
        style->Colors[ImGuiCol_DockingEmptyBg] = ImVec4(0.10f, 0.10f, 0.10f, 1.00f);
        style->Colors[ImGuiCol_PlotLines] = ImVec4(0.61f, 0.61f, 0.61f, 1.00f);
        style->Colors[ImGuiCol_PlotLinesHovered] = accentHovered;
        style->Colors[ImGuiCol_PlotHistogram] = ImVec4(0.61f, 0.61f, 0.61f, 1.00f);
        style->Colors[ImGuiCol_PlotHistogramHovered] = accentHovered;
        style->Colors[ImGuiCol_TextSelectedBg] = ImVec4(accent.x, accent.y, accent.z, 0.43f);
        style->Colors[ImGuiCol_NavHighlight] = accentHovered;
        style->Colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.05f, 0.05f, 0.05f, 0.60f);
    }

    _baseStyle = ImGui::GetStyle();
    applyDisplayScale();
}


void GUIBase::applyDisplayScale()
{
    ImGuiStyle& style = ImGui::GetStyle();

    style = _baseStyle;
    style.ScaleAllSizes(_displayScale);
    style.FontScaleDpi = _displayScale;
}


void GUIBase::resizeImGui()
{
    ImGuiIO& io = ImGui::GetIO();

    if (io.BackendRendererUserData != nullptr) {
        ImGui_ImplVulkan_Shutdown();
    }

    ImGui_ImplVulkan_InitInfo initInfo{
        GPU::Instance::API_VERSION,                     // ApiVersion
        _pInstance->instance(),                         // Instance
        _pDevice->physicalDevice(),                     // PhysicalDevice
        _pDevice->device(),                             // Device
        _pDevice->queueFamilyIdx(Queue::Graphics),      // QueueFamily
        _pDevice->queue(Queue::Graphics),               // Queue
        VK_NULL_HANDLE,                                 // DescriptorPool
        1024,                                           // DescriptorPoolSize
        _pSwapchain->minImages(),                       // MinImageCount
        _pSwapchain->nSwapchainImages(),                // ImageCount
        _pPipelineCache->pipelineCache(),               // PipelineCache
        imGuiPipelineInfo()                             // PipelineInfoMain
    };

    ImGui_ImplVulkan_Init(&initInfo);
}


ImGui_ImplVulkan_PipelineInfo GUIBase::imGuiPipelineInfo() const
{
    return {
        _renderPass,                                    // RenderPass
        0,                                              // Subpass
        VK_SAMPLE_COUNT_1_BIT                           // MSAASamples
    };
}


void GUIBase::cmdRenderImGui(VkCommandBuffer commandBuffer, uint32_t imageIndex)
{
    /*
    ImDrawData* draw_data = ImGui::GetDrawData();

    const VkRenderingAttachmentInfo colorAttachmentInfo = {
        VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, nullptr,   // sType, pNext
        targetImageView,                                        // imageView
        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,               // imageLayout

        VK_RESOLVE_MODE_NONE,                                   // resolveMode
        VK_NULL_HANDLE,                                         // resolveImageView
        VK_IMAGE_LAYOUT_UNDEFINED,                              // resolveImageLayout

        VK_ATTACHMENT_LOAD_OP_LOAD,                             // loadOp
        VK_ATTACHMENT_STORE_OP_STORE,                           // storeOp

        {0.f, 0.f, 0.f, 1.f}
    };

    const VkRenderingInfo renderingInfo = {
        VK_STRUCTURE_TYPE_RENDERING_INFO, nullptr, 0,           // sType, pNext, flags
        {                                                       // renderArea
            {0, 0},                                             // offset
            {
                _width,
                _height
            },                                                  // extent
        },
        1, 0,                                                   // layerCount, viewMask
        1, &colorAttachmentInfo,                                // colorAttachmentCount, pColorAttachments
        nullptr,                                                // pDepthAttachment
        nullptr                                                 // pStencilAttachment
    };

    vkCmdBeginRendering(commandBuffer, &renderingInfo);
    ImGui_ImplVulkan_RenderDrawData(draw_data, commandBuffer);
    vkCmdEndRendering(commandBuffer);
    */
    if (_pHdrOutput) {
        _pHdrOutput->image().cmdBarrierTransition(
            commandBuffer,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
            VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
        );
    }

    const VkClearValue clear = {0.f, 0.f, 0.f, 1.f };

    const VkRenderPassBeginInfo renderPassBeginInfo = {
        VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, nullptr,  // sType, pNext
        _renderPass,                                        // renderPass
        _framebuffers[_pHdrOutput ? 0 : imageIndex],        // framebuffer
        {                                                   // renderArea
            {0, 0},                                         // offset
            {
                _pSwapchain->width(),
                _pSwapchain->height()
            },                                              // extent
        },
        1, &clear                                           // clearValueCount, pClearValues
    };

    vkCmdBeginRenderPass(commandBuffer, &renderPassBeginInfo, VK_SUBPASS_CONTENTS_INLINE);
    {
        // ImGui submits the uploads of its textures itself.
        std::scoped_lock lock(queueMutex(Queue::Graphics));
        ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), commandBuffer);
    }
    vkCmdEndRenderPass(commandBuffer);
}


void GUIBase::destroyImGui()
{
    vkWaitForFences(_pDevice->device(), 1, &_fences[Queue::Graphics], VK_TRUE, UINT64_MAX);
    ImGui_ImplVulkan_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
}


void GUIBase::onWindowResized()
{
    int width, height;
    SDL_GetWindowSizeInPixels(_window, &width, &height);
    const bool minimized = SDL_GetWindowFlags(_window) & SDL_WINDOW_MINIMIZED;

    // Check if a resize is necessary
    if (width > 0 && height > 0 && !minimized) {
        {
            std::scoped_lock lock(queueMutex(Queue::Graphics));
            VK_THROW_IF_FAILED(vkWaitForFences(_pDevice->device(), 1, &_fences[Queue::Graphics], VK_TRUE, UINT64_MAX));
            VK_THROW_IF_FAILED(vkQueueWaitIdle(_pDevice->queue(Queue::Graphics)));
        }

        const bool wasHdr = _pSwapchain->hdr();

        _pSwapchain->updateSwapchain(
            width, height,
            true,
            _hdrEnabled && _displayLuminance.hdr
        );

        _width  = _pSwapchain->width();
        _height = _pSwapchain->height();

        destroyVulkanFramebuffers();
        updateHdrOutput();

        // The interface is rendered to another format.
        if (_pSwapchain->hdr() != wasHdr) {
            destroyVulkanRenderPass();
            createVulkanRenderPass();

            const ImGui_ImplVulkan_PipelineInfo pipelineInfo = imGuiPipelineInfo();
            ImGui_ImplVulkan_CreateMainPipeline(&pipelineInfo);
        }

        createVulkanFramebuffers();

        ImGui_ImplVulkan_SetMinImageCount(_pSwapchain->minImages());

        // Otherwise, done once the window is restored.
        _requestResize = false;
    }
}


#ifndef NDEBUG
VKAPI_ATTR VkBool32 VKAPI_CALL GUIBase::debugCallback(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity,
    VkDebugUtilsMessageTypeFlagsEXT type,
    const VkDebugUtilsMessengerCallbackDataEXT* callbackData,
    void* userData)
{
    switch (severity) {
    case VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT:
        SDL_LogVerbose(0, "%s", callbackData->pMessage);
        break;
    case VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT:
        SDL_LogInfo(0, "%s", callbackData->pMessage);
        break;
    case VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT:
        SDL_LogWarn(0, "%s", callbackData->pMessage);
        break;
    case VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT:
        SDL_LogError(0, "%s", callbackData->pMessage);
        break;
    case VK_DEBUG_UTILS_MESSAGE_SEVERITY_FLAG_BITS_MAX_ENUM_EXT:
        break;
    }

    return VK_FALSE;
}
#endif // _DEBUG


#define VK_APPEND_FEATURE(_Type, _Var, _Prev) \
    _Type* _Var = (_Type*)std::malloc(sizeof(_Type)); \
    std::memset(_Var, 0, sizeof(_Type)); \
    _Prev->pNext = (void*)_Var; \
    _Prev = (VkPhysicalDeviceFeatures2*)_Var;


void* GUIBase::allocRequiredFeatures()
{
    VkPhysicalDeviceFeatures2* lastFeaturePtr = nullptr;

    VkPhysicalDeviceFeatures2* features = (VkPhysicalDeviceFeatures2*)std::malloc(sizeof(VkPhysicalDeviceFeatures2));
    std::memset(features, 0, sizeof(VkPhysicalDeviceFeatures2));
    lastFeaturePtr = features;

    features->sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;

    features->features.multiDrawIndirect = VK_TRUE;
    features->features.samplerAnisotropy = VK_TRUE;
    features->features.geometryShader = VK_TRUE;

    //VkPhysicalDeviceVulkan11Features* vulkan11Features;
    VK_APPEND_FEATURE(VkPhysicalDeviceVulkan11Features, vulkan11Features, lastFeaturePtr);
    vulkan11Features->sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES;
    vulkan11Features->shaderDrawParameters = VK_TRUE;
    vulkan11Features->storageBuffer16BitAccess = VK_TRUE;

    VK_APPEND_FEATURE(VkPhysicalDeviceVulkan12Features, vulkan12Features, lastFeaturePtr);
    vulkan12Features->sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    vulkan12Features->shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
    vulkan12Features->runtimeDescriptorArray = VK_TRUE;
    vulkan12Features->timelineSemaphore = VK_TRUE;
    vulkan12Features->shaderFloat16 = VK_TRUE;
    vulkan12Features->shaderStorageBufferArrayNonUniformIndexing = VK_TRUE;
    vulkan12Features->vulkanMemoryModel = VK_TRUE;
    vulkan12Features->vulkanMemoryModelDeviceScope = VK_TRUE;

    // Dynamic rendering
    VK_APPEND_FEATURE(VkPhysicalDeviceVulkan13Features, vulkan13Features, lastFeaturePtr);
    vulkan13Features->sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    vulkan13Features->dynamicRendering = VK_TRUE;

    return features;
}


void GUIBase::freeRequiredFeatures(void* features)
{
    if (features) {
        void* nextFeature = ((VkPhysicalDeviceFeatures2*)features)->pNext;

        if (nextFeature) {
            freeRequiredFeatures(nextFeature);
        }

        std::free(features);
        features = NULL;
    }
}


bool SDLCALL GUIBase::sdlEventWatch(void* userdata, SDL_Event* event)
{
    // data1 is 1 for the expose events sent during a live resize.
    GUIBase* gui = static_cast<GUIBase*>(userdata);

    if (event->type == SDL_EVENT_WINDOW_EXPOSED && event->window.data1 == 1 && !gui->_liveResizeException) {
        try {
            gui->onLiveResize();
        }
        catch (...) {
            gui->_liveResizeException = std::current_exception();
            gui->_inFrame = false;
        }
    }

    return true;
}


SDL_HitTestResult SDLCALL GUIBase::sdlHitTest(SDL_Window* win, const SDL_Point* area, void* data)
{
    GUIBase* obj = (GUIBase*)data;
    assert(win == obj->_window);

    int width, height;
    SDL_GetWindowSize(obj->_window, &width, &height);

    const int borderX = (int)(8.f * obj->_displayScale); // Horizontal resize border thickness in pixels
    const int borderY = (int)(8.f * obj->_displayScale); // Vertical resize border thickness in pixels

    int x = area->x;
    int y = area->y;

    // Title bar buttons and menus must always receive clicks, never resize/drag
    if (y < obj->titlebarHeight()) {
        const bool inButtons = x >= (width - obj->totalButtonWidth());
        const bool inClient  = x >= obj->_titlebarClientMinX && x < obj->_titlebarClientMaxX;

        if (inButtons || inClient) {
            return SDL_HITTEST_NORMAL;
        }
    }

    // No resize borders when maximized
    if (SDL_GetWindowFlags(obj->_window) & SDL_WINDOW_MAXIMIZED) {
        return (y < obj->titlebarHeight()) ? SDL_HITTEST_DRAGGABLE : SDL_HITTEST_NORMAL;
    }

    enum RegionMask {
        client = 0b0000,
        left = 0b0001,
        right = 0b0010,
        top = 0b0100,
        bottom = 0b1000,
    };

    int result =
        ((x < borderX) ? left : 0) |
        ((x >= (width - borderX)) ? right : 0) |
        ((y < borderY) ? top : 0) |
        ((y >= (height - borderY)) ? bottom : 0);

    switch (result) {
        case left:              return SDL_HITTEST_RESIZE_LEFT;
        case right:             return SDL_HITTEST_RESIZE_RIGHT;
        case top:               return SDL_HITTEST_RESIZE_TOP;
        case bottom:            return SDL_HITTEST_RESIZE_BOTTOM;
        case top | left:        return SDL_HITTEST_RESIZE_TOPLEFT;
        case top | right:       return SDL_HITTEST_RESIZE_TOPRIGHT;
        case bottom | left:     return SDL_HITTEST_RESIZE_BOTTOMLEFT;
        case bottom | right:    return SDL_HITTEST_RESIZE_BOTTOMRIGHT;
        case client: {
            // Title bar area � allow dragging the window
            if (y < obj->titlebarHeight() && x < (width - obj->totalButtonWidth())) {
                return SDL_HITTEST_DRAGGABLE;
            }
            else {
                return SDL_HITTEST_NORMAL;
            }
        }
        default:                return SDL_HITTEST_NORMAL;
    }
}
