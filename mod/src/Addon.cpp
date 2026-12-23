#include "Addon.h"

#include "io/CameraMetadata.h"
#include "util/FileUtil.h"
#include "util/Log.h"

#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
#include "Horizon.h"
#endif

#include <d3d11.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>

using namespace reshade::api;


namespace
{
    // Frames to wait for the capture point after the key press: the scene is
    // not rendered in some screens (galaxy map, loading screens)
    constexpr uint32_t MAX_CAPTURE_REQUEST_FRAMES = 60;

    // Captures waiting for their GPU copy. More key presses are ignored.
    constexpr size_t MAX_PENDING_CAPTURES = 4;

    // The high resolution screenshot is complete after that many frames without a tile
    constexpr uint32_t HD_END_FRAMES = 10;

    // The zoom of the tiles is an integer, up to rounding errors
    constexpr float HD_ZOOM_TOLERANCE = 0.02f;

    // Relative difference of projection scale between the tiles of a capture
    constexpr float HD_SCALE_TOLERANCE = 1e-3f;

    // Tiles closer than that to an edge of the image are aligned on it (pixels)
    constexpr int HD_EDGE_SNAP = 2;

#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    // Right vectors kept for the calibration of the up vector (frames)
    constexpr size_t RIGHT_HISTORY_SIZE = 900;

    // The camera must have turned by 20 degrees (sine) without rolling by more than 1 degree
    constexpr float CALIBRATION_MIN_TURN = 0.34f;
    constexpr float CALIBRATION_MAX_ROLL = 0.0175f;
#endif


    // Aligns a tile on the edges of the output image when it is a few pixels off
    int snapToEdges(int offset, uint32_t tileSize, uint32_t outputSize)
    {
        const int lastOffset = (int)outputSize - (int)tileSize;

        if (std::abs(offset) <= HD_EDGE_SNAP) {
            return 0;
        }

        if (std::abs(offset - lastOffset) <= HD_EDGE_SNAP) {
            return lastOffset;
        }

        return offset;
    }


    std::string formatFloat(float value)
    {
        char text[32];
        std::snprintf(text, sizeof(text), "%.4f", value);

        return text;
    }
}


Addon::Addon()
    : _captureManager(_imageWriter)
{
    Log::info("version " EDSCREENSHOT_VERSION_STRING);

    _config = Config::load();
    applyConfig();
    Log::info("screenshots are saved to " + _config.getOutputFolder().u8string());
}


void Addon::onInitDevice(device* device)
{
    if (_device != nullptr || device->get_api() != device_api::d3d11) {
        return;
    }

    _device = device;
    _imageWriter.start();

    _hdAvailable = _hdCapture.init((ID3D11Device*)device->get_native());

    if (!_hdAvailable) {
        Log::warning("HD screenshots disabled");
    }
}


void Addon::onDestroyDevice(device* device)
{
    if (device != _device) {
        return;
    }

    _captureManager.clear();
    _hdCapture.release();
    _hdAvailable = false;
    _imageWriter.stop();

    _device = nullptr;
    _immediateContext = nullptr;
}


void Addon::onInitCommandQueue(command_queue* queue)
{
    if (queue->get_device() == _device) {
        _immediateContext = queue->get_immediate_command_list();
    }
}


void Addon::onDestroyCommandQueue(command_queue* queue)
{
    if (queue->get_device() == _device && queue->get_immediate_command_list() == _immediateContext) {
        _immediateContext = nullptr;
    }
}


void Addon::onBindRenderTargets(
    command_list* cmdList,
    uint32_t count,
    const resource_view* rtvs,
    resource_view dsv)
{
    if (cmdList != _immediateContext || !isTracking()) {
        return;
    }

    _sceneTracker.onBindRenderTargets(_device, count, rtvs, dsv);
}


void Addon::onMapBuffer(
    device* device,
    resource resource,
    uint64_t offset, uint64_t size,
    map_access access,
    void** data)
{
    if (device == _device && isCameraTracked()) {
        _cameraTracker.onMapBuffer(device, resource, offset, size, access, data);
    }
}


