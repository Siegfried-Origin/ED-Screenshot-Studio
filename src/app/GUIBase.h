#pragma once

#include <app/DisplayLuminance.h>

#include <renderpass/HDROutput.h>

#include <app/AuthorPortrait.h>
#include <app/PanelSections.h>
#include <app/UpdateChecker.h>
#include <app/WindowPlacement.h>

#include <vkutils/Device.h>
#include <vkutils/Instance.h>
#include <vkutils/PipelineCache.h>
#include <vkutils/Swapchain.h>

#include <SDL3/SDL.h>
#include <backends/imgui_impl_vulkan.h>
#include <imgui.h>

#include <array>
#include <exception>
#include <filesystem>
#include <mutex>
#include <string>


class GUIBase
{
protected:
    enum Queue {
        Graphics = 0,
        Transfer,
        Count
    };

public:
    GUIBase();
    ~GUIBase();

    virtual void run();
    virtual void quit() { _quit = true; }

    void minimizeWindow();

    // Brings the window in front, restoring it when it is minimized.
    void showWindow();

    void maximizeRestoreWindow();
    void requestOpenFile() { _requestOpenFile = true; }
    void requestSaveFile() { _requestSaveFile = true; }
    void requestSaveAsFile() { _requestSaveAsFile = true; }
    void requestExportFile() { _requestExportFile = true; }

    virtual void render(
        VkCommandBuffer commandBuffer,
        VkImage targetImage,
        VkImageView targetImageView,
        VkImageLayout targetLayout
    ) = 0;

    virtual void eventFileDropped(const std::filesystem::path& filepath) = 0;
    virtual void eventOpenFile(SDL_Window* parent) = 0;
    virtual void eventSaveFile(SDL_Window* parent) = 0;
    virtual void eventSaveAsFile(SDL_Window* parent) = 0;
    virtual void eventExportFile(SDL_Window* parent) = 0;

    // Called on the main thread before each frame, while no command buffer is
    // being recorded.
    virtual void eventBeforeFrame() {}

    // True while something can change without any event of the window, such as
    // a background task: frames are then rendered continuously. Otherwise,
    // the main loop sleeps when the application is idle.
    virtual bool isBusy() const { return false; }

protected:
    // Wakes up the main loop when it is idle, to render the next frame right
    // away. Safe to call from any thread.
    void wakeUp();

    // Parent of the file dialogs.
    SDL_Window* window() const { return _window; }

    const GPU::Device& device() const { return *_pDevice; }
    GPU::PipelineCache* pipelineCache() const { return _pPipelineCache; }
    std::string& gpuName() { return _gpuName; }
    bool borderlessWindow() const { return _borderlessWindow; }

    // Sections of the panels. They belong to this class as ImGui saves their
    // state when it is destroyed.
    PanelSections& sections() { return _sections; }

    // Belongs to this class for the same reason: ImGui saves the result of the
    // last check when it is destroyed.
    UpdateChecker& updateChecker() { return _updateChecker; }

    // Belongs to this class as ImGui uses its texture until it is destroyed.
    AuthorPortrait& authorPortrait() { return _authorPortrait; }

    // Sets the horizontal range of the title bar, in pixels, which holds the
    // widgets of the application (the menus): as the title bar buttons, it
    // receives the clicks instead of dragging or resizing the window.
    void setTitlebarClientRange(float minX, float maxX)
    {
        _titlebarClientMinX = minX;
        _titlebarClientMaxX = maxX;
    }

    // Shows the window in HDR when the display allows it: the interface can then
    // draw colors brighter than the SDR white, as sRGB encoded values over 1.
    // Takes effect on the next frame.
    void setHdrEnabled(bool enabled);
    bool hdrEnabled() const { return _hdrEnabled; }

    // True when the display of the window is in HDR mode.
    bool hdrAvailable() const { return _displayLuminance.hdr && _pSwapchain->hdrSupported(); }

    // True when the window is shown in HDR.
    bool hdrActive() const { return _pSwapchain->hdr(); }

    // Brightest value of the display relative to the SDR white, 1 when the
    // window is shown in SDR.
    float displayHeadroom() const { return hdrActive() ? _displayLuminance.headroom() : 1.f; }

    // Mutex guarding the submissions to the given queue. Both roles share the
    // same mutex when the device gave them the same VkQueue.
    std::mutex& queueMutex(Queue queue);

private:
    void createSDL();
    void destroySDL();

    // Sleeps until the next event when nothing happened for a while.
    void waitWhileIdle();

    // Records, submits and presents one frame.
    void renderFrame();

    // Redraws the window during a live resize (see sdlEventWatch()).
    void onLiveResize();

    void createVulkan();
    void destroyVulkan();

    void createVulkanInstance();
    void destroyVulkanInstance();

    void createVulkanDevice();
    void destroyVulkanDevice();

    void createVulkanSwapchain();
    void destroyVulkanSwapchain();

    void createVulkanCommandBuffers();
    void destroyVulkanCommandBuffers();

    // HDR output, only while the window is shown in HDR.
    void updateHdrOutput();
    void destroyHdrOutput();

