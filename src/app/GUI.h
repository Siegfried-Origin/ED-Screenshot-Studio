#pragma once

#include <app/EditHistory.h>
#include <app/GUIBase.h>
#include <app/HistogramView.h>
#include <app/ImageSettings.h>
#include <app/ImageViewer.h>
#include <app/MaskTool.h>
#include <app/PresetLibrary.h>
#include <app/ToneCurveEditor.h>
#include <io/Document.h>
#include <io/ImageExport.h>
#include <renderer/ImageProcessingRenderer.h>
#include <renderpass/Histogram.h>

#include <atomic>
#include <mutex>
#include <optional>
#include <string>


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

    // Asks for a confirmation first when the image has unsaved changes.
    virtual void quit() override { _quitRequested = true; }

private:
    bool cmdProcessImage(VkCommandBuffer commandBuffer);

    // Finishes the setup of a new document on the main thread, with the
    // settings found in its file, if any.
    void initDocument();

    // True once the document is loaded and set up. Main thread only.
    bool documentReady() const { return _documentLoaded && _imageDescriptorSet != VK_NULL_HANDLE; }

    // Creates or deletes the image shown on a HDR display when the window
    // switches between HDR and SDR.
    void updateDisplayImage();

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

    // View menu item showing the window in HDR.
    void hdrMenuItem();

    // Keeps the display options in the settings file of ImGui.
    void registerSettingsHandler();

    // Handles the keyboard shortcuts of the image and view commands. File
    // shortcuts are handled by GUIBase.
    void shortcuts();

    // Renders the image adjustment controls (exposure, gamma, ...) inside a
    // dockable window docked to the left of the viewer by default.
    void controlsPanel();

    // Sections of the controls panel.
    void toneCurveControls();
    void colorMixerControls();
    void effectsControls();

    // Shape of the aperture, for the depth of field and the diffraction spikes.
    void apertureControls();

    // Renders the list of the local masks, with the shape and the adjustments
    // of the selected one, inside a dockable window next to the controls.
    void masksPanel();
    void masksList();
    void maskShapeControls(LocalMask& mask);
    void maskAdjustmentControls(LocalMask& mask);

    // Adds a mask and selects it.
    void addMask(LocalMaskType type, bool invert = false);

    // Sends the masks to the renderer, with the one to show over the image.
    void applyMasks();

    // Index of the mask to show over the image, -1 for none.
    int maskOverlay() const;

    // Selected mask, nullptr when there is none.
    LocalMask* selectedMask();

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

    // Edit menu: history, copy and paste of the settings.
    void editMenu();

    // Presets menu: apply, save and delete the presets.
    void presetsMenu();
    void savePresetPopup();

    // Renders the list of the edits, click on one to go back to it.
    void historyPanel();

    // Asks what to do with the unsaved changes before closing the document.
    void unsavedChangesPopup();

    // Sends the settings to the renderer: all of them, or none of the
    // adjustments while the original image is shown.
    void applySettings();

    // Replaces the settings, crop included.
    void setSettings(const ImageSettings& settings);

    // Replaces the adjustments, as an edit with the given name. The focus
    // point and the crop are kept.
    void setAdjustments(const ImageSettings& adjustments, const std::string& editName);

    // Adds the edits of the frame to the history. A drag is a single edit,
    // added when the mouse button is released.
    void trackEdits();

    void undo();
    void redo();

    // The settings are copied as text, through the system clipboard.
    void copySettings();
    void pasteSettings();

    void setShowOriginal(bool showOriginal);

    bool hasUnsavedChanges() const { return documentReady() && _settings != _savedSettings; }

    // True when the document can be closed, otherwise asks the user first.
    bool confirmClose();

    // Gives up closing the document.
    void cancelClose();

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

    // Saves the document in a TIFF or EXR file: the original image, with the
    // settings in the metadata. Opening it gives the same edits back.
    void saveDocument(const std::filesystem::path& filepath);

    // Copies a RGBA 32 bit float image to the CPU.
    std::vector<float> downloadImage(GPU::Image& image);

    // Exports the image with its edits, with the options of the export popup.
    void exportDocument(std::filesystem::path filepath);
    void exportLDR(const std::filesystem::path& filepath, const io::ExportOptions& options);
    void exportHDR(const std::filesystem::path& filepath);

    ImFont* _fontMainWindowEurocaps = nullptr;
    ImFont* _fontMainWindowEurostile = nullptr;

    Document* _pDocument = nullptr;
    GPU::Image* _processedImageHDR = nullptr;
    GPU::Image* _processedImageLDR = nullptr;
    VkDescriptorSet _imageDescriptorSet = VK_NULL_HANDLE;

    // Image shown by the viewer instead of the LDR one while the window is in
    // HDR, nullptr otherwise. The histogram and the exports use the LDR one.
    GPU::Image* _processedImageDisplay = nullptr;
    VkDescriptorSet _displayDescriptorSet = VK_NULL_HANDLE;

    ImageProcessingRenderer* _imageProcessingRenderer = nullptr;

    // Histogram of the processed LDR image, as displayed.
    Histogram* _histogram = nullptr;
    HistogramView _histogramView;

    ToneCurveEditor _toneCurveEditor;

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
    bool _dialogSaveCancelled = false;

    // Document to open as soon as the previous load or export is done.
    // Main thread only.
    std::filesystem::path _pendingOpenPath;

    // Pan / zoom viewer with crop & rotate tool.
    ImageViewer _imageViewer;

    // Settings of the image, edited through the controls panel and the viewer
    // (the crop is updated from it every frame, see trackEdits()).
    ImageSettings _settings;

    // Settings of the image without any edit.
    ImageSettings _defaultSettings;

    // Settings when the image was opened or last saved: the image has unsaved
    // changes when the current ones differ.
    ImageSettings _savedSettings;

    // Local masks: selected one (-1 for none), tool editing it on the image,
    // and overlay showing it.
    int _selectedMask = -1;
    MaskTool _maskTool;
    bool _masksPanelVisible = false;
    bool _showMaskOverlay = false;

    // Overlay last sent to the renderer.
    int _renderedMaskOverlay = -1;

    // Frames left to give the focus back to the controls panel, next to which
    // the masks panel opens the first time.
    int _controlsFocusFrames = 0;

    EditHistory _history;
    double _lastEditTime = 0.0;
    bool _showHistory = false;

    // Name in the history of the edit in progress, when it is not the change
    // of a single setting.
    std::string _editName;

    // Shows the image without its adjustments, to compare.
    bool _showOriginal = false;

    PresetLibrary _presets;
    bool _openSavePresetPopup = false;
    char _presetName[64] = "";

    // Depth of field, needs the ZBuffer of the document.
    bool _hasZBuffer        = false;

    // Opened file, and settings found in its metadata. Written by the loader
    // before the document is marked as loaded.
    std::filesystem::path _documentPath;
    std::string _documentSettings;

    // Incremented for each opened document.
    unsigned int _documentIndex = 0;

    // File written by Save, once the document was saved to or opened from a
    // file holding its settings.
    std::filesystem::path _savedFilePath;

    // Save running in the background. Its result is published by the worker
    // thread, and processed on the main thread (see eventBeforeFrame()).
    struct SaveResult
    {
        bool success = false;
        unsigned int documentIndex = 0;
        std::filesystem::path filepath;
        ImageSettings settings;
    };

    bool _saving = false;
    std::mutex _saveMutex;
    std::optional<SaveResult> _saveResult;

    // Export waiting for the image to be rendered with the current settings.
    std::filesystem::path _pendingExportPath;

    // Confirmation asked before the document is closed, by opening another
    // one (_pendingOpenPath) or by quitting, with unsaved changes.
    enum class CloseConfirmation
    {
        None,
        Asking,
        Saving,     // Closed once saved
        Discard     // Closed without saving
    };

    CloseConfirmation _closeConfirmation = CloseConfirmation::None;
    bool _quitRequested = false;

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

    // Formats which can hold the original image with its settings.
    static constexpr SDL_DialogFileFilter saveFilters[] = {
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
