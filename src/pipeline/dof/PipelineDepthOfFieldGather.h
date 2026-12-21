#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <array>


// Scatter-as-gather bokeh filter, renders the blurred background and
// foreground layers at the processing resolution.
class PipelineDepthOfFieldGather : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        INPUT_TILES,
        DOF_PARAMS,
        N_PARAMS
    };

    PipelineDepthOfFieldGather(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetCombinedImageSampler& tiles,
        const DescriptorSetUniformBuffer& dofParams,
        VkImageView targetBackground,
        VkImageView targetForeground
    ) const;

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_IMAGE:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_TILES:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            case DOF_PARAMS:    return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:            return 0;
        }
    }
};
