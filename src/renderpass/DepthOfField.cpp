#include <renderpass/DepthOfField.h>

#include <vkutils/util.h>

#include <algorithm>
#include <cmath>


namespace {

// The processing resolution is the largest power of 2 fraction of the full
// resolution, at most half in fast quality, whose largest side does not
// exceed this size.
constexpr uint32_t DOF_MAX_PROCESSING_SIZE = 2048;

// Largest circle of confusion radius, as a fraction of the largest side of
// the image.
constexpr float DOF_MAX_RADIUS_RATIO = 0.02f;

// Sampling of the bokeh filter. The cost grows with the square of the number
// of rings: 24 rings are 2401 samples per pixel.
constexpr DepthOfField::Sampling DOF_SAMPLING_FAST = { 2.0f, 16.0f, 17.0f };
constexpr DepthOfField::Sampling DOF_SAMPLING_HIGH = { 1.5f, 24.0f, 33.0f };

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
        DepthOfFieldResources::DEPTH_FORMAT,
        { stageFlags[INPUT_IMAGE], stageFlags[INPUT_ZBUFFER], stageFlags[DOF_PARAMS] }
    );

    _pipelineBackground = new PipelineDepthOfFieldBackground(
        _device,
        _pipelineCache,
        outputFormat,
        DepthOfFieldResources::BACKGROUND_DEPTH_FORMAT,
        { internalFlags, internalFlags, stageFlags[DOF_PARAMS] }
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
        { internalFlags, internalFlags, internalFlags, stageFlags[DOF_PARAMS], internalFlags, internalFlags }
    );

    _pipelineComposite = new PipelineDepthOfFieldComposite(
        _device,
        _pipelineCache,
        outputFormat,
        DepthOfFieldResources::MASKS_ZBUFFER_FORMAT,
        { stageFlags[INPUT_IMAGE], stageFlags[INPUT_ZBUFFER], internalFlags, internalFlags, internalFlags }
    );
}


DepthOfField::~DepthOfField()
{
    delete _pipelinePrepare;
    delete _pipelineBackground;
    delete _pipelineTiles;
    delete _pipelineGather;
    delete _pipelineComposite;
}


