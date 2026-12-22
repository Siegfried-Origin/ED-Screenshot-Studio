#pragma once

#include <renderpass/IRenderPass.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetStorageBuffer.h>
#include <descriptor/DescriptorSetStorageImage.h>

#include <pipeline/masks/PipelineBrushStrokes.h>
#include <pipeline/retouch/PipelineRetouch.h>

#include <renderer/RetouchSpot.h>

#include <vkutils/Buffer.h>
#include <vkutils/DescriptorPool.h>
#include <vkutils/Device.h>
#include <vkutils/Image.h>
#include <vkutils/PipelineCache.h>

#include <array>
#include <vector>


// ----------------------------------------------------------------------------
// Retouched image
// ---------------
// Copy of the original image with its spots replaced, one after the other: a
// spot can copy the result of the previous ones. The image is kept between two
// renders. Only the new spots are rendered when they follow the previous ones,
// and only the pixels around each spot are processed.
// The images are only created once there is a spot.
// ----------------------------------------------------------------------------

class Retouch : public IRenderPass
{
public:
    enum Params
    {
        SCRATCH = 0,
        N_PARAMS
    };

    Retouch(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat format,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    virtual ~Retouch();

    // Sets the size of the image and removes the spots. The images must not
    // be in use by a pending command buffer.
    void resize(uint32_t width, uint32_t height);

    // Returns false when these spots are already the current ones.
    bool setSpots(const std::vector<RetouchSpot>& spots);

    // True when the retouched image replaces the original one.
    bool enabled() const { return !_spots.empty(); }

    // True when the spots changed since the last cmdRender().
    bool outdated() const { return _outdated; }

    // Updates the retouched image from the original one. scratch is an image
    // of the same size and format, whose content is lost, with the usages of
    // scratchUsage(). The previous cmdRender() must have completed.
    void cmdRender(
        VkCommandBuffer commandBuffer,
        GPU::Image& original,
        GPU::Image& scratch,
        const DescriptorSetCombinedImageSampler& scratchDescriptor
    );

    // Retouched image, nullptr until there is a spot.
    GPU::Image* image() const { return _image; }

    static constexpr VkImageUsageFlags scratchUsage()
    {
        return VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    }

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case SCRATCH:   return PipelineRetouch::stageFlagsForParam(PipelineRetouch::INPUT_IMAGE);
            default:        return 0;
        }
    }

private:
    // Rectangle in pixels, max excluded.
    struct Region
    {
        ivec2 min;
        ivec2 max;

        ivec2 size() const { return max - min; }
    };

    // Level of the pyramids, with the first elements of its known and
    // interpolated differences in the buffer.
    struct PyramidLevel
    {
        ivec2 size;
        int known;
        int result;
    };

    // Pixels needed to render a spot: the spot, with a margin.
    Region spotRegion(const RetouchSpot& spot) const;

    ivec2 sourceOffset(const RetouchSpot& spot) const;

    // Levels for a region, without the finest one. texelCount: total size.
    static std::vector<PyramidLevel> pyramidLevels(const ivec2& regionSize, size_t& texelCount);

    void createImages();
    void destroyImages();

    // Creates the buffers for the spots left to render.
    void reserveBuffers();

    void cmdCopyOriginal(VkCommandBuffer commandBuffer, GPU::Image& original);

    // Draws the segments of a spot in the mask.
    void cmdRenderMask(VkCommandBuffer commandBuffer, const Region& region, uint32_t firstSegment, uint32_t segmentCount);

    void cmdCopyRegion(VkCommandBuffer commandBuffer, GPU::Image& scratch, const Region& region);

    void cmdRenderSpot(VkCommandBuffer commandBuffer, const RetouchSpot& spot, const Region& region);

    VkFormat _format;

    PipelineBrushStrokes*   _pipelineMask    = nullptr;
    PipelineRetouch*        _pipelineRetouch = nullptr;

    VkSampler _sampler = VK_NULL_HANDLE;

    GPU::DescriptorPool* _descriptorPool = nullptr;
    DescriptorSetStorageBuffer*         _segmentsDescriptor = nullptr;
    DescriptorSetCombinedImageSampler*  _maskDescriptor     = nullptr;
    DescriptorSetStorageImage*          _targetDescriptor   = nullptr;
    DescriptorSetStorageBuffer*         _pyramidDescriptor  = nullptr;

    GPU::Image* _image = nullptr;

    // Opacity of the spot being rendered, only valid in its region.
    GPU::Image* _mask = nullptr;

    GPU::Buffer* _segmentsBuffer = nullptr;
    GPU::Buffer* _pyramidBuffer = nullptr;

    uint32_t _width = 0;
    uint32_t _height = 0;

    std::vector<RetouchSpot> _spots;

    // Number of spots already in the image.
    size_t _drawn = 0;

    bool _outdated = false;

    static constexpr VkFormat MASK_FORMAT = VK_FORMAT_R8_UNORM;

    static constexpr VkShaderStageFlags SEGMENTS_STAGE_FLAGS =
        PipelineBrushStrokes::stageFlagsForParam(PipelineBrushStrokes::SEGMENTS);
};