void Addon::onUnmapBuffer(device* device, resource resource)
{
    if (device == _device && isCameraTracked()) {
        _cameraTracker.onUnmapBuffer(device, resource);
    }
}


void Addon::onUpdateBuffer(
    device* device,
    const void* data,
    resource resource,
    uint64_t offset, uint64_t size)
{
    if (device == _device && isCameraTracked()) {
        _cameraTracker.onUpdateBuffer(device, data, resource, offset, size);
    }
}


void Addon::onDraw(command_list* cmdList)
{
    if (cmdList != _immediateContext || !isTracking()) {
        return;
    }

    if (isCameraTracked() && _sceneTracker.isSceneDepthBound()) {
        _cameraTracker.onSceneDraw();
    }

    if (_sceneTracker.onDraw()) {
        onCapturePoint(cmdList);
    }
}


void Addon::onCopy(command_list* cmdList, resource source)
{
    if (cmdList != _immediateContext || !isTracking()) {
        return;
    }

    if (_sceneTracker.onCopy(source)) {
        onCapturePoint(cmdList);
    }
}


void Addon::onCapturePoint(command_list* cmdList)
{
    const CameraTracker::Camera camera = _cameraTracker.getMainCamera();

    if (isHdEnabled() && isHdTile(camera)) {
        captureTile(cmdList, camera);
        return;
    }

    if (_captureRequested) {
        captureScene(cmdList, camera);
        _captureRequested = false;
    }
}


void Addon::onPresent(command_queue* queue)
{
    if (queue->get_device() != _device || _immediateContext == nullptr) {
        return;
    }

    _sceneTracker.onPresent();
    _cameraTracker.onPresent(!_hdInProgress);

#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    const CameraTracker::Camera camera = _cameraTracker.getReferenceCamera();

    if (isCameraTracked() && camera.valid) {
        const std::array<float, 3> right = { camera.right[0], camera.right[1], camera.right[2] };

        if (_rightHistory.size() < RIGHT_HISTORY_SIZE) {
            _rightHistory.push_back(right);
        }
        else {
            _rightHistory[_rightHistoryNext] = right;
            _rightHistoryNext = (_rightHistoryNext + 1) % RIGHT_HISTORY_SIZE;
        }
    }
#endif

    if (_captureRequested && ++_captureRequestFrames > MAX_CAPTURE_REQUEST_FRAMES) {
        Log::warning("scene not found, no screenshot taken");
        _captureRequested = false;
    }

    _captureManager.update((ID3D11DeviceContext*)_immediateContext->get_native());
    updateHdCapture();

    if (!isCameraTracked()) {
        _cameraTracker.forgetMappedBuffers();
    }
}


void Addon::onReshadePresent(effect_runtime* runtime)
{
    if (runtime->get_device() != _device) {
        return;
    }

    _overlay.onPresent();

    if (_overlay.isEditingKey() || _overlay.takeKeyChanged() ||
        !runtime->is_key_pressed(_config.screenshotKey)) {
        return;
    }

    if (_hdInProgress) {
        Log::warning("HD screenshot in progress, key press ignored");
        return;
    }

    if (_captureManager.getPendingCount() >= MAX_PENDING_CAPTURES) {
        Log::warning("too many screenshots in progress, key press ignored");
        return;
    }

    // Tracking starts with the next frame: the scene targets are found from
    // the first binding of the frame on
    _captureRequested = true;
    _captureRequestFrames = 0;
}


