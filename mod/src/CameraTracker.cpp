#include "CameraTracker.h"

#include "util/Log.h"

#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
#include "Horizon.h"
#include "RollPatcher.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace reshade::api;


namespace
{
    // Float4 register indices in the camera buffer. Law & Disorder moved the
    // registers above ~c92 down by one.
    constexpr int REG_VIEW_PROJ = 269; // c269-c272
    constexpr int REG_CAMERA_POS = 274;
    constexpr int REG_COUNT = 280;     // Registers read, or patched (the game's shaders declare up to 334)

    constexpr uint64_t CAMERA_BUFFER_MIN_SIZE = REG_COUNT * 16;
    constexpr uint64_t DECODED_SIZE = (REG_CAMERA_POS + 1) * 16; // Updates are decoded, not patched

    // Small offscreen views (probes, target hologram) are off-center in normal
    // frames too, but have a near plane below 2 cm
    constexpr float TILE_MIN_NEAR_PLANE = 0.02f;
    constexpr float MIN_OFF_CENTER = 0.01f;

    // Keeps a bounded list of cameras per frame
    constexpr size_t MAX_CANDIDATES = 8;

    // A camera update belongs to the main camera when it looks within that
    // angle of the previous frame's main camera (cosine). Excludes the sun
    // occlusion view, which has the same projection.
    constexpr float MAIN_CAMERA_MIN_COS = 0.985f; // 10 degrees

#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    constexpr float DEG_TO_RAD = 0.0174532925f;

    // Camera to world rotations (axes in the columns, c232 has the camera
    // position in .w) and world to camera rotation (axes in the rows)
    constexpr int REG_CAMERA_TO_WORLD[] = { 228, 232 };
    constexpr int REG_WORLD_TO_CAMERA = 276;

    constexpr size_t MAX_SCAN_RESULTS = 64;
#endif


    const float* reg(const float* regs, int index)
    {
        return regs + 4 * index;
    }


#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    float* reg(float* regs, int index)
    {
        return regs + 4 * index;
    }
#endif


    float dot(const float* a, const float* b)
    {
        return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    }
}


bool CameraTracker::Camera::isTile() const
{
    return valid && nearPlane >= TILE_MIN_NEAR_PLANE &&
        (std::fabs(offCenterX) > MIN_OFF_CENTER || std::fabs(offCenterY) > MIN_OFF_CENTER);
}


void CameraTracker::onMapBuffer(
    device* device,
    resource resource,
    uint64_t offset, uint64_t size,
    map_access access,
    void** data)
{
    if (data == nullptr || *data == nullptr || access == map_access::read_only || offset != 0 ||
        device->get_api() != device_api::d3d11) {
        return;
    }

    const resource_desc desc = device->get_resource_desc(resource);

    if (desc.type != resource_type::buffer || (desc.usage & resource_usage::constant_buffer) == resource_usage::undefined) {
        return;
    }

    MappedBuffer mapped;
    mapped.data = *data;
    mapped.size = (size == 0 || size == UINT64_MAX) ? desc.buffer.size : size;
    mapped.camera = isCameraBuffer(device, resource) && mapped.size >= CAMERA_BUFFER_MIN_SIZE;

    std::lock_guard<std::mutex> lock(_mutex);

    bool needed = mapped.camera;
#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    needed |= _scanFrames > 0 || _rollMode != RollMode::Off;
#endif

    if (needed) {
        _mapped[resource.handle] = mapped;
    }
}


void CameraTracker::onUnmapBuffer(device*, resource resource)
{
    std::lock_guard<std::mutex> lock(_mutex);

    const auto it = _mapped.find(resource.handle);

    if (it == _mapped.end()) {
        return;
    }

    // Called before the actual Unmap: the memory is still mapped
    const MappedBuffer mapped = it->second;
    const float* regs = (const float*)mapped.data;
    _mapped.erase(it);

#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    if (_scanFrames > 0) {
        scan(regs, mapped.size, resource.handle);
    }
#endif

    const bool mainCamera = mapped.camera && decode(regs) && isMainCameraUpdate(_current.camera);

    if (mainCamera && _dumpRequested) {
        _dumpRequested = false;
        dump(regs);
    }

#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    if (_rollMode != RollMode::Off) {
        if (mainCamera) {
            updateRoll(_current.camera);
        }

        // The game's values are replaced
        roll((float*)mapped.data, mapped.size, mapped.camera, mainCamera);
    }
#endif
}


void CameraTracker::onUpdateBuffer(
    device* device,
    const void* data,
    resource resource,
    uint64_t offset, uint64_t size)
{
    if (data == nullptr || offset != 0 || size < DECODED_SIZE || !isCameraBuffer(device, resource)) {
        return;
    }

    std::lock_guard<std::mutex> lock(_mutex);
    decode((const float*)data);
}


