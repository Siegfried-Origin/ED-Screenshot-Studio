#pragma once

#include <imgui.h>

#include <atomic>


// Interactive image viewer with pan / zoom and a Lightroom-like crop & rotate
// tool.
//
// Coordinate spaces:
// - Image space: source image pixels, origin at the top-left corner.
// - Rotated space: image space rotated by the crop angle around the image
//   center, origin at the image center. The crop rectangle is axis-aligned in
//   this space, and so is the on-screen display.
class ImageViewer
{
public:
    // Complete description of the crop / rotate transform. Self-contained so
    // it can be copied and used from other threads (e.g. for export).
    struct CropGeometry
    {
        float imageWidth  = 0.0f;
        float imageHeight = 0.0f;

        // Rotation in degrees (clockwise on screen).
        float angle = 0.0f;

        // Crop rectangle in rotated space.
        ImVec2 min = ImVec2(0.0f, 0.0f);
        ImVec2 max = ImVec2(0.0f, 0.0f);

        // Rotated space -> image space.
        ImVec2 toImage(const ImVec2& d) const;

        // Image space -> rotated space.
        ImVec2 toRotated(const ImVec2& p) const;

        // True when the geometry is the identity (no crop, no rotation).
        bool isIdentity() const;

        // Size in pixels of the cropped output image.
        unsigned int outputWidth() const;
        unsigned int outputHeight() const;

        // Maps the center of an output pixel to a (continuous) image-space
        // position.
        ImVec2 outputToImage(unsigned int x, unsigned int y) const;
    };

    // Requests a view and crop reset on the next draw (e.g. new image). Safe
    // to call from any thread.
    void requestReset() { _resetPending = true; }

    // Renders the viewer inside the current window, filling the remaining
    // content region.
    void draw(ImTextureID texture, float imageWidth, float imageHeight);

    // Renders the crop & rotate widgets (meant for the controls panel).
    void cropControls();

    CropGeometry cropGeometry() const { return _crop; }

    bool cropMode() const { return _cropMode; }

private:
    enum class DragMode
    {
        None,
        Pan,
        Move,
        Resize,
        Rotate
    };

    enum HandleBits
    {
        HandleLeft   = 1 << 0,
        HandleRight  = 1 << 1,
        HandleTop    = 1 << 2,
        HandleBottom = 1 << 3
    };

    void resetCrop(float imageWidth, float imageHeight);
    void setCropMode(bool enabled);
    void setAngle(float angle);

    // Current crop aspect ratio (width / height), <= 0 when unconstrained.
    float aspectRatio() const;

    // Sets the crop to the largest rectangle of the current aspect ratio that
    // fits in the image, then constrains it for the current angle.
    void applyAspectRatio();

    // Moves the crop toward the target rectangle with a single, uniform
    // interpolation (keeps the aspect ratio when both rectangles share it).
    void approachCropUniform(const ImVec2& targetMin, const ImVec2& targetMax);

    // True when the rectangle (rotated space) lies entirely inside the image.
    bool cropFits(const ImVec2& min, const ImVec2& max) const;

    // Moves the crop toward the target rectangle as far as possible while
    // staying inside the image.
    void approachCrop(const ImVec2& targetMin, const ImVec2& targetMax);

    // Forces _crop inside the image: moves its center inside the image then
    // shrinks it, keeping its aspect ratio, until it fits.
    void constrainCrop();

    // Bounds, in rotated space, of the content shown by the viewer: the crop
    // rectangle in normal mode, the whole rotated image in crop mode.
    void contentBounds(ImVec2& min, ImVec2& max) const;

    // Fits the content in the canvas. In crop mode a margin is kept around the
    // image so there is room outside of it to grab for rotation.
    void fitToCanvas(const ImVec2& canvasSize, const ImVec2& contentSize);
    void clampView(const ImVec2& canvasSize, const ImVec2& contentSize);

    // Hit-test of the crop rectangle on screen. Returns HandleBits for
    // handles (a band on both sides of the border, larger at the corners),
    // 0 when inside, -1 when outside (rotation area).
    int hitTestCrop(const ImVec2& mouse, const ImVec2& cropMin, const ImVec2& cropMax) const;

    void drawCropOverlay(
        ImDrawList* drawList,
        const ImVec2& canvasMin,
        const ImVec2& canvasMax,
        const ImVec2& cropMin,
        const ImVec2& cropMax
    ) const;

    std::atomic<bool> _resetPending = true;

    CropGeometry _crop;

    // Crop rectangle as last requested by the user. Rotation is always
    // constrained from it so the crop grows back when the angle decreases.
    ImVec2 _requestedMin = ImVec2(0.0f, 0.0f);
    ImVec2 _requestedMax = ImVec2(0.0f, 0.0f);

    bool _cropMode = false;

    // Aspect ratio selection (index into the presets, see ImageViewer.cpp).
    int _ratioPreset = 0;
    bool _ratioPortrait = false;
    float _customRatioX = 1.0f;
    float _customRatioY = 1.0f;

    // View state.
    // _viewZoom is the scale in screen-pixels per image-pixel.
    // _viewOffset is the screen position of the content's top-left corner,
    // relative to the canvas' top-left corner.
    float  _viewZoom = 1.0f;
    ImVec2 _viewOffset = ImVec2(0.0f, 0.0f);

    // When true the content is fitted to the canvas every frame. Set to
    // false as soon as the user pans or zooms.
    bool _viewFitting = true;

    ImVec2 _prevCanvasSize = ImVec2(0.0f, 0.0f);

    // Zoom constraints (screen-pixels per image-pixel).
    float _viewMaxZoom = 4.0f;
    float _viewMinImageSize = 300.0f;

    // Interaction state.
    DragMode _dragMode = DragMode::None;
    int _dragHandles = 0;
    float _dragStartAngle = 0.0f;
    float _dragStartMouseAngle = 0.0f;
    ImVec2 _dragStartMouse = ImVec2(0.0f, 0.0f);
    ImVec2 _dragStartMin = ImVec2(0.0f, 0.0f);
    ImVec2 _dragStartMax = ImVec2(0.0f, 0.0f);

    // Rotation drag: fixed screen pivot, and view frozen for the whole drag
    // (zoom and screen position of the image center) so the image does not
    // jump around while the rotated bounds change.
    ImVec2 _rotatePivot = ImVec2(0.0f, 0.0f);
    ImVec2 _rotateOrigin = ImVec2(0.0f, 0.0f);
    float  _rotateZoom = 1.0f;

    static constexpr float MaxAngle = 45.0f;
    static constexpr float EdgeGrabDistance = 8.0f;
    static constexpr float CornerGrabDistance = 16.0f;
    static constexpr float CropModePadding = 48.0f;
    static constexpr float MinCropSize = 16.0f;
};
