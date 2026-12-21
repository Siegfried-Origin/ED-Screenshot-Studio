#pragma once

#include <app/GUIBase.h>
#include <app/HistogramView.h>
#include <app/ImageViewer.h>
#include <io/Document.h>
#include <io/ImageExport.h>
#include <renderer/ImageProcessingRenderer.h>
#include <renderpass/Histogram.h>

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

    // Computes the histogram of the processed image when the image or the
    // crop changed. Collects the histogram of the previous frame first.
    void cmdComputeHistogram(VkCommandBuffer commandBuffer);

    void beginMainWindow();
    void endMainWindow();

    // Renders the menus. In a borderless window the menu bar is also the
    // title bar: it starts with the application icon and ends with the
    // window buttons.
    void menuBar();

    // Title bar parts, drawn inside the menu bar (borderless window only).
    void titlebarIcon();
    void titlebarButtons();

    // Frame padding giving the menu bar the height of the title bar, for the
    // current display scale. It must be the one in use when the Main window
    // begins and while its menu bar is built.
    ImVec2 titlebarFramePadding() const;

    // Renders the toolbar (file, rotation and view commands) below the menu
    // bar.
    void toolbar();

    // Handles the keyboard shortcuts of the image and view commands. File
    // shortcuts are handled by GUIBase.
    void shortcuts();

    // Renders the image adjustment controls (exposure, gamma, ...) inside a
    // dockable window docked to the left of the viewer by default.
    void controlsPanel();

    // Renders the histogram of the displayed image (crop included) inside a
    // dockable window, above the controls panel by default. Dragging its tone
    // zones adjusts the blacks, shadows, exposure, highlights and whites.
    void histogramPanel();

    // Docks the histogram window above the controls panel, unless it
    // already has a place in the saved layout.
    void dockHistogramPanel();

    // Renders the loaded image inside a dockable window (see ImageViewer).
    void imageViewer();

    // Asks for the export options in a modal popup, then for the file.
    void exportPopup();

    // Shows the last error reported by setErrorMessage() in a modal popup.
    void errorPopup();

    // Focuses the depth of field on an image position (pixels).
    void setFocusPoint(const ImVec2& imagePoint);

    // Reports an error to the user. Safe to call from any thread.
    void setErrorMessage(const std::string& message);

    virtual void eventFileDropped(const std::filesystem::path& filepath) override;
    virtual void eventOpenFile(SDL_Window* parent) override;
    virtual void eventSaveFile(SDL_Window* parent) override;
    virtual void eventSaveAsFile(SDL_Window* parent) override;
    virtual void eventExportFile(SDL_Window* parent) override;
    virtual void eventBeforeFrame() override;
    virtual bool isBusy() const override;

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

    static void SDLCALL onFileExport(
        void* userdata,
        const char* const* filelist,
        int filter
    );

    // Starts loading a document in the background. Returns false, doing
    // nothing, when another document is still loading or exporting.
    bool openDocument(const std::filesystem::path& filepath);
    void exportAs(const std::filesystem::path& filepath);
    void exportLDR(const std::filesystem::path& filepath, const io::ExportOptions& options);
    void exportHDR(const std::filesystem::path& filepath);

    ImFont* _fontMainWindowEurocaps = nullptr;
    ImFont* _fontMainWindowEurostile = nullptr;

    Document* _pDocument = nullptr;
    GPU::Image* _processedImageHDR = nullptr;
    GPU::Image* _processedImageLDR = nullptr;
    VkDescriptorSet _imageDescriptorSet = VK_NULL_HANDLE;
    ImageProcessingRenderer* _imageProcessingRenderer = nullptr;

    // Histogram of the processed LDR image, as displayed.
    Histogram* _histogram = nullptr;
    HistogramView _histogramView;

    // True when the processed image changed since the last histogram.
    bool _histogramOutdated = true;

    // Crop of the last histogram.
    ImageViewer::CropGeometry _histogramCrop;

    std::mutex _documentMutex;
    std::atomic<bool> _documentLoaded = false;
    std::atomic<bool> _documentLoading = false;

    // Number of background load / export threads still running.
    std::atomic<int> _backgroundTasks = 0;

    std::mutex _errorMutex;
    std::atomic<bool> _hasErrorMessage = false;
    std::string _errorMessage;

    // Results of the file dialogs. SDL may call the dialog callbacks from
    // another thread: they are processed on the main thread, between two
    // frames (see eventBeforeFrame()).
    std::mutex _dialogMutex;
    std::filesystem::path _dialogOpenPath;
    std::filesystem::path _dialogSavePath;
    std::filesystem::path _dialogExportPath;

    // Document to open as soon as the previous load or export is done.
    // Main thread only.
    std::filesystem::path _pendingOpenPath;

    // Pan / zoom viewer with crop & rotate tool.
    ImageViewer _imageViewer;

    // Image adjustment parameters edited through the controls panel.
    float _temperature      = 0.0f;
    float _tint             = 0.0f;
    float _exposure         = 0.0f;
    float _contrast         = 0.0f;
    float _highlights       = 0.0f;
    float _shadows          = 0.0f;
    float _whites           = 0.0f;
    float _blacks           = 0.0f;
    float _texture          = 0.0f;
    float _clarity          = 0.0f;
    float _vibrance         = 0.0f;
    float _saturation       = 0.0f;
    float _gamma            = 1.0f;

    // Value of ToneMapping, as an int for the combo box.
    int _toneMapping        = 0;

    float _bloomMix         = 0.0f;

    // Depth of field, needs the ZBuffer of the document.
    bool _hasZBuffer        = false;
    float _depthOfFieldBlur = 0.0f;
    float _depthOfFieldRange = 0.0f;

    // Depth of field rendering: 0 hybrid, 1 layered.
    int _depthOfFieldMode   = 0;

    // Aperture shape: polygonal (blades) or circular.
    bool _apertureBlades        = true;
    int _apertureBladeCount     = 7;
    float _apertureRotation     = 0.0f;
    float _apertureCurvature    = 0.0f;

    bool _hasSavedFilePath = false;
    std::filesystem::path _savedFilePath;

    // Export options, kept from one export to the next.
    enum ExportFormat : int
    {
        ExportJPEG = 0,
        ExportPNG,
        ExportTIFF,
        ExportOpenEXR,
        ExportBMP,
        ExportTGA,
        ExportFormatCount
    };

    // True when the export is a linear HDR image, with the ZBuffer if any,
    // instead of an image as displayed.
    bool exportsHDR() const
    {
        return _exportFormat == ExportOpenEXR || (_exportFormat == ExportTIFF && _exportTiffFloat);
    }

    bool _openExportPopup = false;
    int _exportFormat = ExportJPEG;
    bool _exportTiffFloat = false;
    bool _exportResize = false;
    int _exportLongEdge = 1920;
    io::ExportOptions _exportOptions;

    // Ensures the default docking layout is only built on first launch.
    bool _dockLayoutInitialized = false;

    static constexpr SDL_DialogFileFilter saveFilters[] = {
        { "JPEG", "jpg" },
        { "PNG", "png" },
        { "BMP", "bmp" },
        { "Truevision TGA", "tga" },
        { "TIFF", "tiff" },
        { "OpenEXR", "exr" }
    };

    // Indexed by ExportFormat.
    static constexpr SDL_DialogFileFilter exportFilters[ExportFormatCount] = {
        { "JPEG", "jpg;jpeg" },
        { "PNG", "png" },
        { "TIFF", "tiff;tif" },
        { "OpenEXR", "exr" },
        { "BMP", "bmp" },
        { "Truevision TGA", "tga" }
    };
};
