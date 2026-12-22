#pragma once

#include <renderpass/IRenderPass.h>

#include <descriptor/DescriptorSetStorageBuffer.h>

#include <pipeline/masks/PipelineBrushStrokes.h>

#include <renderer/LocalMask.h>

#include <shader/bindings/common/structs.h>

#include <vkutils/Buffer.h>
#include <vkutils/DescriptorPool.h>
#include <vkutils/Device.h>
#include <vkutils/Image.h>
#include <vkutils/PipelineCache.h>

#include <array>
#include <vector>


// ----------------------------------------------------------------------------
// Painted masks
// -------------
// Draws the brush strokes of the local masks in an RGBA image, one channel
// per mask. While a stroke is being painted, only its new segments are drawn.
// The image is only created once there is a painted mask.
// ----------------------------------------------------------------------------

class BrushMasks : public IRenderPass
{
public:
    BrushMasks(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache
    );

    virtual ~BrushMasks();

    // Sets the size of the masks and clears them. The image must not be in
    // use by a pending command buffer.
    void resize(uint32_t width, uint32_t height);

    // Sets the strokes of a mask.
    void setStrokes(uint32_t channel, const std::vector<BrushStroke>& strokes);

    // Creates the image at the next cmdRender(), for a mask which may have no
    // stroke yet.
    void requireImage() { _outdated |= _image == nullptr; }

    // True when the strokes changed since the last cmdRender().
    bool outdated() const { return _outdated; }

    // Updates the image. The previous cmdRender() must have completed.
    void cmdRender(VkCommandBuffer commandBuffer);

    // Masks, nullptr until a painted mask is rendered.
    GPU::Image* image() const { return _image; }

    static VkImageUsageFlags imageUsage()
    {
        return VK_IMAGE_USAGE_SAMPLED_BIT | PipelineBrushStrokes::targetUsage();
    }

private:
    struct Segment
    {
        BrushSegment data;
        bool erase;
    };

    struct Channel
    {
        std::vector<Segment> segments;

        // Number of segments already in the image.
        size_t drawn = 0;
    };

    // Makes room for the given number of segments in the buffer.
    void reserveSegments(size_t count);

    PipelineBrushStrokes* _pipelinePaint = nullptr;
    PipelineBrushStrokes* _pipelineErase = nullptr;

    GPU::DescriptorPool* _descriptorPool = nullptr;
    DescriptorSetStorageBuffer* _segmentsDescriptor = nullptr;
    GPU::Buffer* _segmentsBuffer = nullptr;

    GPU::Image* _image = nullptr;

    uint32_t _width = 0;
    uint32_t _height = 0;

    std::array<Channel, BRUSH_MASKS_MAX> _channels;

    bool _outdated = false;

    static constexpr VkFormat FORMAT = VK_FORMAT_R8G8B8A8_UNORM;
    static constexpr size_t MIN_SEGMENTS = 1024;
    static constexpr VkShaderStageFlags STAGE_FLAGS =
        PipelineBrushStrokes::stageFlagsForParam(PipelineBrushStrokes::SEGMENTS);
};
