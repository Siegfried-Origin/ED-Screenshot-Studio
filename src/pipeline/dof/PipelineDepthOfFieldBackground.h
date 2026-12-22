#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <array>


// Reconstructs the background hidden by the blurred objects, at the
// processing resolution: its color and CoC, and its depth in a second target.
class PipelineDepthOfFieldBackground : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        INPUT_DEPTH,
        DOF_PARAMS,
        N_PARAMS
    };

    PipelineDepthOfFieldBackground(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        VkFormat depthFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetCombinedImageSampler& depth,
        const DescriptorSetUniformBuffer& dofParams,
        VkImageView targetColor,
        VkImageView targetDepth
    ) const;

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_IMAGE:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_DEPTH:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            case DOF_PARAMS:    return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:            return 0;
        }
    }
};
