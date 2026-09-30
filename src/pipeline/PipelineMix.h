#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetUniformBuffer.h>
#include <descriptor/DescriptorSetCombinedImageSampler.h>

#include <array>


class PipelineMix : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_A = 0,
        INPUT_B,
        MIX_PARAMS,
        N_PARAMS
    };

    PipelineMix(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat format,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& inputA,
        const DescriptorSetCombinedImageSampler& inputB,
        const DescriptorSetUniformBuffer& mixFactor,
        VkImageView target
    ) const;

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_A:       return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_B:       return VK_SHADER_STAGE_FRAGMENT_BIT;
            case MIX_PARAMS:    return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:            return 0;
        }
    }
};