void DepthOfField::resize(uint32_t width, uint32_t height, bool highQuality)
{
    const uint32_t factor = downscale(width, height, highQuality);
    const uint32_t tile = tileSize(width, height, highQuality);

    const uint32_t processingWidth  = (width  + factor - 1) / factor;
    const uint32_t processingHeight = (height + factor - 1) / factor;

    _pipelinePrepare    ->resize(processingWidth, processingHeight);
    _pipelineBackground ->resize(processingWidth, processingHeight);
    _pipelineTiles      ->resize((processingWidth + tile - 1) / tile, (processingHeight + tile - 1) / tile);
    _pipelineGather     ->resize(processingWidth, processingHeight);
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
    GPU::Image& prepared        = internalResources.prepared();
    GPU::Image& depth           = internalResources.depth();
    GPU::Image& background      = internalResources.background();
    GPU::Image& backgroundDepth = internalResources.backgroundDepth();
    GPU::Image& tiles           = internalResources.tiles();
    GPU::Image& blurred         = internalResources.blurred();
    GPU::Image& edges           = internalResources.edges();
    GPU::Image& masksZbuffer    = internalResources.masksZbuffer();

    // All the internal images are entirely overwritten.
    for (GPU::Image* image : { &prepared, &depth, &background, &backgroundDepth, &tiles, &blurred, &edges, &masksZbuffer }) {
        image->resetImageAccess();
    }

    // Downscale, circle of confusion and depth
    GPU::Image::cmdBarrierTransition(
        { &prepared, &depth },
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
        depth.imageView()
    );

    // The prepared image is read by the background reconstruction, the tiles
    // and the gather, its depth by the background reconstruction and the
    // gather.
    GPU::Image::cmdBarrierTransition(
        { &prepared, &depth },
        commandBuffer,
        PipelineDepthOfFieldTiles::inputStageMask(),
        PipelineDepthOfFieldTiles::inputAccessMask(),
        PipelineDepthOfFieldTiles::inputLayout()
    );

    // Background hidden by the blurred objects
    GPU::Image::cmdBarrierTransition(
        { &background, &backgroundDepth },
        commandBuffer,
        PipelineDepthOfFieldBackground::targetStageMask(),
        PipelineDepthOfFieldBackground::targetAccessMask(),
        PipelineDepthOfFieldBackground::targetLayout()
    );

    _pipelineBackground->cmdRender(
        commandBuffer,
        internalResources.preparedSource(),
        internalResources.depthSource(),
        dofParams,
        background.imageView(),
        backgroundDepth.imageView()
    );

    GPU::Image::cmdBarrierTransition(
        { &background, &backgroundDepth },
        commandBuffer,
        PipelineDepthOfFieldGather::inputStageMask(),
        PipelineDepthOfFieldGather::inputAccessMask(),
        PipelineDepthOfFieldGather::inputLayout()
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
        { &blurred, &edges },
        commandBuffer,
        PipelineDepthOfFieldGather::targetStageMask(),
        PipelineDepthOfFieldGather::targetAccessMask(),
        PipelineDepthOfFieldGather::targetLayout()
    );

    _pipelineGather->cmdRender(
        commandBuffer,
        internalResources.preparedSource(),
        internalResources.depthSource(),
        internalResources.tilesSource(),
        dofParams,
        internalResources.backgroundSource(),
        internalResources.backgroundDepthSource(),
        blurred.imageView(),
        edges.imageView()
    );

    GPU::Image::cmdBarrierTransition(
        { &blurred, &edges },
        commandBuffer,
        PipelineDepthOfFieldComposite::inputStageMask(),
        PipelineDepthOfFieldComposite::inputAccessMask(),
        PipelineDepthOfFieldComposite::inputLayout()
    );

    // Composite with the sharp image, at full resolution
    masksZbuffer.cmdBarrierTransition(
        commandBuffer,
        PipelineDepthOfFieldComposite::targetStageMask(),
        PipelineDepthOfFieldComposite::targetAccessMask(),
        PipelineDepthOfFieldComposite::targetLayout()
    );

    _pipelineComposite->cmdRender(
        commandBuffer,
        input,
        zbuffer,
        internalResources.blurredSource(),
        internalResources.edgesSource(),
        internalResources.depthSource(),
        target,
        masksZbuffer.imageView()
    );
}


uint32_t DepthOfField::downscale(uint32_t width, uint32_t height, bool highQuality)
{
    const uint32_t size = std::max(width, height);

    uint32_t factor = highQuality ? 1 : 2;

    while (size / factor > DOF_MAX_PROCESSING_SIZE) {
        factor *= 2;
    }

    return factor;
}


float DepthOfField::maxRadius(uint32_t width, uint32_t height)
{
    return DOF_MAX_RADIUS_RATIO * (float)std::max(width, height);
}


uint32_t DepthOfField::tileSize(uint32_t width, uint32_t height, bool highQuality)
{
    const float radius = maxRadius(width, height) / (float)downscale(width, height, highQuality);

    return std::max(1u, (uint32_t)std::ceil(radius));
}


DepthOfField::Sampling DepthOfField::sampling(bool highQuality)
{
    return highQuality ? DOF_SAMPLING_HIGH : DOF_SAMPLING_FAST;
}


// ----------------------------------------------------------------------------
// Internal resources for the depth of field effect
// ----------------------------------------------------------------------------

DepthOfFieldResources::DepthOfFieldResources(
    const GPU::Device& device,
    const GPU::DescriptorPool& descriptorPool,
    VkFormat format,
    VkShaderStageFlags masksZbufferStageFlags)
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
        &_depthDescriptor,
        &_backgroundDescriptor,
        &_backgroundDepthDescriptor,
        &_tilesDescriptor,
        &_blurredDescriptor,
        &_edgesDescriptor }) {
        *descriptor = new DescriptorSetCombinedImageSampler(
            _device,
            descriptorPool,
            DepthOfField::internalStageFlags()
        );
    }

    // Read by the masks in place of the ZBuffer: same stages.
    _masksZbufferDescriptor = new DescriptorSetCombinedImageSampler(_device, descriptorPool, masksZbufferStageFlags);
}