void CameraTracker::onSceneDraw()
{
    std::lock_guard<std::mutex> lock(_mutex);

    if (!_hasCurrent) {
        return;
    }

    for (Candidate& candidate : _candidates) {
        if (std::memcmp(candidate.camera.regs, _current.camera.regs, sizeof(candidate.camera.regs)) == 0) {
            candidate.drawCount++;
            return;
        }
    }

    if (_candidates.size() < MAX_CANDIDATES) {
        _candidates.push_back(_current);
        _candidates.back().drawCount = 1;
    }
}


void CameraTracker::onPresent(bool updateReference)
{
    std::lock_guard<std::mutex> lock(_mutex);

    const Camera main = getMainCameraLocked();

    if (updateReference && main.valid && !main.isTile()) {
        _reference = main;
    }

    _lastMain = main;

#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    // The scan covers one whole frame after the request
    if (_scanFrames > 0 && --_scanFrames == 0) {
        Log::info("camera matrix scan: " + std::to_string(_scanResults.size()) + " blocks found");

        for (const std::string& result : _scanResults) {
            Log::info(result);
        }

        _scanResults.clear();
    }
#endif

    _candidates.clear();
}


void CameraTracker::forgetMappedBuffers()
{
    std::lock_guard<std::mutex> lock(_mutex);
    _mapped.clear();
}


CameraTracker::Camera CameraTracker::getMainCamera() const
{
    std::lock_guard<std::mutex> lock(_mutex);
    return getMainCameraLocked();
}


CameraTracker::Camera CameraTracker::getReferenceCamera() const
{
    std::lock_guard<std::mutex> lock(_mutex);
    return _reference;
}


#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
void CameraTracker::setRoll(RollMode mode, const float up[3], float angle)
{
    std::lock_guard<std::mutex> lock(_mutex);

    _rollMode = mode;
    std::copy_n(up, 3, _rollUp);
    _rollAngle = angle;
}


bool CameraTracker::getAppliedRoll(float& degrees) const
{
    std::lock_guard<std::mutex> lock(_mutex);
    degrees = _rollDegrees;

    return _rollMode != RollMode::Off && _rollActive;
}
#endif


void CameraTracker::requestDump()
{
    std::lock_guard<std::mutex> lock(_mutex);
    _dumpRequested = true;
#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    _scanFrames = 2;
    _scanResults.clear();
#endif
}


bool CameraTracker::isCameraBuffer(device* device, resource resource)
{
    if (device->get_api() != device_api::d3d11) {
        return false;
    }

    const resource_desc desc = device->get_resource_desc(resource);

    return desc.type == resource_type::buffer &&
        (desc.usage & resource_usage::constant_buffer) != resource_usage::undefined &&
        desc.buffer.size >= CAMERA_BUFFER_MIN_SIZE;
}


bool CameraTracker::decode(const float* regs)
{
    // Reverse-Z infinite perspective: c272 = (0, 0, near, 0)
    const float* r3 = reg(regs, REG_VIEW_PROJ + 3);

    if (r3[0] != 0.0f || r3[1] != 0.0f || r3[3] != 0.0f || !(r3[2] > 0.0f)) {
        return false;
    }

    // Columns of the 3x3 part: x and y hold the projection scales (plus the
    // off-center terms along the forward axis), w is the forward vector
    float colX[3], colY[3], forward[3];

    for (int i = 0; i < 3; i++) {
        const float* row = reg(regs, REG_VIEW_PROJ + i);
        colX[i] = row[0];
        colY[i] = row[1];
        forward[i] = row[3];
    }

    const float forwardLength = std::sqrt(dot(forward, forward));

    if (std::fabs(forwardLength - 1.0f) > 1e-3f) {
        return false;
    }

    Candidate& c = _current;
    std::memcpy(c.camera.regs[0], reg(regs, REG_VIEW_PROJ), 4 * 4 * sizeof(float));
    std::memcpy(c.camera.regs[4], reg(regs, REG_CAMERA_POS), 4 * sizeof(float));

    c.camera.offCenterX = dot(colX, forward);
    c.camera.offCenterY = dot(colY, forward);
    c.camera.scaleX = std::sqrt(std::max(0.0f, dot(colX, colX) - c.camera.offCenterX * c.camera.offCenterX));
    c.camera.scaleY = std::sqrt(std::max(0.0f, dot(colY, colY) - c.camera.offCenterY * c.camera.offCenterY));
    c.camera.nearPlane = r3[2];
    c.camera.valid = c.camera.scaleX > 0.0f && c.camera.scaleY > 0.0f;

    // Removing the off-center terms leaves the scaled right and up vectors
    for (int i = 0; i < 3; i++) {
        c.camera.forward[i] = forward[i] / forwardLength;

        if (c.camera.valid) {
            c.camera.right[i] = (colX[i] - c.camera.offCenterX * forward[i]) / c.camera.scaleX;
            c.camera.up[i] = (colY[i] - c.camera.offCenterY * forward[i]) / c.camera.scaleY;
        }
    }
    c.drawCount = 0;

    _hasCurrent = c.camera.valid;

    return _hasCurrent;
}


