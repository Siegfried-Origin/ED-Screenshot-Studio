#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <array>


// Layered bokeh filter, renders the blurred layers composited together, and
// the depth and space masks blurred with them, at the processing resolution.
class PipelineDepthOfFieldGather : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        INPUT_DEPTH,
        INPUT_TILES,
        DOF_PARAMS,
        INPUT_BACKGROUND,
        INPUT_BACKGROUND_DEPTH,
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
        const DescriptorSetCombinedImageSampler& depth,
        const DescriptorSetCombinedImageSampler& tiles,
        const DescriptorSetUniformBuffer& dofParams,
        const DescriptorSetCombinedImageSampler& background,
        const DescriptorSetCombinedImageSampler& backgroundDepth,
        VkImageView targetColor,
        VkImageView targetMasks
    ) const;

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_IMAGE:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_DEPTH:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_TILES:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            case DOF_PARAMS:    return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_BACKGROUND:          return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_BACKGROUND_DEPTH:    return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:            return 0;
        }
    }
};
