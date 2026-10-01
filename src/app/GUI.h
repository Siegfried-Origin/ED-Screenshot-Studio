#pragma once

#include <app/GUIBase.h>
#include <io/Document.h>
#include <renderer/ImageProcessingRenderer.h>

#include <atomic>
#include <mutex>


class GUI : public GUIBase
{
public:
    GUI();

    ~GUI();

    virtual void render(
        VkCommandBuffer commandBuffer,
        VkImage targetImage,
        VkImageView targetImageView,
        VkImageLayout targetLayout
    ) override;

private:
    bool cmdProcessImage(VkCommandBuffer commandBuffer);

    void beginMainWindow();
    void endMainWindow();

    void menuBar();

    // Renders the image adjustment controls (exposure, gamma, ...) inside a
    // dockable window docked to the left of the viewer by default.
    void controlsPanel();

    // Renders the loaded image inside a dockable window with interactive
    // pan (left-drag) and cursor-centered zoom (scroll wheel).
    void imageViewer();

    // Constrains the current zoom and offset so that the image always
    // overlaps the canvas (no border can be dragged past its canvas side)
    // and the zoom stays within the configured bounds.
    void clampView(const ImVec2& canvasSize, float imageWidth, float imageHeight);

    virtual void eventFileDropped(const std::filesystem::path& filepath) override;
    virtual void eventOpenFile(SDL_Window* parent) override;
    virtual void eventSaveFile(SDL_Window* parent) override;
    virtual void eventSaveAsFile(SDL_Window* parent) override;

    static void SDLCALL onFileOpen(
        void* userdata,
        const char* const* filelist,
        int filter
    );

    static void SDLCALL onFileSave(
        void* userdata,
        const char* const* filelist,
        int filter
    );

    void openDocument(const std::filesystem::path& filepath);
    void exportAs(const std::filesystem::path& filepath);
    void exportLDR(const std::filesystem::path& filepath);
    void exportHDR(const std::filesystem::path& filepath);

    ImFont* _fontMainWindowEurocaps = nullptr;
    ImFont* _fontMainWindowEurostile = nullptr;

    Document* _pDocument = nullptr;
    GPU::Image* _processedImageHDR = nullptr;
    GPU::Image* _processedImageLDR = nullptr;
    VkDescriptorSet _imageDescriptorSet = VK_NULL_HANDLE;
    ImageProcessingRenderer* _imageProcessingRenderer = nullptr;

    std::mutex _documentMutex;
    std::atomic<bool> _documentLoaded = false;
    std::atomic<bool> _hasErrorMessage = false;
    std::string _errorMessage;

    // Image viewer view state.
    // _viewZoom is the scale in screen-pixels per image-pixel.
    // _viewOffset is the screen position of the image's top-left corner,
    // expressed relative to the viewer canvas' top-left corner.
    float _viewZoom = 1.0f;
    ImVec2 _viewOffset = ImVec2(0.0f, 0.0f);
    bool _viewInitialized = false;

    // Zoom constraints (screen-pixels per image-pixel):
    // - _viewMaxZoom limits how large a single image pixel may appear.
    // - _viewMinImageSize is the minimum on-screen size, in screen pixels,
    //   of the image's largest dimension, bounding how far the user can
    //   zoom out.
    float _viewMaxZoom = 4.0f;
    float _viewMinImageSize = 300.0f;

    // Image adjustment parameters edited through the controls panel.
    float _exposure         = 0.0f;
    float _contrast         = 0.0f;
    float _highlights       = 0.0f;
    float _shadows          = 0.0f;
    float _white            = 0.0f;
    float _black            = 0.0f;
    float _clarity          = 0.0f;
    float _vibrance         = 0.0f;
    float _saturation       = 0.0f;
    float _gamma            = 1.0f;

    float _bloomMix         = 0.0f;
    bool  _smaaEnabled      = true;
    float _smaaThreshold    = 0.01f;
    float _smaaPredicationThreshold = 0.01f;
    float _smaaCornerRounding = 25.0f;

    bool _hasSavedFilePath = false;
    std::filesystem::path _savedFilePath;

    // When true the image is fitted to the canvas and stays fitted across
    // window resizes. Set to false as soon as the user pans or zooms.
    bool _viewFitting = true;

    // Canvas size of the previous frame, used to preserve the viewport when
    // the window (and therefore the canvas) is resized.
    ImVec2 _prevCanvasSize = ImVec2(0.0f, 0.0f);

    // Ensures the default docking layout is only built on first launch.
    bool _dockLayoutInitialized = false;

    static constexpr SDL_DialogFileFilter saveFilters[] = {
        { "JPEG", "jpg" },
        { "PNG", "png" },
        { "BMP", "bmp" },
        { "Truevision TGA", "TGA"},
        { "TIFF", "tiff" },
        { "OpenEXR", "exr" }
    };
};