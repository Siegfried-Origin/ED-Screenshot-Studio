#include "SceneTracker.h"

using namespace reshade::api;


void SceneTracker::onBindRenderTargets(
    device* device,
    uint32_t count,
    const resource_view* rtvs,
    resource_view dsv)
{
    // D3D11 binds always report 8 slots, empty ones included
    _rt0 = RenderTarget();

    for (uint32_t i = 0; i < count; i++) {
        if (rtvs[i].handle != 0) {
            const resource res = device->get_resource_from_view(rtvs[i]);
            const resource_desc desc = device->get_resource_desc(res);

            _rt0.resource = res;
            _rt0.width = desc.texture.width;
            _rt0.height = desc.texture.height;
            _rt0.format = desc.texture.format;
            break;
        }
    }

    const resource depth = dsv.handle != 0 ? device->get_resource_from_view(dsv) : resource { 0 };
    _boundDepth = depth;

    if (depth.handle == 0 || count < 4 || rtvs[3].handle == 0) {
        return;
    }

    if (depth == _sceneDepth) {
        return;
    }

    const resource_desc depthDesc = device->get_resource_desc(depth);

    if (depthDesc.type != resource_type::texture_2d || depthDesc.texture.samples > 1) {
        return;
    }

    // G-buffer: at least 4 render targets of the depth buffer's size.
    // Shadow passes bind the depth with empty color slots.
    uint32_t gbufferTargets = 0;

    for (uint32_t i = 0; i < count; i++) {
        if (rtvs[i].handle == 0) {
            continue;
        }

        const resource_desc desc = device->get_resource_desc(device->get_resource_from_view(rtvs[i]));

        if (desc.type != resource_type::texture_2d ||
            desc.texture.width != depthDesc.texture.width ||
            desc.texture.height != depthDesc.texture.height) {
            return;
        }

        gbufferTargets++;
    }

    // A small reflection probe scene (256x256) is rendered the same way: keep the largest
    const uint64_t area = (uint64_t)depthDesc.texture.width * depthDesc.texture.height;

    if (gbufferTargets >= 4 && area > (uint64_t)_renderWidth * _renderHeight) {
        _sceneColor = device->get_resource_from_view(rtvs[3]);
        _sceneDepth = depth;
        _renderWidth = depthDesc.texture.width;
        _renderHeight = depthDesc.texture.height;
    }
}


bool SceneTracker::onDraw()
{
    if (_sceneComplete || _sceneColor.handle == 0 || _rt0.resource.handle == 0) {
        return false;
    }

    if (_rt0.resource == _sceneColor) {
        _sceneDrawn = true;
        return false;
    }

    if (!_sceneDrawn) {
        return false;
    }

    const bool hdrTarget = _rt0.format == format::r11g11b10_float;
    const bool worldDone = _sceneCopied || _exposureDrawn;

    // Before Law & Disorder, an exposure downsample followed the scene copy.
    // Fallback when the copy is not seen.
    if (!worldDone && hdrTarget && isFraction(_rt0.width, 4)) {
        _exposureDrawn = true;
        _sceneComplete = !_includeUi;
        return _sceneComplete;
    }

    const bool bloom = worldDone && hdrTarget && isFraction(_rt0.width, 2);

    const bool tonemap =
        worldDone &&
        _rt0.width == _renderWidth &&
        _rt0.height == _renderHeight &&
        (_rt0.format == format::r8g8b8a8_typeless ||
         _rt0.format == format::r8g8b8a8_unorm ||
         _rt0.format == format::r8g8b8a8_unorm_srgb);

    _sceneComplete = bloom || tonemap;

    return _sceneComplete;
}


bool SceneTracker::onCopy(resource source)
{
    if (_sceneCopied || _sceneComplete || !_sceneDrawn || _sceneColor.handle == 0 || source != _sceneColor) {
        return false;
    }

    _sceneCopied = true;
    _sceneComplete = !_includeUi;

    return _sceneComplete;
}


void SceneTracker::onPresent()
{
    const bool includeUi = _includeUi;
    *this = SceneTracker();
    _includeUi = includeUi;
}


bool SceneTracker::isFraction(uint32_t width, uint32_t divisor) const
{
    // Downsampled sizes are rounded, allow a few pixels of difference
    const int64_t diff = (int64_t)width * divisor - (int64_t)_renderWidth;

    return diff >= -(int64_t)divisor && diff <= (int64_t)divisor;
}
