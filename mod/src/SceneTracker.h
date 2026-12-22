#pragma once

#include "util/ReShade.h"

#include <cstdint>


// Follows the render target bindings and draws of a frame to find the HDR
// scene targets, and the point where the scene is complete (all geometry,
// transparents and cockpit holograms drawn) but not post-processed yet.
//
// Frame structure (EDAA, docs/reverse-engineering.md, section 3):
//  1. G-buffer pass: 4 render targets + depth, RT3 becomes the HDR scene
//     (R11G11B10_FLOAT) and the depth is the scene depth
//  2. Lighting, sky, transparents... into the HDR scene
//  3. Copy of the HDR scene (refraction source)           <- capture point without the UI
//     Before Law & Disorder, followed by an exposure downsample into a
//     1/4 size R11G11B10 target (removed by the update)
//  4. Cockpit HUD and holograms into the HDR scene
//  5. Bloom: first draw into a 1/2 size R11G11B10 target  <- capture point with the UI
//  6. Tonemap into a render size RGBA8 target              <- same, when bloom is off
//
// No shader hash is used: they change with game updates and EDHM replaces
// some of the game's shaders.
class SceneTracker
{
public:
    void onBindRenderTargets(
        reshade::api::device* device,
        uint32_t count,
        const reshade::api::resource_view* rtvs,
        reshade::api::resource_view dsv);

    // Returns true for the first draw of the frame issued after the scene is complete
    bool onDraw();

    // Returns true when the copy of 'source', not executed yet, is the capture point
    bool onCopy(reshade::api::resource source);

    // Starts a new frame: the scene targets are found again in each frame
    void onPresent();

    // Capture with the cockpit HUD and holograms (after them) or without (before them)
    void setIncludeUi(bool includeUi) { _includeUi = includeUi; }

    // The scene depth is bound: the draw renders the scene's geometry
    bool isSceneDepthBound() const { return _sceneDepth.handle != 0 && _boundDepth == _sceneDepth; }

    reshade::api::resource getSceneColor() const { return _sceneColor; }
    reshade::api::resource getSceneDepth() const { return _sceneDepth; }
    uint32_t getRenderWidth() const { return _renderWidth; }
    uint32_t getRenderHeight() const { return _renderHeight; }

private:
    bool isFraction(uint32_t width, uint32_t divisor) const;

private:
    struct RenderTarget
    {
        reshade::api::resource resource = { 0 };
        uint32_t width = 0;
        uint32_t height = 0;
        reshade::api::format format = reshade::api::format::unknown;
    };

    // First render target and depth buffer currently bound
    RenderTarget _rt0;
    reshade::api::resource _boundDepth = { 0 };

    // Largest G-buffer seen in this frame
    reshade::api::resource _sceneColor = { 0 };
    reshade::api::resource _sceneDepth = { 0 };
    uint32_t _renderWidth = 0;
    uint32_t _renderHeight = 0;

    bool _sceneDrawn = false;    // A draw into the HDR scene happened
    bool _sceneCopied = false;   // The HDR scene was copied: the world is drawn
    bool _exposureDrawn = false; // The exposure downsample happened (before Law & Disorder)
    bool _sceneComplete = false; // Capture point reached

    bool _includeUi = true;      // Setting, kept across frames
};
