#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <array>


class PipelineToHDR : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_RENDER = 0,
        FINISHING_PARAMS,
        N_PARAMS
    };

    PipelineToHDR(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat format,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetUniformBuffer& finishingParams,
        VkImageView target
    ) const;

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_RENDER:      return VK_SHADER_STAGE_FRAGMENT_BIT;
            case FINISHING_PARAMS:  return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:                return 0;
        }
    }
};