void Addon::onDrawOverlay(effect_runtime* runtime)
{
    Overlay::Status status;
    status.lastResult = _imageWriter.getLastResult();

    if (_hdCapture.getState() == HdCapture::State::Accumulating) {
        status.capture = "High resolution screenshot: " + std::to_string(_hdCapture.getTileCount()) + " tiles, " +
            std::to_string(_hdCapture.getOutputWidth()) + "x" + std::to_string(_hdCapture.getOutputHeight());
    }
    else if (_hdCapture.getState() == HdCapture::State::ReadingBack) {
        status.capture = "High resolution screenshot: reading back";
    }
    else if (_captureManager.getPendingCount() > 0) {
        status.capture = "Capturing...";
    }

#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    // Orientation of the game's camera, before the roll correction
    const CameraTracker::Camera camera = _cameraTracker.getReferenceCamera();
    if (isCameraTracked() && camera.valid) {
        const Horizon::Measure measure = Horizon::measure(camera, _config.up);
        char line[128];

        if (measure.valid) {
            std::snprintf(line, sizeof(line), "Game camera: roll %.2f, pitch %.2f", measure.roll, measure.pitch);
        }
        else {
            std::snprintf(line, sizeof(line), "Game camera: vertical, pitch %.2f", measure.pitch);
        }

        status.horizon = line;
    }

    status.calibration = _calibrationResult;
#endif

    const std::filesystem::path outputFolder = _config.getOutputFolder();

    if (_overlay.takeDumpRequest()) {
        _cameraTracker.requestDump();
    }

    bool changed = false;

#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    if (_overlay.takeCalibrationRequest()) {
        calibrateUp();
        changed = true;
    }
#endif

    if (_overlay.draw(runtime, _config, status) || changed) {
        _config.save();
        applyConfig();

        if (_config.getOutputFolder() != outputFolder) {
            Log::info("screenshots are saved to " + _config.getOutputFolder().u8string());
        }
    }
}


void Addon::applyConfig()
{
    _sceneTracker.setIncludeUi(_config.includeUi);

#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    switch (_config.cameraRoll) {
        case CameraRoll::Off:
            _cameraTracker.setRoll(CameraTracker::RollMode::Off, _config.up, 0.0f);
            break;

        case CameraRoll::Level:
            _cameraTracker.setRoll(CameraTracker::RollMode::Horizon, _config.up, 0.0f);
            break;

        case CameraRoll::Portrait:
            _cameraTracker.setRoll(CameraTracker::RollMode::Horizon, _config.up, 90.0f);
            break;

        case CameraRoll::Fixed:
            _cameraTracker.setRoll(CameraTracker::RollMode::Fixed, _config.up, _config.fixedRoll);
            break;
    }
#endif
}


#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
void Addon::calibrateUp()
{
    // The two right vectors furthest apart give the up vector
    const auto& history = _rightHistory;
    float best[3] = {};
    float bestLength = 0;

    for (size_t i = 0; i < history.size(); i++) {
        for (size_t j = i + 1; j < history.size(); j++) {
            const auto& a = history[i];
            const auto& b = history[j];
            const float up[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
            const float length = std::sqrt(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);

            if (length > bestLength) {
                bestLength = length;
                std::copy_n(up, 3, best);
            }
        }
    }

    if (bestLength < CALIBRATION_MIN_TURN) {
        _calibrationResult = "Not calibrated: look left and right first";
        return;
    }

    for (float& value : best) {
        value /= bestLength;
    }

    // All the right vectors must be horizontal: the camera did not roll
    for (const auto& right : history) {
        if (std::fabs(right[0] * best[0] + right[1] * best[1] + right[2] * best[2]) > CALIBRATION_MAX_ROLL) {
            _calibrationResult = "Not calibrated: the camera rolled, use a camera that does not roll";
            return;
        }
    }

    // The camera is upright: its up vector points to the same side as world up
    const CameraTracker::Camera camera = _cameraTracker.getReferenceCamera();
    const float side = best[0] * camera.up[0] + best[1] * camera.up[1] + best[2] * camera.up[2];

    for (int i = 0; i < 3; i++) {
        _config.up[i] = side < 0.0f ? -best[i] : best[i];
    }

    _rightHistory.clear();
    _rightHistoryNext = 0;
    _calibrationResult = "Calibrated";

    Log::info("up vector calibrated: " + formatFloat(_config.up[0]) + " " +
        formatFloat(_config.up[1]) + " " + formatFloat(_config.up[2]));
}
#endif


bool Addon::isHdEnabled() const
{
    return _config.captureHd && _hdAvailable;
}


bool Addon::isCameraTracked() const
{
#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    if (_config.cameraRoll != CameraRoll::Off) {
        return true;
    }
#endif

    // The camera is saved with the captures, and the ones of the normal frames are
    // needed to recognize the HD tiles
    return _captureRequested || isHdEnabled();
}


