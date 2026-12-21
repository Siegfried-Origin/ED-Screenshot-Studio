#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <array>


class PipelineStandardAdjustments : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_RENDER = 0,
        INPUT_LAYERS,
        STANDARD_ADJUSTMENTS_PARAMS,
        LOCAL_MASKS_PARAMS,
        LOCAL_MASKS_ZBUFFER,
        LOCAL_MASKS_BRUSH,
        N_PARAMS
    };

    PipelineStandardAdjustments(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetCombinedImageSampler& luminanceLayers,
        const DescriptorSetUniformBuffer& standardAdjustmentsParams,
        const DescriptorSetUniformBuffer& localMasksParams,
        const DescriptorSetCombinedImageSampler& localMasksZbuffer,
        const DescriptorSetCombinedImageSampler& localMasksBrush,
        VkImageView target
    ) const;

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_RENDER:                  return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_LAYERS:                  return VK_SHADER_STAGE_FRAGMENT_BIT;
            case STANDARD_ADJUSTMENTS_PARAMS:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            case LOCAL_MASKS_PARAMS:            return VK_SHADER_STAGE_FRAGMENT_BIT;
            case LOCAL_MASKS_ZBUFFER:           return VK_SHADER_STAGE_FRAGMENT_BIT;
            case LOCAL_MASKS_BRUSH:             return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:                            return 0;
        }
    }
};