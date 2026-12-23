#pragma once

#include <app/BatchExporter.h>
#include <app/BuiltInPresets.h>
#include <app/CaptureLibrary.h>
#include <app/EditHistory.h>
#include <app/ExportSettings.h>
#include <app/GUIBase.h>
#include <app/HistogramView.h>
#include <app/ImageSettings.h>
#include <app/ImageViewer.h>
#include <app/LibraryPanel.h>
#include <app/MaskTool.h>
#include <app/PresetLibrary.h>
#include <app/RecentFiles.h>
#include <app/RetouchTool.h>
#include <app/SessionRecovery.h>
#include <app/ThumbnailCache.h>
#include <app/ToneCurveEditor.h>
#include <io/Document.h>
#include <renderer/ImageProcessingRenderer.h>
#include <renderpass/Histogram.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

struct ImGuiDockNode;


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

    // Opens an image or a folder, as when it is dropped on the window.
    void open(const std::filesystem::path& filepath) { eventFileDropped(filepath); }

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

    // Renders the name and the size of the image, the zoom and what is running
    // in the background, at the bottom of the window.
    void statusBar();
    float statusBarHeight() const;

    // View menu item showing the window in HDR.
    void hdrMenuItem();

    // Keeps the display options in the settings file of ImGui.
    void registerSettingsHandler();
    void registerSavingSettingsHandler();

    // Handles the keyboard shortcuts of the image and view commands. File
    // shortcuts are handled by GUIBase.
    void shortcuts();

    // Renders the image adjustment controls (exposure, gamma, ...) inside a
    // dockable window docked to the left of the viewer by default.
    void controlsPanel();

    // Draws a section of the controls panel: its header, which also resets its
    // settings, then its controls when it is open. The IDs of the controls only
    // have to be unique in their section.
    void controlsSection(SettingsGroup group, const char* icon, const char* label, void (GUI::*controls)(), bool openByDefault = false);

    // Sections of the controls panel.
    void lightControls();
    void colorControls();
    void detailControls();
    void toneCurveControls();
    void colorMixerControls();
    void glowControls();
    void vignetteControls();
    void lensAndFilmControls();
    void depthOfFieldControls();
    void fogControls();

    // Shape of the aperture, for the depth of field and the diffraction spikes.
    void apertureControls();

    // Buttons of the tools used on the image, with the options of the active one.
    void toolButtons();

    // Tells why the effects using the depth are disabled.
    void missingDepthNotice();

    // Options of the retouching, shown while it is active.
    void retouchControls();

    // Starts or ends the retouching of the image, instead of the other tools of
    // the viewer.
    void setRetouchMode(bool enabled);

    // Sends the retouched spots to the renderer.
    void applyRetouches();

    // Renders the list of the local masks, with the shape and the adjustments
    // of the selected one, inside a dockable window next to the controls.
    void masksPanel();
    void masksList();
    void maskShapeControls(LocalMask& mask);
    void maskAdjustmentControls(LocalMask& mask);
    void cutoutControls();

    // Adds a mask and selects it.
    void addMask(LocalMaskType type, bool invert = false);

    // Isolates a part of the image, chosen by the masks: adds the first one if
    // needed.
    void setCutoutEnabled(bool enabled);

    // Sends the masks to the renderer, with the one to show over the image.
    void applyMasks();

    // Index of the mask to show over the image, -1 for none.
    int maskOverlay() const;

    // Hides the overlay when the whole image is being adjusted: it would hide
    // the result.
    void hideOutdatedMaskOverlay();

    // Hides the handles of the masks, or shows them again.
    void toggleMaskHandles();

    // True when the handles of the selected mask are shown over the image. In
    // the window of the viewer only.
    bool maskHandlesVisible() const;

    // Selected mask, nullptr when there is none.
    LocalMask* selectedMask();

    // Renders the histogram of the displayed image (crop included) inside a
    // dockable window, above the controls panel by default. Dragging its tone
    // zones adjusts the blacks, shadows, exposure, highlights and whites.
    void histogramPanel();

    // Forgets the place of the panels saved behind the viewer, where nothing
    // shows them: they go back to their default place.
    static void forgetHiddenPanels();

    // Docks the histogram window above the controls panel, unless it
    // already has a place in the saved layout.
    void dockHistogramPanel();

    // Dock node of the histogram, when it has its own place above or below
    // another panel. Null otherwise.
    static ImGuiDockNode* histogramNode();

    // Gives the histogram the height of its content, reduced down to a
    // minimum in a short window. Must be called before DockSpace(), which
    // would share the height between the histogram and the controls.
    static void fitHistogramHeight();

    // Renders the loaded image inside a dockable window (see ImageViewer).
    void imageViewer();

    // Invites to open an image, in place of the viewer.
    void welcomeScreen();

    // Links to the recent files, centered in the current window, for the
    // welcome screen.
    void recentFileLinks(size_t count);

    // Items of the menu of the recent files.
    void recentFilesMenu();

    // Opens a file asked by the user, which becomes a recent one once loaded.
    void requestOpenRecent(const std::filesystem::path& filepath);

    // Shows files in the file manager of the system.
    void showInFolder(const std::vector<std::filesystem::path>& filepaths);

    // Hides the tab of the viewer window, which begins next.
    static void setNextViewerDocking();

    // Asks for the export options in a modal popup, then for the file.
    void exportPopup();

    // Shows the last error reported by setErrorMessage() in a modal popup.
    void errorPopup();

    // Name, version and graphics card, from the help menu.
    void aboutPopup();

    // Portrait and commander name of the author, in the About window.
    void authorCredit();

    // Updates: menu items, link in the status bar ending at the given position,
    // and result of the last check in a modal popup.
    void updateMenuItem();
    void automaticUpdateMenuItem();
    void updateNotification(float right);
    void updatePopup();

    // Menu choosing the folder of the journal of the game, for the preferences.
    void journalMenu();

    // Edit menu: history, copy and paste of the settings.
    void editMenu();

    // Presets menu: apply, save and delete the presets.
    void presetsMenu();
    void savePresetPopup();

    // Renders the list of the edits, click on one to go back to it.
    void historyPanel();

    // Renders the library of captures inside a dockable window, below the
    // viewer by default.
    void libraryPanel();
    void dockLibraryPanel();

    // Gives back its default height to a docked library which is too low to
    // show its captures. To call in the window of the library.
    void restoreLibraryHeight();

    // Shows the unsaved edits in the thumbnail of the image.
    void updateThumbnailSettings();

    // Previous / next image and ratings. Also available while an image is
    // being loaded, to go through the library quickly.
    void libraryShortcuts();

    // Opens the image after (offset 1) or before (offset -1) the current one in
    // the library.
    void openNeighbour(int offset);

    // Gives a rating to some captures.
    void rateCaptures(const std::vector<Capture>& captures, int rating);

    // Asks for a confirmation, then renames captures from their date and place.
    void renamePopup();
    void renameCaptures();

    // Capture of the current document, even when it is not in the library.
    Capture documentCapture() const;

    // Description of the capture for the exported files.
    static io::ImageMetadata captureMetadata(const Capture& capture);

    // Name of the exported file of a capture, without extension, with the way
    // to name them chosen in exportNamingCombo().
    std::string exportName(const Capture& capture) const;
    void exportNamingCombo();

    // Asks for the options of the export of several captures.
    void requestBatchExport(std::vector<Capture> captures);
    void batchExportPopup();
    void startBatchExport();
    void batchExportProgress();
    bool canStartBatchExport() const { return !_library.shown().empty() && !_batchExporter->isRunning(); }

    // Folder of the exported files, next to the captures by default.
    std::filesystem::path batchExportFolder() const;

    // True when no batch is running, otherwise asks the user before stopping
    // it.
    bool confirmStopBatchExport();
    void stopBatchExportPopup();

    // True when the changes are saved without asking the user.
    bool isAutoSaving() const { return _autoSave && !_autoSaveFailed; }

    // Saves the changes after a pause in the edits.
    void autoSaveDocument();

    // Removes all the edits, crop and masks included. Can be undone.
    void resetImage();

    // Asks what to do with the unsaved changes before closing the document.
    void unsavedChangesPopup();

    // Asks whether to get back the settings of an interrupted session.
    void recoveryPopup();

    // Keeps the unsaved settings aside, in case the application crashes.
    void updateRecovery();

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

    static void SDLCALL onLibraryFolder(
        void* userdata,
        const char* const* filelist,
        int filter
    );

    static void SDLCALL onJournalFolder(
        void* userdata,
        const char* const* filelist,
        int filter
    );

    static void SDLCALL onBatchFolder(
        void* userdata,
        const char* const* filelist,
        int filter
    );

    // Waits for the last commands submitted to a queue.
    void waitForQueue(Queue queue);

    // Starts loading a document in the background. Returns false, doing
    // nothing, when another document is still loading or exporting.
    bool openDocument(const std::filesystem::path& filepath);

    // Saves the document in a TIFF or EXR file: the original image, with the
    // settings in the metadata. Opening it gives the same edits back.
    void saveDocument(const std::filesystem::path& filepath);

    // Copies a RGBA 32 bit float image to the CPU.
    std::vector<float> downloadImage(GPU::Image& image);

    // Exports the image with its edits, with the options of the export popup.
    void exportDocument(const std::filesystem::path& filepath);
    void exportLDR(const std::filesystem::path& filepath);
    void exportHDR(const std::filesystem::path& filepath);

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
    std::filesystem::path _dialogLibraryFolder;
    std::filesystem::path _dialogJournalFolder;
    std::filesystem::path _dialogBatchFolder;
    bool _dialogSaveCancelled = false;

    // Document to open as soon as the previous load or export is done.
    // Main thread only.
    std::filesystem::path _pendingOpenPath;

    // File to add to the recent ones as soon as it is loaded.
    std::filesystem::path _openedPath;
    RecentFiles _recentFiles;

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

    // When the handles of the gradients are over the image. Automatic: while
    // the mouse is on the image, on the list of the masks or on the shape of
    // the selected one, not to hide the result of the adjustments.
    enum MaskHandles : int
    {
        MaskHandlesAutomatic = 0,
        MaskHandlesAlways,
        MaskHandlesNever,
        MaskHandlesCount
    };

    int _maskHandles = MaskHandlesAutomatic;

    // Mode to go back to when the handles are shown again with the keyboard.
    int _shownMaskHandles = MaskHandlesAutomatic;

    // The mouse is on the list of the masks or on the controls of the shape of
    // the selected one, or drags one of them.
    bool _maskShapeActive = false;

    // Retouched spots: tool editing them on the image, while enabled.
    RetouchTool _retouchTool;
    bool _retouchMode = false;

    // Overlay last sent to the renderer.
    int _renderedMaskOverlay = -1;

    // Frames left to give the focus back to the controls panel, next to which
    // the masks panel opens the first time.
    int _controlsFocusFrames = 0;

    // Tools which were on in the last frame. The controls panel shows their
    // settings when they start.
    bool _cropWasActive = false;
    bool _retouchWasActive = false;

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

    // Opened file, or the one being loaded.
    std::filesystem::path _documentPath;

    // Settings found in the metadata of the file. Written by the loader before
    // the document is marked as loaded.
    std::string _documentSettings;

    // Camera of the game found there too, kept when the image is written again
    // (see io::Image::load_camera()). Protected by _documentMutex.
    std::string _documentCamera;

    // Incremented for each opened document.
    unsigned int _documentIndex = 0;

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

    // Automatic saving. After a failure, it stops for the document until a save
    // succeeds: the user is asked before losing changes, as without it.
    bool _autoSave = true;
    bool _autoSaveFailed = false;

    // Last changes seen, saved at the given time unless there are other ones.
    ImageSettings _autoSaveSettings;
    Uint64 _autoSaveTime = 0;

    // Pause in the edits before they are saved, in ms.
    static constexpr Uint64 AutoSaveDelay = 3000;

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

    // Settings of an interrupted session, found at startup. They are kept until
    // the user answers and their image is opened.
    enum class RecoveryState
    {
        None,
        Asking,
        Opening     // Applied once the image is loaded
    };

    SessionRecovery _recovery;
    RecoveryState _recoveryState = _recovery.interrupted() ? RecoveryState::Asking : RecoveryState::None;

    // Export options, kept from one export to the next.
    enum ExportNaming : int
    {
        NamingOriginal = 0,     // Name of the capture
        NamingPlace             // Date and place of the capture
    };

    bool _openExportPopup = false;
    ExportSettings _exportSettings;
    int _exportNaming = NamingOriginal;

    // Library
    CaptureLibrary _library;

    // The folder of the journal has some files, checked when its menu opens.
    bool _journalFound = false;
    LibraryPanel _libraryPanel;
    ThumbnailCache* _thumbnails = nullptr;

    // Unsaved settings shown by the thumbnail of the image, nullptr without any.
    std::shared_ptr<const ImageSettings> _thumbnailSettings;

    bool _showLibrary = true;

    // Captures to rename, waiting for the confirmation.
    std::vector<Capture> _renamedCaptures;
    bool _openRenamePopup = false;
    bool _openAboutPopup = false;
    bool _openUpdatePopup = false;

    // Batch export: captures, preset (none and empty for the settings of each
    // image) and folder (empty for the default one).
    BatchExporter* _batchExporter = nullptr;
    std::vector<Capture> _batchCaptures;
    const BuiltInPreset* _batchBuiltInPreset = nullptr;
    std::string _batchPreset;
    std::filesystem::path _batchFolder;
    bool _openBatchPopup = false;
    bool _openStopBatchPopup = false;

    // Result of the last batch, shown for a while in the toolbar.
    std::string _batchMessage;
    Uint64 _batchMessageEnd = 0;

    // Ensures the default docking layout is only built on first launch.
    bool _dockLayoutInitialized = false;

    // Panels which can be moved around the viewer.
    static constexpr const char* PanelNames[] = { "Controls", "Histogram", "Masks", "History", "Library" };

    // Size of the panels in this layout, in font sizes.
    static constexpr float ControlsWidth = 21.0f;
    static constexpr float HistogramHeight = 14.0f;

    // Part of the height of its column that the histogram can take.
    static constexpr float HistogramMaxShare = 0.35f;

    // Formats which can hold the original image with its settings.
    static constexpr SDL_DialogFileFilter saveFilters[] = {
        { "TIFF", "tiff" },
        { "OpenEXR", "exr" }
    };
};
