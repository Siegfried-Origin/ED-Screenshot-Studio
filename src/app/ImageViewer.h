#pragma once

#include <app/CompositionGrid.h>
#include <app/ViewerTool.h>

#include <imgui.h>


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

        // Fine rotation in degrees (clockwise on screen).
        float angle = 0.0f;

        // Additional clockwise 90 degree rotations, in [0, 3].
        int quarterTurns = 0;

        // Crop rectangle in rotated space.
        ImVec2 min = ImVec2(0.0f, 0.0f);
        ImVec2 max = ImVec2(0.0f, 0.0f);

        // Cosine and sine of the total rotation (quarter turns + angle),
        // exact for the quarter turns.
        void rotation(float& c, float& s) const;

        // Image size once rotated by the quarter turns only.
        float orientedWidth() const  { return (quarterTurns & 1) ? imageHeight : imageWidth; }
        float orientedHeight() const { return (quarterTurns & 1) ? imageWidth : imageHeight; }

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

    // Everything the crop tool edits: the crop geometry with the state needed
    // to go on editing it.
    struct CropState
    {
        CropGeometry geometry;

        // Crop rectangle as last requested by the user. Rotation is always
        // constrained from it so the crop grows back when the angle
        // decreases.
        ImVec2 requestedMin = ImVec2(0.0f, 0.0f);
        ImVec2 requestedMax = ImVec2(0.0f, 0.0f);

        // Aspect ratio selection (index into the presets, see
        // ImageViewer.cpp).
        int ratioPreset = 0;
        bool ratioPortrait = false;
        float customRatioX = 1.0f;
        float customRatioY = 1.0f;
    };

    // Number of aspect ratio presets.
    static int ratioPresetCount();

    // Resets the view and the crop for a new image.
    void reset(float imageWidth, float imageHeight);

    // Renders the viewer inside the current window, filling the remaining
    // content region.
    void draw(ImTextureID texture, float imageWidth, float imageHeight);

    // Renders the crop & rotate widgets (meant for the controls panel).
    void cropControls();

    CropGeometry cropGeometry() const { return _crop; }

    // Saves and restores the crop, e.g. to undo its changes. The states of an
    // image of another size, or invalid, are ignored.
    CropState cropState() const;
    void setCropState(const CropState& state);

    bool cropMode() const { return _cropMode; }
    void setCropMode(bool enabled);

    // Straightening: while enabled in the crop mode, the user draws a line on
    // the image, which is rotated to make it horizontal or vertical. Ends with
    // the line. Dragging with the Ctrl key does the same at any time.
    bool straightenMode() const { return _straightenMode; }
    void setStraightenMode(bool enabled) { _straightenMode = enabled && _cropMode; }

    // Composition guides of the crop mode: next kind, or next orientation.
    void nextCompositionGrid();
    void flipCompositionGrid();

    // Focus picking: while enabled, a left click (or drag) on the image
    // picks the focus point of the depth of field instead of panning.
    // Exclusive with the crop mode.
    bool focusPickMode() const { return _focusPickMode; }
    void setFocusPickMode(bool enabled);

    // Image-space position picked since the last call, if any.
    bool takeFocusPick(ImVec2& imagePoint);

    // Focus point (image space), shown on the image while picking.
    void setFocusPoint(const ImVec2& imagePoint) { _focusPoint = imagePoint; }

    // Tool edited on the image outside of the crop and focus picking modes,
    // nullptr for none. It must stay valid until another one is set.
    void setTool(ViewerTool* tool);

    // Shows a checkerboard behind the transparent parts of the image.
    void setTransparent(bool transparent) { _transparent = transparent; }

    // Resets crop, rotation and orientation.
    void resetCrop();

    // Rotates the image by 90 degrees, the crop rectangle follows.
    void rotate90(bool clockwise);

    // View commands. Zoom changes are applied about the canvas center on the
    // next draw.
    void fitView() { _viewFitting = true; }
    void actualPixels() { _actualPixelsPending = true; }
    void zoomIn() { ++_zoomStepsPending; }
    void zoomOut() { --_zoomStepsPending; }

    // Current zoom (screen pixels per image pixel).
    float viewZoom() const { return _viewZoom; }

private:
    enum class DragMode
    {
        None,
        Pan,
        Move,
        Resize,
        Rotate,
        Straighten,
        Pick,
        Tool
    };

    enum HandleBits
    {
        HandleLeft   = 1 << 0,
        HandleRight  = 1 << 1,
        HandleTop    = 1 << 2,
        HandleBottom = 1 << 3
    };

    void resetCrop(float imageWidth, float imageHeight);
    void setAngle(float angle);

    // Angle making the line from the start of the drag to a screen position
    // horizontal or vertical, whichever is the closest. Unchanged when the
    // line is too short.
    float straightenedAngle(const ImVec2& mouse) const;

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

    // Sets the zoom, keeping the content point under the given canvas
    // position (relative to the canvas' top-left corner) in place.
    void zoomAbout(const ImVec2& canvasPoint, float zoom, const ImVec2& contentSize);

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

    CropGeometry _crop;

    // Crop rectangle as last requested by the user. Rotation is always
    // constrained from it so the crop grows back when the angle decreases.
    ImVec2 _requestedMin = ImVec2(0.0f, 0.0f);
    ImVec2 _requestedMax = ImVec2(0.0f, 0.0f);

    bool _cropMode = false;
    bool _straightenMode = false;

    // Guides of the crop mode. They belong to the user, not to the image.
    CompositionGrid _compositionGrid = CompositionGrid::Thirds;
    int _compositionGridOrientation = 0;

    // Focus picking state.
    bool _focusPickMode = false;
    bool _hasFocusPick = false;
    ImVec2 _focusPick = ImVec2(0.0f, 0.0f);
    ImVec2 _focusPoint = ImVec2(0.0f, 0.0f);

    ViewerTool* _tool = nullptr;

    bool _transparent = false;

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

    // Pending view commands (see zoomIn() and actualPixels()).
    int  _zoomStepsPending = 0;
    bool _actualPixelsPending = false;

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

    // Screen distances, in pixels at 100% display scale.
    static constexpr float EdgeGrabDistance = 8.0f;
    static constexpr float CornerGrabDistance = 16.0f;
    static constexpr float CropModePadding = 48.0f;
    static constexpr float MinStraightenLength = 12.0f;

    // Zoom in / out steps: zoom levels are powers of 2^(1 / ZoomStepsPerOctave)
    // so 100% is always one of them.
    static constexpr int ZoomStepsPerOctave = 4;
    static constexpr float MinCropSize = 16.0f;
};