bool Addon::isTracking() const
{
    return isCameraTracked();
}


int Addon::getQuarterTurns() const
{
#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    // Portrait: world up is on the right of the screen, a counterclockwise
    // quarter turn puts it on top
    if (_config.cameraRoll == CameraRoll::Portrait) {
        return 1;
    }
#endif

    return 0;
}


std::filesystem::path Addon::reserveScreenshotPath() const
{
    const char* extension = _config.format == ImageFormat::Exr ? ".exr" : ".tiff";

    return FileUtil::reserveScreenshotPath(_config.getOutputFolder(), extension);
}


// Metadata of an image, without camera when it is unknown
ImageMetadata Addon::describeImage(const CameraTracker::Camera& camera, uint32_t hdZoom) const
{
    ImageMetadata image;
    image.software = "ED Screenshot " EDSCREENSHOT_VERSION_STRING;
    image.time = std::time(nullptr);

    if (!camera.valid) {
        Log::warning("camera not found, the screenshot is saved without it");
        return image;
    }

    CameraMetadata metadata;
    metadata.modVersion = EDSCREENSHOT_VERSION_STRING;
    metadata.time = image.time;
    std::copy_n(&camera.regs[0][0], 16, &metadata.viewProj[0][0]);
    std::copy_n(camera.regs[4], 4, metadata.register274);
    metadata.nearPlane = camera.nearPlane;
    metadata.renderWidth = _sceneTracker.getRenderWidth();
    metadata.renderHeight = _sceneTracker.getRenderHeight();
    metadata.quarterTurns = getQuarterTurns();
    metadata.hdZoom = hdZoom;
    metadata.includeUi = _config.includeUi;
    metadata.hasDepth = _config.captureDepth;

#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    float degrees = 0;

    if (_cameraTracker.getAppliedRoll(degrees)) {
        metadata.rollMode =
            _config.cameraRoll == CameraRoll::Level ? "level" :
            _config.cameraRoll == CameraRoll::Portrait ? "portrait" : "fixed";
        metadata.rollAngle = degrees;
    }
#endif

    image.camera = metadata.toText();

    return image;
}


void Addon::captureScene(command_list* cmdList, const CameraTracker::Camera& camera)
{
    const std::filesystem::path path = reserveScreenshotPath();

    auto* color = (ID3D11Resource*)_sceneTracker.getSceneColor().handle;
    auto* depth = _config.captureDepth ? (ID3D11Resource*)_sceneTracker.getSceneDepth().handle : nullptr;

    const bool success = _captureManager.capture(
        (ID3D11Device*)_device->get_native(),
        (ID3D11DeviceContext*)cmdList->get_native(),
        color,
        depth,
        path,
        _config.format,
        getQuarterTurns(),
        describeImage(camera, 1));

    if (success) {
        Log::info("capturing " + path.u8string() + " (" +
            std::to_string(_sceneTracker.getRenderWidth()) + "x" +
            std::to_string(_sceneTracker.getRenderHeight()) + ")");
    }
    else {
        std::error_code ec;
        std::filesystem::remove(path, ec);
    }
}


bool Addon::isHdTile(const CameraTracker::Camera& camera) const
{
    if (camera.isTile()) {
        return true;
    }

    // Tiles at the center of the image are not off-center: recognized by their zoom
    return _hdInProgress && camera.valid && _hdTileScale > 0.0f &&
        std::fabs(camera.scaleY / _hdTileScale - 1.0f) < HD_SCALE_TOLERANCE;
}


