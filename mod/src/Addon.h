#pragma once

#include "CameraTracker.h"
#include "Config.h"
#include "Overlay.h"
#include "SceneTracker.h"
#include "capture/CaptureManager.h"
#include "capture/HdCapture.h"
#include "capture/ImageWriter.h"

#include "util/ReShade.h"

#include <array>
#include <filesystem>
#include <string>
#include <vector>


class Addon
{
public:
    Addon();

    void onInitDevice(reshade::api::device* device);
    void onDestroyDevice(reshade::api::device* device);
    void onInitCommandQueue(reshade::api::command_queue* queue);
    void onDestroyCommandQueue(reshade::api::command_queue* queue);

    void onBindRenderTargets(
        reshade::api::command_list* cmdList,
        uint32_t count,
        const reshade::api::resource_view* rtvs,
        reshade::api::resource_view dsv);

    void onMapBuffer(
        reshade::api::device* device,
        reshade::api::resource resource,
        uint64_t offset, uint64_t size,
        reshade::api::map_access access,
        void** data);

    void onUnmapBuffer(reshade::api::device* device, reshade::api::resource resource);

    void onUpdateBuffer(
        reshade::api::device* device,
        const void* data,
        reshade::api::resource resource,
        uint64_t offset, uint64_t size);

    void onDraw(reshade::api::command_list* cmdList);
    void onCopy(reshade::api::command_list* cmdList, reshade::api::resource source);
    void onPresent(reshade::api::command_queue* queue);
    void onReshadePresent(reshade::api::effect_runtime* runtime);
    void onDrawOverlay(reshade::api::effect_runtime* runtime);

private:
    void onCapturePoint(reshade::api::command_list* cmdList);
    void applyConfig();
#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    void calibrateUp();
#endif
    bool isHdEnabled() const;
    bool isCameraTracked() const;
    bool isTracking() const;
    int getQuarterTurns() const;
    std::filesystem::path reserveScreenshotPath() const;
    ImageMetadata describeImage(const CameraTracker::Camera& camera, uint32_t hdZoom) const;
    void captureScene(reshade::api::command_list* cmdList, const CameraTracker::Camera& camera);
    bool isHdTile(const CameraTracker::Camera& camera) const;
    void captureTile(reshade::api::command_list* cmdList, const CameraTracker::Camera& tile);
    void updateHdCapture();

private:
    Config _config;
    Overlay _overlay;

    // The game's D3D11 device and its immediate context. Other devices (e.g.
    // the D3D12 device of the EDAA XeSS bridge) and deferred contexts are ignored.
    reshade::api::device* _device = nullptr;
    reshade::api::command_list* _immediateContext = nullptr;

    SceneTracker _sceneTracker;
    CameraTracker _cameraTracker;
    ImageWriter _imageWriter;
    CaptureManager _captureManager;
    HdCapture _hdCapture;
    bool _hdAvailable = false;    // The HD capture shaders were created

    bool _captureRequested = false;
    uint32_t _captureRequestFrames = 0;

    // The game is rendering the tiles of a high resolution screenshot
    bool _hdInProgress = false;
    uint32_t _hdFramesWithoutTile = 0;
    float _hdReferenceScale = 0;  // Projection scale of the normal frames before the capture
    float _hdTileScale = 0;       // Projection scale of the tiles
    int _hdQuarterTurns = 0;      // Rotation of the HD image, chosen at the first tile
#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA

    // Right vectors of the game's camera over the last seconds. For a camera
    // that does not roll they are horizontal: two of them give the up vector.
    std::vector<std::array<float, 3>> _rightHistory;
    size_t _rightHistoryNext = 0;
    std::string _calibrationResult;
#endif
};
