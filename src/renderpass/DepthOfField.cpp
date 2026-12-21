#include <renderpass/DepthOfField.h>

#include <vkutils/util.h>

#include <algorithm>
#include <cmath>


namespace {

// The processing resolution is the largest power of 2 fraction of the full
// resolution, at most half, whose largest side does not exceed this size.
constexpr uint32_t DOF_MAX_PROCESSING_SIZE = 2048;

// Largest circle of confusion radius, as a fraction of the largest side of
// the image.
constexpr float DOF_MAX_RADIUS_RATIO = 0.02f;

} // namespace


DepthOfField::DepthOfField(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    VkFormat outputFormat,
    const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags)
    : IRenderPass(device, pipelineCache)
{
    const VkShaderStageFlags internalFlags = internalStageFlags();

    _pipelinePrepare = new PipelineDepthOfFieldPrepare(
        _device,
        _pipelineCache,
        outputFormat,
        { stageFlags[INPUT_IMAGE], stageFlags[INPUT_ZBUFFER], stageFlags[DOF_PARAMS] }
    );

    _pipelineTiles = new PipelineDepthOfFieldTiles(
        _device,
        _pipelineCache,
        DepthOfFieldResources::TILES_FORMAT,
        { internalFlags, stageFlags[DOF_PARAMS] }
    );

    _pipelineGather = new PipelineDepthOfFieldGather(
        _device,
        _pipelineCache,
        outputFormat,
        { internalFlags, internalFlags, stageFlags[DOF_PARAMS] }
    );

    _pipelineScatter = new PipelineDepthOfFieldScatter(
        _device,
        _pipelineCache,
        outputFormat,
        { internalFlags, internalFlags, internalFlags, stageFlags[DOF_PARAMS] }
    );

    _pipelineComposite = new PipelineDepthOfFieldComposite(
        _device,
        _pipelineCache,
        outputFormat,
        { stageFlags[INPUT_IMAGE], stageFlags[INPUT_ZBUFFER], internalFlags, internalFlags, internalFlags, stageFlags[DOF_PARAMS] }
    );
}


DepthOfField::~DepthOfField()
{
    delete _pipelinePrepare;
    delete _pipelineTiles;
    delete _pipelineGather;
    delete _pipelineScatter;
    delete _pipelineComposite;
}


void DepthOfField::resize(uint32_t width, uint32_t height)
{
    const uint32_t factor = downscale(width, height);
    const uint32_t tile = tileSize(width, height);

    const uint32_t processingWidth  = (width  + factor - 1) / factor;
    const uint32_t processingHeight = (height + factor - 1) / factor;

    _pipelinePrepare    ->resize(processingWidth, processingHeight);
    _pipelineTiles      ->resize((processingWidth + tile - 1) / tile, (processingHeight + tile - 1) / tile);
    _pipelineGather     ->resize(processingWidth, processingHeight);
    _pipelineScatter    ->resize(processingWidth, processingHeight);
    _pipelineComposite  ->resize(width, height);
}


