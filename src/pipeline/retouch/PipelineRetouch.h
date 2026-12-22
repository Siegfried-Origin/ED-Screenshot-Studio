#pragma once

#include <pipeline/IPipelineCompute.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetStorageBuffer.h>
#include <descriptor/DescriptorSetStorageImage.h>

#include <shader/bindings/retouch/retouch.h>

#include <array>


// Pass of the replacement of a spot (see shader/retouch/retouch.comp).
class PipelineRetouch : public IPipelineCompute
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        INPUT_MASK,
        TARGET,
        PYRAMID,
        N_PARAMS
    };

    PipelineRetouch(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    // Binds the pipeline and its resources, for the next dispatches.
    void cmdBind(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetCombinedImageSampler& mask,
        const DescriptorSetStorageImage& target,
        const DescriptorSetStorageBuffer& pyramid
    ) const;

    // size: number of pixels or texels to compute.
    void cmdDispatch(
        VkCommandBuffer commandBuffer,
        const RetouchParams& params,
        const ivec2& size
    ) const;

    static constexpr VkPipelineStageFlags targetStageMask()
    {
        return VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    }

    static constexpr VkAccessFlags targetAccessMask()
    {
        return VK_ACCESS_SHADER_WRITE_BIT;
    }

    static constexpr VkImageLayout targetLayout()
    {
        return VK_IMAGE_LAYOUT_GENERAL;
    }

    static constexpr VkImageUsageFlags targetUsage()
    {
        return VK_IMAGE_USAGE_STORAGE_BIT;
    }

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_IMAGE:   return VK_SHADER_STAGE_COMPUTE_BIT;
            case INPUT_MASK:    return VK_SHADER_STAGE_COMPUTE_BIT;
            case TARGET:        return VK_SHADER_STAGE_COMPUTE_BIT;
            case PYRAMID:       return VK_SHADER_STAGE_COMPUTE_BIT;
            default:            return 0;
        }
    }
};