CameraTracker::Camera CameraTracker::getMainCameraLocked() const
{
    const Candidate* main = nullptr;

    for (const Candidate& candidate : _candidates) {
        if (!main || candidate.drawCount > main->drawCount) {
            main = &candidate;
        }
    }

    return main ? main->camera : Camera();
}


bool CameraTracker::isMainCameraUpdate(const Camera& camera) const
{
    return _lastMain.valid && camera.nearPlane >= TILE_MIN_NEAR_PLANE &&
        dot(camera.forward, _lastMain.forward) > MAIN_CAMERA_MIN_COS;
}


void CameraTracker::dump(const float* regs)
{
    const int ranges[][2] = { { 34, 47 }, { 228, 241 }, { 266, 279 } };

    for (const auto& range : ranges) {
        for (int i = range[0]; i <= range[1]; i++) {
            const float* r = reg(regs, i);
            char line[128];
            std::snprintf(line, sizeof(line), "c%d = (%.6f, %.6f, %.6f, %.6f)", i, r[0], r[1], r[2], r[3]);
            Log::info(line);
        }
    }
}


#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
void CameraTracker::updateRoll(const Camera& camera)
{
    float degrees = _rollAngle;
    _rollActive = true;

    if (_rollMode == RollMode::Horizon) {
        const Horizon::Measure measure = Horizon::measure(camera, _rollUp);

        // Rotating the camera axes by 'angle' around the forward axis turns
        // the roll into 'roll - angle'
        _rollActive = measure.valid;
        degrees = std::remainder(measure.roll - _rollAngle, 360.0f);
    }

    _rollDegrees = degrees;
    _rollCos = std::cos(degrees * DEG_TO_RAD);
    _rollSin = std::sin(degrees * DEG_TO_RAD);
    _rollCamera = camera;
}


void CameraTracker::roll(float* regs, uint64_t size, bool cameraBuffer, bool mainCamera)
{
    if (!_rollActive) {
        return;
    }

    const uint32_t count = (uint32_t)std::min<uint64_t>(size / 16, UINT32_MAX);

    for (const RollPatcher::Match& match : RollPatcher::find(regs, count, _rollCamera.scaleX, _rollCamera.scaleY)) {
        // In the camera buffer, c269-c272 is the view being drawn: other views
        // (sun occlusion) have the same projection
        if (cameraBuffer && !mainCamera && match.reg + 4 > REG_VIEW_PROJ && match.reg < REG_VIEW_PROJ + 4) {
            continue;
        }

        RollPatcher::roll(regs, match, _rollCos, _rollSin);
    }

    if (cameraBuffer) {
        for (int first : REG_CAMERA_TO_WORLD) {
            RollPatcher::rollRotation(reg(regs, first), true, _rollCamera.forward, _rollCos, _rollSin);
        }

        RollPatcher::rollRotation(reg(regs, REG_WORLD_TO_CAMERA), false, _rollCamera.forward, _rollCos, _rollSin);
    }
}


void CameraTracker::scan(const float* regs, uint64_t size, uint64_t handle)
{
    if (!_lastMain.valid || _scanResults.size() >= MAX_SCAN_RESULTS) {
        return;
    }

    const uint32_t count = (uint32_t)std::min<uint64_t>(size / 16, UINT32_MAX);

    for (const RollPatcher::Match& match : RollPatcher::find(regs, count, _lastMain.scaleX, _lastMain.scaleY)) {
        char line[192];
        std::snprintf(line, sizeof(line), "  buffer %llx (%llu bytes): c%u-c%u %s, vectors in %s",
            (unsigned long long)handle, (unsigned long long)size, match.reg, match.reg + 3,
            match.kind == RollPatcher::Kind::ViewProj ? "view-projection" : "inverse view-projection",
            match.columns ? "columns" : "rows");

        if (std::find(_scanResults.begin(), _scanResults.end(), line) == _scanResults.end() &&
            _scanResults.size() < MAX_SCAN_RESULTS) {
            _scanResults.push_back(line);
        }
    }
}
#endif
