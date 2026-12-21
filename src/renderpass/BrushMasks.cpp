#include <renderpass/BrushMasks.h>

#include <vkutils/util.h>

#include <algorithm>
#include <cstring>


BrushMasks::BrushMasks(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache)
    : IRenderPass(device, pipelineCache)
{
    const std::array<VkShaderStageFlags, PipelineBrushStrokes::N_PARAMS> stageFlags = { STAGE_FLAGS };

    _pipelinePaint = new PipelineBrushStrokes(device, pipelineCache, FORMAT, PipelineBrushStrokes::Mode::Paint, stageFlags);
    _pipelineErase = new PipelineBrushStrokes(device, pipelineCache, FORMAT, PipelineBrushStrokes::Mode::Erase, stageFlags);

    _descriptorPool = new GPU::DescriptorPool(device, {
        DescriptorSetStorageBuffer::layoutBindings(STAGE_FLAGS)
    });

    _segmentsDescriptor = new DescriptorSetStorageBuffer(device, *_descriptorPool, STAGE_FLAGS);
}


BrushMasks::~BrushMasks()
{
    delete _image;
    delete _segmentsBuffer;

    delete _segmentsDescriptor;
    delete _descriptorPool;

    delete _pipelinePaint;
    delete _pipelineErase;
}


void BrushMasks::resize(uint32_t width, uint32_t height)
{
    _width = width;
    _height = height;

    delete _image;
    _image = nullptr;

    _channels = {};
    _outdated = false;

    _pipelinePaint->resize(width, height);
    _pipelineErase->resize(width, height);
}


void BrushMasks::setStrokes(uint32_t channel, const std::vector<BrushStroke>& strokes)
{
    std::vector<Segment> segments;

    const glm::vec2 size((float)_width, (float)_height);

    for (const BrushStroke& stroke : strokes) {
        for (size_t i = 0; i < stroke.points.size(); ++i) {
            // The first segment is a dot: more points only add segments.
            segments.push_back({
                {
                    stroke.points[(i > 0) ? i - 1 : 0] * size,
                    stroke.points[i] * size,
                    stroke.radius * size.y,
                    stroke.feather,
                    stroke.flow,
                    (int)channel
                },
                stroke.erase
            });
        }
    }

    Channel& current = _channels[channel];

    auto same = [](const Segment& a, const Segment& b) {
        return a.erase == b.erase && std::memcmp(&a.data, &b.data, sizeof(BrushSegment)) == 0;
    };

    const bool extended =
        segments.size() >= current.drawn &&
        std::equal(current.segments.begin(), current.segments.begin() + current.drawn, segments.begin(), same);

    if (!extended) {
        // The segments cannot be removed one by one: draw everything again,
        // the other masks too since they share the image.
        for (Channel& other : _channels) {
            other.drawn = 0;
        }

        _outdated = true;
    }

    _outdated |= segments.size() > current.drawn;
    current.segments = std::move(segments);
}


void BrushMasks::cmdRender(VkCommandBuffer commandBuffer)
{
    _outdated = false;

    size_t count = 0;
    bool clear = true;

    for (const Channel& channel : _channels) {
        count += channel.segments.size() - channel.drawn;
        clear = clear && channel.drawn == 0;
    }

    if (!_image) {
        if (count == 0) {
            return;
        }

        _image = new GPU::Image("Brush masks", _device, imageUsage(), FORMAT, _width, _height);
    }

    reserveSegments(count);

    _image->cmdBarrierTransition(
        commandBuffer,
        PipelineBrushStrokes::targetStageMask(),
        PipelineBrushStrokes::targetAccessMask(),
        PipelineBrushStrokes::targetLayout()
    );

    const VkRenderingAttachmentInfo colorAttachmentInfo = {
        VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, nullptr,           // sType, pNext
        _image->imageView(),                                            // imageView
        PipelineBrushStrokes::targetLayout(),                           // imageLayout

        VK_RESOLVE_MODE_NONE,                                           // resolveMode
        VK_NULL_HANDLE,                                                 // resolveImageView
        VK_IMAGE_LAYOUT_UNDEFINED,                                      // resolveImageLayout

        clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD,   // loadOp
        VK_ATTACHMENT_STORE_OP_STORE,                                   // storeOp

        {0.f, 0.f, 0.f, 0.f}
    };

    const VkRenderingInfo renderingInfo = {
        VK_STRUCTURE_TYPE_RENDERING_INFO, nullptr, 0,                   // sType, pNext, flags
        {                                                               // renderArea
            {0, 0},                                                     // offset
            { _width, _height },                                        // extent
        },
        1, 0,                                                           // layerCount, viewMask
        1, &colorAttachmentInfo,                                        // colorAttachmentCount, pColorAttachments
        nullptr,                                                        // pDepthAttachment
        nullptr                                                         // pStencilAttachment
    };

    vkCmdBeginRendering(commandBuffer, &renderingInfo);

    BrushSegment* buffer = _segmentsBuffer ? (BrushSegment*)_segmentsBuffer->mappedMemory() : nullptr;
    uint32_t offset = 0;

    for (Channel& channel : _channels) {
        // Strokes painting then erasing depend on their order: one draw for
        // each run of segments of the same kind.
        while (channel.drawn < channel.segments.size()) {
            const bool erase = channel.segments[channel.drawn].erase;
            const uint32_t first = offset;

            while (channel.drawn < channel.segments.size() && channel.segments[channel.drawn].erase == erase) {
                buffer[offset++] = channel.segments[channel.drawn++].data;
            }

            const PipelineBrushStrokes& pipeline = erase ? *_pipelineErase : *_pipelinePaint;
            pipeline.cmdDraw(commandBuffer, *_segmentsDescriptor, first, offset - first);
        }
    }

    vkCmdEndRendering(commandBuffer);
}


void BrushMasks::reserveSegments(size_t count)
{
    const VkDeviceSize size = count * sizeof(BrushSegment);

    if (count == 0 || (_segmentsBuffer && _segmentsBuffer->size() >= size)) {
        return;
    }

    delete _segmentsBuffer;
    _segmentsBuffer = nullptr;

    // Twice what is needed: a mask being painted keeps growing.
    _segmentsBuffer = new GPU::Buffer(
        "Brush segments",
        _device,
        std::max(2 * size, (VkDeviceSize)(MIN_SEGMENTS * sizeof(BrushSegment))),
        DescriptorSetStorageBuffer::bufferUsage(),
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    _segmentsBuffer->bind();
    _segmentsDescriptor->update(_segmentsBuffer);
}
