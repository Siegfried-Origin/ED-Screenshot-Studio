#include <renderpass/Retouch.h>

#include <vkutils/util.h>

#include <algorithm>
#include <cstring>


namespace {

// Pixels around a spot whose colors are matched by the healing brush: part of
// its radius, and limits in pixels.
constexpr float MARGIN_RATIO    = 0.25f;
constexpr float MARGIN_MIN      = 3.0f;
constexpr float MARGIN_MAX      = 32.0f;


VkRect2D toRect(const ivec2& min, const ivec2& size)
{
    return { { min.x, min.y }, { (uint32_t)size.x, (uint32_t)size.y } };
}

} // namespace


Retouch::Retouch(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    VkFormat format,
    const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags)
    : IRenderPass(device, pipelineCache)
    , _format(format)
{
    const VkShaderStageFlags maskStageFlags     = PipelineRetouch::stageFlagsForParam(PipelineRetouch::INPUT_MASK);
    const VkShaderStageFlags targetStageFlags   = PipelineRetouch::stageFlagsForParam(PipelineRetouch::TARGET);
    const VkShaderStageFlags pyramidStageFlags  = PipelineRetouch::stageFlagsForParam(PipelineRetouch::PYRAMID);

    _pipelineMask = new PipelineBrushStrokes(
        device,
        pipelineCache,
        MASK_FORMAT,
        PipelineBrushStrokes::Mode::Paint,
        { SEGMENTS_STAGE_FLAGS }
    );

    _pipelineRetouch = new PipelineRetouch(
        device,
        pipelineCache,
        { stageFlags[SCRATCH], maskStageFlags, targetStageFlags, pyramidStageFlags }
    );

    // The shader only fetches texels
    const VkSamplerCreateInfo samplerCreateInfo = {
        VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, nullptr, 0,  // sType, pNext, flags
        VK_FILTER_NEAREST, VK_FILTER_NEAREST,               // magFilter, minFilter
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

    _descriptorPool = new GPU::DescriptorPool(device, {
        DescriptorSetStorageBuffer::        layoutBindings(SEGMENTS_STAGE_FLAGS),
        DescriptorSetCombinedImageSampler:: layoutBindings(maskStageFlags),
        DescriptorSetStorageImage::         layoutBindings(targetStageFlags),
        DescriptorSetStorageBuffer::        layoutBindings(pyramidStageFlags)
    });

    _segmentsDescriptor = new DescriptorSetStorageBuffer        (device, *_descriptorPool, SEGMENTS_STAGE_FLAGS);
    _maskDescriptor     = new DescriptorSetCombinedImageSampler (device, *_descriptorPool, maskStageFlags);
    _targetDescriptor   = new DescriptorSetStorageImage         (device, *_descriptorPool, targetStageFlags);
    _pyramidDescriptor  = new DescriptorSetStorageBuffer        (device, *_descriptorPool, pyramidStageFlags);
}


Retouch::~Retouch()
{
    destroyImages();

    delete _segmentsBuffer;
    delete _pyramidBuffer;

    delete _segmentsDescriptor;
    delete _maskDescriptor;
    delete _targetDescriptor;
    delete _pyramidDescriptor;
    delete _descriptorPool;

    vkDestroySampler(_device.device(), _sampler, nullptr);

    delete _pipelineMask;
    delete _pipelineRetouch;
}


void Retouch::resize(uint32_t width, uint32_t height)
{
    _width = width;
    _height = height;

    destroyImages();

    _spots.clear();
    _drawn = 0;
    _outdated = false;

    _pipelineMask->resize(width, height);
}


bool Retouch::setSpots(const std::vector<RetouchSpot>& spots)
{
    if (spots == _spots) {
        return false;
    }

    const bool extended =
        spots.size() >= _drawn &&
        std::equal(_spots.begin(), _spots.begin() + _drawn, spots.begin());

    // A spot cannot be removed from the image: render all of them again.
    if (!extended) {
        _drawn = 0;
    }

    _spots = spots;
    _outdated = _drawn < _spots.size();

    return true;
}


void Retouch::cmdRender(
    VkCommandBuffer commandBuffer,
    GPU::Image& original,
    GPU::Image& scratch,
    const DescriptorSetCombinedImageSampler& scratchDescriptor)
{
    _outdated = false;

    if (_drawn == _spots.size()) {
        return;
    }

    if (!_image) {
        createImages();
    }

    reserveBuffers();

    if (_drawn == 0) {
        cmdCopyOriginal(commandBuffer, original);
    }

    const glm::vec2 imageSize((float)_width, (float)_height);

    BrushSegment* buffer = (BrushSegment*)_segmentsBuffer->mappedMemory();
    uint32_t firstSegment = 0;

    for (; _drawn < _spots.size(); ++_drawn) {
        const RetouchSpot& spot = _spots[_drawn];
        const Region region = spotRegion(spot);
        const std::vector<BrushSegment> segments = spot.stroke.segments(imageSize, 0);

        // Out of the image
        if (segments.empty() || region.size().x <= 0 || region.size().y <= 0) {
            continue;
        }

        std::memcpy(buffer + firstSegment, segments.data(), segments.size() * sizeof(BrushSegment));

        cmdRenderMask(commandBuffer, region, firstSegment, (uint32_t)segments.size());
        firstSegment += (uint32_t)segments.size();

        // The spot is rendered from a copy of its region and of its source,
        // which may overlap.
        const ivec2 offset = sourceOffset(spot);
        const ivec2 lastPixel((int)_width - 1, (int)_height - 1);

        cmdCopyRegion(commandBuffer, scratch, region);
        cmdCopyRegion(commandBuffer, scratch, {
            glm::clamp(region.min + offset, ivec2(0), lastPixel),
            glm::clamp(region.max + offset - 1, ivec2(0), lastPixel) + 1
        });

        scratch.cmdBarrierTransition(
            commandBuffer,
            PipelineRetouch::inputStageMask(),
            PipelineRetouch::inputAccessMask(),
            PipelineRetouch::inputLayout()
        );

        _mask->cmdBarrierTransition(
            commandBuffer,
            PipelineRetouch::inputStageMask(),
            PipelineRetouch::inputAccessMask(),
            PipelineRetouch::inputLayout()
        );

        _image->cmdBarrierTransition(
            commandBuffer,
            PipelineRetouch::targetStageMask(),
            PipelineRetouch::targetAccessMask(),
            PipelineRetouch::targetLayout()
        );

        _pipelineRetouch->cmdBind(
            commandBuffer,
            scratchDescriptor,
            *_maskDescriptor,
            *_targetDescriptor,
            *_pyramidDescriptor
        );

        cmdRenderSpot(commandBuffer, spot, region);
    }
}


void Retouch::cmdCopyOriginal(VkCommandBuffer commandBuffer, GPU::Image& original)
{
    original.cmdBarrierTransition(
        commandBuffer,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_ACCESS_TRANSFER_READ_BIT,
        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL
    );

    _image->cmdBarrierTransition(
        commandBuffer,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
    );

    const VkOffset3D corner = { (int32_t)_width, (int32_t)_height, 1 };

    // A blit converts the format
    const VkImageBlit region = {
        { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },     // srcSubresource
        { { 0, 0, 0 }, corner },                    // srcOffsets
        { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },     // dstSubresource
        { { 0, 0, 0 }, corner }                     // dstOffsets
    };

    vkCmdBlitImage(
        commandBuffer,
        original.image(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        _image->image(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        1, &region,
        VK_FILTER_NEAREST
    );
}


void Retouch::cmdRenderMask(VkCommandBuffer commandBuffer, const Region& region, uint32_t firstSegment, uint32_t segmentCount)
{
    _mask->cmdBarrierTransition(
        commandBuffer,
        PipelineBrushStrokes::targetStageMask(),
        PipelineBrushStrokes::targetAccessMask(),
        PipelineBrushStrokes::targetLayout()
    );

    const VkRenderingAttachmentInfo colorAttachmentInfo = {
        VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, nullptr,           // sType, pNext
        _mask->imageView(),                                             // imageView
        PipelineBrushStrokes::targetLayout(),                           // imageLayout

        VK_RESOLVE_MODE_NONE,                                           // resolveMode
        VK_NULL_HANDLE,                                                 // resolveImageView
        VK_IMAGE_LAYOUT_UNDEFINED,                                      // resolveImageLayout

        VK_ATTACHMENT_LOAD_OP_CLEAR,                                    // loadOp
        VK_ATTACHMENT_STORE_OP_STORE,                                   // storeOp

        {0.f, 0.f, 0.f, 0.f}
    };

    const VkRenderingInfo renderingInfo = {
        VK_STRUCTURE_TYPE_RENDERING_INFO, nullptr, 0,                   // sType, pNext, flags
        toRect(region.min, region.size()),                              // renderArea
        1, 0,                                                           // layerCount, viewMask
        1, &colorAttachmentInfo,                                        // colorAttachmentCount, pColorAttachments
        nullptr,                                                        // pDepthAttachment
        nullptr                                                         // pStencilAttachment
    };

    vkCmdBeginRendering(commandBuffer, &renderingInfo);
    _pipelineMask->cmdDraw(commandBuffer, *_segmentsDescriptor, firstSegment, segmentCount);
    vkCmdEndRendering(commandBuffer);
}


void Retouch::cmdCopyRegion(VkCommandBuffer commandBuffer, GPU::Image& scratch, const Region& region)
{
    _image->cmdBarrierTransition(
        commandBuffer,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_ACCESS_TRANSFER_READ_BIT,
        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL
    );

    scratch.cmdBarrierTransition(
        commandBuffer,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
    );

    const VkRect2D rect = toRect(region.min, region.size());
    const VkOffset3D offset = { rect.offset.x, rect.offset.y, 0 };

    const VkImageCopy copyRegion = {
        { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },     // srcSubresource
        offset,                                     // srcOffset
        { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },     // dstSubresource
        offset,                                     // dstOffset
        { rect.extent.width, rect.extent.height, 1 }    // extent
    };

    vkCmdCopyImage(
        commandBuffer,
        _image->image(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        scratch.image(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        1, &copyRegion
    );
}


void Retouch::cmdRenderSpot(VkCommandBuffer commandBuffer, const RetouchSpot& spot, const Region& region)
{
    RetouchParams params = {};
    params.origin = region.min;
    params.size = region.size();
    params.sourceOffset = sourceOffset(spot);
    params.heal = spot.heal ? 1 : 0;
    params.coarseResult = -1;

    if (spot.heal) {
        // Each pass reads the result of the previous one.
        auto cmdDispatchPyramid = [&](const ivec2& size) {
            const VkMemoryBarrier barrier = {
                VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr,                  // sType, pNext
                VK_ACCESS_SHADER_WRITE_BIT,                                 // srcAccessMask
                VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT      // dstAccessMask
            };

            vkCmdPipelineBarrier(
                commandBuffer,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,       // srcStageMask
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,       // dstStageMask
                0,                                          // dependencyFlags
                1, &barrier,                                // pMemoryBarriers
                0, nullptr,                                 // pBufferMemoryBarriers
                0, nullptr                                  // pImageMemoryBarriers
            );

            _pipelineRetouch->cmdDispatch(commandBuffer, params, size);
        };

        size_t texelCount = 0;
        const std::vector<PyramidLevel> levels = pyramidLevels(region.size(), texelCount);

        for (size_t i = 0; i < levels.size(); ++i) {
            params.pass = (i == 0) ? RETOUCH_PASS_DIFFERENCES : RETOUCH_PASS_DOWNSCALE;

            if (i > 0) {
                params.fineSize  = levels[i - 1].size;
                params.fineKnown = levels[i - 1].known;
            }

            params.coarseSize  = levels[i].size;
            params.coarseKnown = levels[i].known;

            cmdDispatchPyramid(params.coarseSize);
        }

        params.pass = RETOUCH_PASS_UPSCALE;

        for (size_t i = levels.size(); i-- > 0;) {
            params.fineSize   = levels[i].size;
            params.fineKnown  = levels[i].known;
            params.fineResult = levels[i].result;

            cmdDispatchPyramid(params.fineSize);

            // Read by the next pass
            params.coarseSize   = levels[i].size;
            params.coarseResult = levels[i].result;
        }

        params.pass = RETOUCH_PASS_COMPOSITE;
        cmdDispatchPyramid(params.size);
    }
    else {
        params.pass = RETOUCH_PASS_COMPOSITE;
        _pipelineRetouch->cmdDispatch(commandBuffer, params, params.size);
    }
}


Retouch::Region Retouch::spotRegion(const RetouchSpot& spot) const
{
    const glm::vec2 size((float)_width, (float)_height);

    glm::vec2 min = size;
    glm::vec2 max = glm::vec2(0.0f);

    for (const glm::vec2& point : spot.stroke.points) {
        min = glm::min(min, point * size);
        max = glm::max(max, point * size);
    }

    const float radius = spot.stroke.radius * size.y;
    const float extent = radius + 1.0f + std::clamp(MARGIN_RATIO * radius, MARGIN_MIN, MARGIN_MAX);

    return {
        ivec2(glm::floor(glm::clamp(min - extent, glm::vec2(0.0f), size))),
        ivec2(glm::ceil (glm::clamp(max + extent, glm::vec2(0.0f), size)))
    };
}


ivec2 Retouch::sourceOffset(const RetouchSpot& spot) const
{
    // Whole pixels: the copy stays as sharp as the image.
    return ivec2(glm::round(spot.sourceOffset * glm::vec2((float)_width, (float)_height)));
}


std::vector<Retouch::PyramidLevel> Retouch::pyramidLevels(const ivec2& regionSize, size_t& texelCount)
{
    std::vector<PyramidLevel> levels;

    ivec2 size = regionSize;
    int offset = 0;

    do {
        size = (size + 1) / 2;

        const int count = size.x * size.y;

        levels.push_back({ size, offset, offset + count });
        offset += 2 * count;
    } while (size.x > 1 || size.y > 1);

    texelCount = (size_t)offset;

    return levels;
}


void Retouch::createImages()
{
    _image = new GPU::Image(
        "Retouched image",
        _device,
        DescriptorSetCombinedImageSampler::imageUsage() | PipelineRetouch::targetUsage() |
            VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
        _format,
        _width, _height
    );

    _mask = new GPU::Image(
        "Retouch mask",
        _device,
        DescriptorSetCombinedImageSampler::imageUsage() | PipelineBrushStrokes::targetUsage(),
        MASK_FORMAT,
        _width, _height
    );

    _targetDescriptor->update(*_image);
    _maskDescriptor->update(_sampler, *_mask);
}


void Retouch::destroyImages()
{
    delete _image;
    _image = nullptr;

    delete _mask;
    _mask = nullptr;
}


void Retouch::reserveBuffers()
{
    size_t segmentCount = 1;
    size_t texelCount = 1;

    for (size_t i = _drawn; i < _spots.size(); ++i) {
        const ivec2 size = spotRegion(_spots[i]).size();

        segmentCount += _spots[i].stroke.points.size();

        if (_spots[i].heal && size.x > 0 && size.y > 0) {
            size_t spotTexelCount = 0;
            pyramidLevels(size, spotTexelCount);

            texelCount = std::max(texelCount, spotTexelCount);
        }
    }

    const VkDeviceSize segmentsSize = segmentCount * sizeof(BrushSegment);
    const VkDeviceSize pyramidSize  = texelCount * sizeof(vec4);

    if (!_segmentsBuffer || _segmentsBuffer->size() < segmentsSize) {
        delete _segmentsBuffer;
        _segmentsBuffer = nullptr;

        _segmentsBuffer = new GPU::Buffer(
            "Retouch segments",
            _device,
            segmentsSize,
            DescriptorSetStorageBuffer::bufferUsage(),
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
        );

        _segmentsBuffer->bind();
        _segmentsDescriptor->update(_segmentsBuffer);
    }

    if (!_pyramidBuffer || _pyramidBuffer->size() < pyramidSize) {
        delete _pyramidBuffer;
        _pyramidBuffer = nullptr;

        _pyramidBuffer = new GPU::Buffer(
            "Retouch pyramids",
            _device,
            pyramidSize,
            DescriptorSetStorageBuffer::bufferUsage(),
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT
        );

        _pyramidDescriptor->update(_pyramidBuffer);
    }
}