void Addon::captureTile(command_list* cmdList, const CameraTracker::Camera& tile)
{
    const bool firstTile = !_hdInProgress;

    _hdInProgress = true;
    _hdFramesWithoutTile = 0;

    const uint32_t width = _sceneTracker.getRenderWidth();
    const uint32_t height = _sceneTracker.getRenderHeight();
    auto* nativeDevice = (ID3D11Device*)_device->get_native();
    auto* nativeContext = (ID3D11DeviceContext*)cmdList->get_native();

    if (firstTile) {
        if (_hdCapture.getState() != HdCapture::State::Idle) {
            Log::warning("previous HD screenshot still in progress, new one ignored");
            return;
        }

        const CameraTracker::Camera reference = _cameraTracker.getReferenceCamera();

        if (!reference.valid) {
            Log::warning("HD screenshot started before any normal frame, ignored");
            return;
        }

        // The tiles are rendered with a 'zoom' times narrower field of view
        const float zoom = tile.scaleY / reference.scaleY;
        const uint32_t roundedZoom = (uint32_t)std::lround(zoom);

        Log::info("HD screenshot detected: zoom " + formatFloat(zoom) + ", tiles of " +
            std::to_string(width) + "x" + std::to_string(height));

        if (roundedZoom < 2 || std::fabs(zoom - (float)roundedZoom) > HD_ZOOM_TOLERANCE) {
            Log::warning("unexpected zoom for an HD screenshot, ignored");
            return;
        }

        // The camera of the whole image is the one of the normal frames
        if (!_hdCapture.begin(nativeDevice, reserveScreenshotPath(), _config.format, _config.captureDepth,
                width, height, roundedZoom, describeImage(reference, roundedZoom))) {
            return;
        }

        _hdReferenceScale = reference.scaleY;
        _hdTileScale = tile.scaleY;
        _hdQuarterTurns = getQuarterTurns();
    }

    if (_hdCapture.getState() != HdCapture::State::Accumulating) {
        return;
    }

    if (width != _hdCapture.getOutputWidth() / _hdCapture.getZoom() ||
        height != _hdCapture.getOutputHeight() / _hdCapture.getZoom()) {
        Log::warning("HD tile size changed, tile ignored");
        return;
    }

    // Position of the tile in the output image: the tile's NDC are the full
    // image's NDC scaled by 'zoom' and shifted by the off-center terms
    const float zoom = (float)_hdCapture.getZoom();

    const int offsetX = snapToEdges(
        (int)std::lround((zoom - 1.0f - tile.offCenterX) * 0.5f * (float)width),
        width, _hdCapture.getOutputWidth());

    const int offsetY = snapToEdges(
        (int)std::lround((zoom - 1.0f + tile.offCenterY) * 0.5f * (float)height),
        height, _hdCapture.getOutputHeight());

    auto* color = (ID3D11Resource*)_sceneTracker.getSceneColor().handle;
    auto* depth = (ID3D11Resource*)_sceneTracker.getSceneDepth().handle;

    if (_hdCapture.addTile(nativeDevice, nativeContext, color, depth, offsetX, offsetY)) {
        Log::info("HD tile " + std::to_string(_hdCapture.getTileCount()) +
            ": off-center (" + formatFloat(tile.offCenterX) + ", " + formatFloat(tile.offCenterY) +
            "), zoom " + formatFloat(tile.scaleY / _hdReferenceScale) +
            ", offset (" + std::to_string(offsetX) + ", " + std::to_string(offsetY) + ")");
    }
}


void Addon::updateHdCapture()
{
    if (_hdInProgress && ++_hdFramesWithoutTile > HD_END_FRAMES) {
        _hdInProgress = false;
        _hdReferenceScale = 0.0f;
        _hdTileScale = 0.0f;

        if (_hdCapture.getState() == HdCapture::State::Accumulating) {
            Log::info("HD screenshot complete: " + std::to_string(_hdCapture.getTileCount()) + " tiles, " +
                std::to_string(_hdCapture.getOutputWidth()) + "x" + std::to_string(_hdCapture.getOutputHeight()));

            _hdCapture.finish();
        }
    }

    if (_hdCapture.getState() != HdCapture::State::ReadingBack) {
        return;
    }

    ImageJob job;

    if (_hdCapture.update((ID3D11Device*)_device->get_native(), (ID3D11DeviceContext*)_immediateContext->get_native(), job)) {
        job.quarterTurns = _hdQuarterTurns;
        _imageWriter.push(std::move(job));
    }
}
