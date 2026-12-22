#pragma once

#include "util/ReShade.h"

#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>


// Decodes the updates of the game's camera constant buffer (cb1) and finds
// the main camera of each frame: the perspective camera used by the most
// draws into the scene depth (shadow views, the HUD... draw elsewhere).
//
// Layout (EDAA, docs/reverse-engineering.md, section 1): c269-c272 is the
// view-projection matrix of the view being drawn, camera relative, row-vector
// convention. For a reverse-Z infinite perspective, c272 = (0, 0, near, 0),
// the w column is the camera forward vector and the x/y columns give the
// projection scales.
//
// During a high resolution screenshot (Alt+F10), the game renders the image
// as tiles, one per frame, with a zoomed and off-center projection.
//
// With EDSCREENSHOT_EXPERIMENTAL_CAMERA, the tracker can also roll the main
// camera around its forward axis, by patching the buffer before the game's
// Unmap: the game renders the scene with a level horizon (or a vertical one, for
// portrait screenshots). Without it, the camera is only read.
class CameraTracker
{
public:
    struct Camera
    {
        bool valid = false;
        float scaleX = 0;     // Projection scales: 1 / tan(fov / 2)
        float scaleY = 0;
        float offCenterX = 0; // Off-center terms, in NDC of the view
        float offCenterY = 0;
        float nearPlane = 0;

        // Camera axes in the game's world frame (local to the station, ship
        // or planet surface): x right, y up, z forward on screen
        float right[3] = {};
        float up[3] = {};
        float forward[3] = {};

        // Registers of the game: c269-c272 and c274
        float regs[5][4] = {};

        bool isTile() const;
    };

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

    // A draw into the scene depth was issued with the current camera
    void onSceneDraw();

    // 'updateReference': the frame is a normal frame, its main camera
    // becomes the reference
    void onPresent(bool updateReference);

    // The updates are no longer followed: the end of the ones in progress will
    // not be seen
    void forgetMappedBuffers();

    // Main camera of the frame in progress, from the draws issued so far
    Camera getMainCamera() const;

    // Main camera of the last frame that was not a high resolution tile.
    // Reference for the zoom factor of the tiles.
    Camera getReferenceCamera() const;

#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    enum class RollMode
    {
        Off,
        Horizon, // World 'up' makes 'angle' degrees with the top of the screen (see Horizon::Measure::roll)
        Fixed    // The game's camera is rolled by 'angle' degrees, clockwise
    };

    // Rolls the main camera. The decoded cameras stay the game's, not rolled.
    void setRoll(RollMode mode, const float up[3], float angle);

    // Rotation applied to the main camera, in degrees. False when there is none.
    bool getAppliedRoll(float& degrees) const;
#endif

    // Writes the camera registers of the next main camera update to the log, and
    // with EDSCREENSHOT_EXPERIMENTAL_CAMERA the camera matrices found in any
    // constant buffer during the next frame
    void requestDump();

private:
    struct Candidate
    {
        Camera camera;     // Its registers identify a camera update
        uint32_t drawCount = 0;
    };

    static bool isCameraBuffer(reshade::api::device* device, reshade::api::resource resource);
    bool decode(const float* regs);
    Camera getMainCameraLocked() const;
    bool isMainCameraUpdate(const Camera& camera) const;
#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    void updateRoll(const Camera& camera);
    void roll(float* regs, uint64_t size, bool cameraBuffer, bool mainCamera);
    void scan(const float* regs, uint64_t size, uint64_t handle);
#endif
    static void dump(const float* regs);

private:
    mutable std::mutex _mutex;

    struct MappedBuffer
    {
        void* data = nullptr;
        uint64_t size = 0;
        bool camera = false; // The camera buffer (cb1)
    };

    // Constant buffers mapped for writing, until Unmap: resource -> CPU pointer
    std::unordered_map<uint64_t, MappedBuffer> _mapped;

    Candidate _current;        // Last perspective camera written to the buffer
    bool _hasCurrent = false;
    std::vector<Candidate> _candidates; // Cameras used by scene draws in this frame
    Camera _reference;
    Camera _lastMain;          // Main camera of the previous frame

#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    RollMode _rollMode = RollMode::Off;
    float _rollUp[3] = {};
    float _rollAngle = 0;

    // Roll of the main camera, updated with each of its updates, applied to
    // every copy of its matrices until the next one
    bool _rollActive = false;
    float _rollDegrees = 0;
    float _rollCos = 1;
    float _rollSin = 0;
    Camera _rollCamera;        // Game's camera the roll was computed for
#endif

    bool _dumpRequested = false;
#ifdef EDSCREENSHOT_EXPERIMENTAL_CAMERA
    uint32_t _scanFrames = 0;  // Frames left to scan the constant buffers
    std::vector<std::string> _scanResults;
#endif
};