void DepthOfField::cmdRender(
    VkCommandBuffer commandBuffer,
    const DescriptorSetCombinedImageSampler& input,
    const DescriptorSetCombinedImageSampler& zbuffer,
    const DescriptorSetUniformBuffer& dofParams,
    DepthOfFieldResources& internalResources,
    VkImageView target) const
{
    GPU::Image& prepared    = internalResources.prepared();
    GPU::Image& highlights  = internalResources.highlights();
    GPU::Image& tiles       = internalResources.tiles();
    GPU::Image& background  = internalResources.background();
    GPU::Image& foreground  = internalResources.foreground();
    GPU::Image& scatter     = internalResources.scatter();

    // All the internal images are entirely overwritten.
    for (GPU::Image* image : { &prepared, &highlights, &tiles, &background, &foreground, &scatter }) {
        image->resetImageAccess();
    }

    // Downscale, circle of confusion and highlights
    GPU::Image::cmdBarrierTransition(
        { &prepared, &highlights },
        commandBuffer,
        PipelineDepthOfFieldPrepare::targetStageMask(),
        PipelineDepthOfFieldPrepare::targetAccessMask(),
        PipelineDepthOfFieldPrepare::targetLayout()
    );

    _pipelinePrepare->cmdRender(
        commandBuffer,
        input,
        zbuffer,
        dofParams,
        prepared.imageView(),
        highlights.imageView()
    );

    // The prepared image is read by the tiles, the gather and the scatter.
    prepared.cmdBarrierTransition(
        commandBuffer,
        PipelineDepthOfFieldTiles::inputStageMask() | PipelineDepthOfFieldScatter::inputStageMask(),
        PipelineDepthOfFieldTiles::inputAccessMask(),
        PipelineDepthOfFieldTiles::inputLayout()
    );

    highlights.cmdBarrierTransition(
        commandBuffer,
        PipelineDepthOfFieldScatter::inputStageMask(),
        PipelineDepthOfFieldScatter::inputAccessMask(),
        PipelineDepthOfFieldScatter::inputLayout()
    );

    // Max CoC tiles
    tiles.cmdBarrierTransition(
        commandBuffer,
        PipelineDepthOfFieldTiles::targetStageMask(),
        PipelineDepthOfFieldTiles::targetAccessMask(),
        PipelineDepthOfFieldTiles::targetLayout()
    );

    _pipelineTiles->cmdRender(
        commandBuffer,
        internalResources.preparedSource(),
        dofParams,
        tiles.imageView()
    );

    tiles.cmdBarrierTransition(
        commandBuffer,
        PipelineDepthOfFieldGather::inputStageMask(),
        PipelineDepthOfFieldGather::inputAccessMask(),
        PipelineDepthOfFieldGather::inputLayout()
    );

    // Bokeh filter
    GPU::Image::cmdBarrierTransition(
        { &background, &foreground },
        commandBuffer,
        PipelineDepthOfFieldGather::targetStageMask(),
        PipelineDepthOfFieldGather::targetAccessMask(),
        PipelineDepthOfFieldGather::targetLayout()
    );

    _pipelineGather->cmdRender(
        commandBuffer,
        internalResources.preparedSource(),
        internalResources.tilesSource(),
        dofParams,
        background.imageView(),
        foreground.imageView()
    );

    // The foreground is read by the scatter and the composite.
    GPU::Image::cmdBarrierTransition(
        { &background, &foreground },
        commandBuffer,
        PipelineDepthOfFieldComposite::inputStageMask() | PipelineDepthOfFieldScatter::inputStageMask(),
        PipelineDepthOfFieldComposite::inputAccessMask(),
        PipelineDepthOfFieldComposite::inputLayout()
    );

    // Highlights sprites, the target is cleared even without highlights
    // (layered mode).
    scatter.cmdBarrierTransition(
        commandBuffer,
        PipelineDepthOfFieldScatter::targetStageMask(),
        PipelineDepthOfFieldScatter::targetAccessMask(),
        PipelineDepthOfFieldScatter::targetLayout()
    );

    _pipelineScatter->cmdRender(
        commandBuffer,
        internalResources.highlightsSource(),
        internalResources.preparedSource(),
        internalResources.foregroundSource(),
        dofParams,
        scatter.imageView()
    );

    scatter.cmdBarrierTransition(
        commandBuffer,
        PipelineDepthOfFieldComposite::inputStageMask(),
        PipelineDepthOfFieldComposite::inputAccessMask(),
        PipelineDepthOfFieldComposite::inputLayout()
    );

    // Composite with the sharp image, at full resolution
    _pipelineComposite->cmdRender(
        commandBuffer,
        input,
        zbuffer,
        internalResources.backgroundSource(),
        internalResources.foregroundSource(),
        internalResources.scatterSource(),
        dofParams,
        target
    );
}


uint32_t DepthOfField::downscale(uint32_t width, uint32_t height)
{
    const uint32_t size = std::max(width, height);

    uint32_t factor = 2;

    while (size / factor > DOF_MAX_PROCESSING_SIZE) {
        factor *= 2;
    }

    return factor;
}


float DepthOfField::maxRadius(uint32_t width, uint32_t height)
{
    return DOF_MAX_RADIUS_RATIO * (float)std::max(width, height);
}


uint32_t DepthOfField::tileSize(uint32_t width, uint32_t height)
{
    const float radius = maxRadius(width, height) / (float)downscale(width, height);

    return std::max(1u, (uint32_t)std::ceil(radius));
}


// ----------------------------------------------------------------------------
// Internal resources for the depth of field effect
// ----------------------------------------------------------------------------

