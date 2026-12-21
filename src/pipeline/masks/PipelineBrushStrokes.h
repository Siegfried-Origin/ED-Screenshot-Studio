#pragma once

#include <pipeline/IPipelineGraphics.h>

#include <descriptor/DescriptorSetStorageBuffer.h>

#include <array>
#include <cstdint>


// Draws segments of brush strokes in the image of the painted masks, one
// instance per segment. The strokes either add to the masks or erase them.
class PipelineBrushStrokes : public IPipelineGraphics
{
public:
    enum Params
    {
        SEGMENTS = 0,
        N_PARAMS
    };

    enum class Mode
    {
        Paint,
        Erase
    };

    PipelineBrushStrokes(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        Mode mode,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    virtual ~PipelineBrushStrokes();

    // Draws part of the segments of the buffer. To be called while rendering
    // to the image of the masks.
    void cmdDraw(
        VkCommandBuffer commandBuffer,
        const DescriptorSetStorageBuffer& segments,
        uint32_t firstSegment,
        uint32_t segmentCount
    ) const;

    static constexpr VkPipelineStageFlags targetStageMask()
    {
        return VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    }

    static constexpr VkAccessFlags targetAccessMask()
    {
        // Blending reads the target.
        return VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    }

    static constexpr VkImageLayout targetLayout()
    {
        return VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    }

    static constexpr VkImageUsageFlags targetUsage()
    {
        return VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    }

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case SEGMENTS:  return STAGE_FLAGS;
            default:        return 0;
        }
    }

protected:
    virtual void createPipeline();

private:
    static constexpr VkShaderStageFlags STAGE_FLAGS = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

    Mode _mode;

    VkShaderModule _vertexShaderModule = VK_NULL_HANDLE;
    VkShaderModule _fragmentShaderModule = VK_NULL_HANDLE;
};