    void createVulkanRenderPass();
    void destroyVulkanRenderPass();

    void createVulkanFramebuffers();
    void destroyVulkanFramebuffers();

    void createImGui();
    void resizeImGui();

    // Render pass drawing the interface, for ImGui.
    ImGui_ImplVulkan_PipelineInfo imGuiPipelineInfo() const;

    // Applies the current display scale to the ImGui style, from the
    // unscaled _baseStyle (never rescales an already scaled style, which
    // would accumulate rounding errors).
    void applyDisplayScale();
    void cmdRenderImGui(VkCommandBuffer commandBuffer, uint32_t imageIndex);
    void destroyImGui();

    void onWindowResized();

    // Checks if the HDR mode or the brightness of the display changed.
    void updateDisplayLuminance();

#ifndef NDEBUG
    VkDebugUtilsMessengerEXT _debugUtilsMessenger = VK_NULL_HANDLE;

    static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(
        VkDebugUtilsMessageSeverityFlagBitsEXT severity,
        VkDebugUtilsMessageTypeFlagsEXT type,
        const VkDebugUtilsMessengerCallbackDataEXT* callbackData,
        void* userData);
#endif // _DEBUG

    static void* allocRequiredFeatures();
    static void freeRequiredFeatures(void* features);
    static SDL_HitTestResult SDLCALL sdlHitTest(SDL_Window* win, const SDL_Point* area, void* data);

    // On Windows the main loop is blocked in the OS modal loop while the
    // window is resized or moved. SDL then sends live resize expose events
    // from a timer, which this watch uses to keep the content up to date.
    static bool SDLCALL sdlEventWatch(void* userdata, SDL_Event* event);

    // createSDL
    SDL_Window* _window = nullptr;
    float _displayScale = 1.f;

    // File of the window layout. ImGui keeps a pointer to it.
    std::string _imguiIniPath;

    PanelSections _sections;
    UpdateChecker _updateChecker;
    AuthorPortrait _authorPortrait;

    // ImGui style at scale 1, see applyDisplayScale().
    ImGuiStyle _baseStyle;

    // createVulkan

    // createVulkanInstance
    GPU::Instance* _pInstance = nullptr;
    
    // createVulkanDevice
    VkSurfaceKHR _surface = VK_NULL_HANDLE;
    GPU::Device* _pDevice = nullptr;
    GPU::PipelineCache* _pPipelineCache = nullptr;

    // createVulkanSwapchain
    GPU::Swapchain* _pSwapchain = nullptr;

    // updateHdrOutput: the interface is rendered to its image instead of the
    // swapchain, nullptr in SDR.
    HDROutput* _pHdrOutput = nullptr;
    DisplayLuminance _displayLuminance;
    bool _hdrEnabled = false;

    // createVulkanCommandBuffers
protected: // TODO : make private
    std::array<VkCommandPool, Queue::Count> _commandPools;
    std::array<VkCommandBuffer, Queue::Count> _commandBuffers;
    std::array<VkFence, Queue::Count> _fences;
    std::array<std::mutex, Queue::Count> _queueMutexes;

private:
    // createVulkanRenderPass
    VkRenderPass _renderPass = VK_NULL_HANDLE;
    
    // createVulkanFramebuffer
    std::vector<VkFramebuffer> _framebuffers;

    std::string _gpuName;

    bool _quit = false;
    bool _requestResize = true;

    // True while renderFrame() runs, so a live resize redraw never re-enters it.
    bool _inFrame = false;

    // The main loop is idle when there was no event since IdleDelayNS. This
    // leaves time for the interface to settle: tooltips appear after a delay
    // without any event.
    Uint64 _lastActivityNS = 0;
    static constexpr Uint64 IdleDelayNS = SDL_NS_PER_SECOND / 2;

    // Longest time without a frame, in ms, as a safety net.
    static constexpr Sint32 IdleFrameIntervalMS = 1000;

    // SDL event sent by wakeUp().
    Uint32 _wakeUpEvent = 0;

    // Live resize redraws are throttled to keep resizing responsive.
    Uint64 _lastLiveResizeFrameNS = 0;
    static constexpr Uint64 LiveResizeFrameIntervalNS = SDL_NS_PER_SECOND / 30;

    // Exception thrown during a live resize redraw: it cannot cross SDL's C
    // callback, so it is rethrown from run().
    std::exception_ptr _liveResizeException;
    bool _borderlessWindow = true;
    int _width = 0;
    int _height = 0;
    WindowPlacement _windowPlacement;
    bool _requestOpenFile = false;
    bool _requestSaveFile = false;
    bool _requestSaveAsFile = false;
    bool _requestExportFile = false;

    // See setTitlebarClientRange().
    float _titlebarClientMinX = 0.f;
    float _titlebarClientMaxX = 0.f;

protected:
    // Title bar metrics, in pixels, for the current display scale.
    float titlebarHeight() const   { return 32.f * _displayScale; }
    float buttonWidth() const      { return 55.f * _displayScale; }
    float totalButtonWidth() const { return 3.f * buttonWidth(); }
};