DepthOfFieldResources::~DepthOfFieldResources()
{
    destroyImages();

    vkDestroySampler(_device.device(), _sampler, nullptr);

    delete _preparedDescriptor;
    delete _depthDescriptor;
    delete _backgroundDescriptor;
    delete _backgroundDepthDescriptor;
    delete _tilesDescriptor;
    delete _blurredDescriptor;
    delete _edgesDescriptor;
    delete _masksZbufferDescriptor;
}


void DepthOfFieldResources::resize(uint32_t width, uint32_t height, bool highQuality)
{
    destroyImages();
    createImages(width, height, highQuality);
}


std::vector<std::vector<VkDescriptorSetLayoutBinding>> DepthOfFieldResources::layoutBindings(VkShaderStageFlags masksZbufferStageFlags)
{
    std::vector<std::vector<VkDescriptorSetLayoutBinding>> bindings(
        7,  // Prepared, depth, background, background depth, tiles, blurred, edges
        DescriptorSetCombinedImageSampler::layoutBindings(DepthOfField::internalStageFlags())
    );

    bindings.push_back(DescriptorSetCombinedImageSampler::layoutBindings(masksZbufferStageFlags));

    return bindings;
}


void DepthOfFieldResources::createImages(uint32_t width, uint32_t height, bool highQuality)
{
    const uint32_t factor = DepthOfField::downscale(width, height, highQuality);
    const uint32_t tile = DepthOfField::tileSize(width, height, highQuality);

    const uint32_t processingWidth  = (width  + factor - 1) / factor;
    const uint32_t processingHeight = (height + factor - 1) / factor;

    const VkImageUsageFlags usage = DepthOfField::internalUsage();

    _prepared   = new GPU::Image("DepthOfFieldPrepared", _device, usage, _format,       processingWidth, processingHeight);
    _depth      = new GPU::Image("DepthOfFieldDepth",    _device, usage, DEPTH_FORMAT,  processingWidth, processingHeight);
    _background = new GPU::Image("DepthOfFieldBackground", _device, usage, _format,     processingWidth, processingHeight);
    _backgroundDepth = new GPU::Image("DepthOfFieldBackgroundDepth", _device, usage, BACKGROUND_DEPTH_FORMAT, processingWidth, processingHeight);
    _blurred    = new GPU::Image("DepthOfFieldBlurred",  _device, usage, _format,       processingWidth, processingHeight);
    _edges      = new GPU::Image("DepthOfFieldEdges",    _device, usage, _format,       processingWidth, processingHeight);

    _tiles = new GPU::Image(
        "DepthOfFieldTiles",
        _device,
        usage,
        TILES_FORMAT,
        (processingWidth  + tile - 1) / tile,
        (processingHeight + tile - 1) / tile
    );

    _masksZbuffer = new GPU::Image("DepthOfFieldMasksZbuffer", _device, usage, MASKS_ZBUFFER_FORMAT, width, height);

    _preparedDescriptor     ->update(_sampler, *_prepared);
    _depthDescriptor        ->update(_sampler, *_depth);
    _backgroundDescriptor   ->update(_sampler, *_background);
    _backgroundDepthDescriptor->update(_sampler, *_backgroundDepth);
    _tilesDescriptor        ->update(_sampler, *_tiles);
    _blurredDescriptor      ->update(_sampler, *_blurred);
    _edgesDescriptor        ->update(_sampler, *_edges);
    _masksZbufferDescriptor ->update(_sampler, *_masksZbuffer);
}


void DepthOfFieldResources::destroyImages()
{
    for (GPU::Image** image : { &_prepared, &_depth, &_background, &_backgroundDepth, &_tiles, &_blurred, &_edges, &_masksZbuffer }) {
        delete *image;
        *image = nullptr;
    }
}