DepthOfFieldResources::DepthOfFieldResources(
    const GPU::Device& device,
    const GPU::DescriptorPool& descriptorPool,
    VkFormat format)
    : _device(device)
    , _format(format)
{
    // Bilinear: the bokeh filter samples between pixels and the composite
    // upscales the layers.
    const VkSamplerCreateInfo samplerCreateInfo = {
        VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, nullptr, 0,  // sType, pNext, flags
        VK_FILTER_LINEAR, VK_FILTER_LINEAR,                 // magFilter, minFilter
        VK_SAMPLER_MIPMAP_MODE_NEAREST,                     // mipmapMode
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,              // addressModeU
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,              // addressModeV
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,              // addressModeW
        0.f,                                                // mipLodBias
        VK_FALSE,                                           // anisotropyEnable
        0.f,                                                // maxAnisotropy
        VK_FALSE,                                           // compareEnable
        VK_COMPARE_OP_ALWAYS,                               // compareOp
        0.f,                                                // minLod
        0.f,                                                // maxLod
        VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK,            // borderColor
        VK_FALSE                                            // unnormalizedCoordinates
    };

    VK_THROW_IF_FAILED(vkCreateSampler(_device.device(), &samplerCreateInfo, nullptr, &_sampler));

    for (DescriptorSetCombinedImageSampler** descriptor : {
        &_preparedDescriptor,
        &_highlightsDescriptor,
        &_tilesDescriptor,
        &_backgroundDescriptor,
        &_foregroundDescriptor,
        &_scatterDescriptor }) {
        *descriptor = new DescriptorSetCombinedImageSampler(
            _device,
            descriptorPool,
            DepthOfField::internalStageFlags()
        );
    }
}


DepthOfFieldResources::~DepthOfFieldResources()
{
    destroyImages();

    vkDestroySampler(_device.device(), _sampler, nullptr);

    delete _preparedDescriptor;
    delete _highlightsDescriptor;
    delete _tilesDescriptor;
    delete _backgroundDescriptor;
    delete _foregroundDescriptor;
    delete _scatterDescriptor;
}


void DepthOfFieldResources::resize(uint32_t width, uint32_t height)
{
    destroyImages();
    createImages(width, height);
}


std::vector<std::vector<VkDescriptorSetLayoutBinding>> DepthOfFieldResources::layoutBindings()
{
    return std::vector<std::vector<VkDescriptorSetLayoutBinding>>(
        6,  // Prepared, highlights, tiles, background, foreground, scatter
        DescriptorSetCombinedImageSampler::layoutBindings(DepthOfField::internalStageFlags())
    );
}


void DepthOfFieldResources::createImages(uint32_t width, uint32_t height)
{
    const uint32_t factor = DepthOfField::downscale(width, height);
    const uint32_t tile = DepthOfField::tileSize(width, height);

    const uint32_t processingWidth  = (width  + factor - 1) / factor;
    const uint32_t processingHeight = (height + factor - 1) / factor;

    const VkImageUsageFlags usage = DepthOfField::internalUsage();

    _prepared   = new GPU::Image("DepthOfFieldPrepared",   _device, usage, _format, processingWidth, processingHeight);
    _highlights = new GPU::Image("DepthOfFieldHighlights", _device, usage, _format, processingWidth, processingHeight);
    _background = new GPU::Image("DepthOfFieldBackground", _device, usage, _format, processingWidth, processingHeight);
    _foreground = new GPU::Image("DepthOfFieldForeground", _device, usage, _format, processingWidth, processingHeight);
    _scatter    = new GPU::Image("DepthOfFieldScatter",    _device, usage, _format, processingWidth, processingHeight);

    _tiles = new GPU::Image(
        "DepthOfFieldTiles",
        _device,
        usage,
        TILES_FORMAT,
        (processingWidth  + tile - 1) / tile,
        (processingHeight + tile - 1) / tile
    );

    _preparedDescriptor     ->update(_sampler, *_prepared);
    _highlightsDescriptor   ->update(_sampler, *_highlights);
    _tilesDescriptor        ->update(_sampler, *_tiles);
    _backgroundDescriptor   ->update(_sampler, *_background);
    _foregroundDescriptor   ->update(_sampler, *_foreground);
    _scatterDescriptor      ->update(_sampler, *_scatter);
}


void DepthOfFieldResources::destroyImages()
{
    for (GPU::Image** image : { &_prepared, &_highlights, &_tiles, &_background, &_foreground, &_scatter }) {
        delete *image;
        *image = nullptr;
    }
}
