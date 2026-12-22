#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <array>


// Local masks blurred with the image by the layered bokeh filter, four
// channels at a time, at the processing resolution.
class PipelineDepthOfFieldMasks : public IPipelineQuad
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
        MASKS_PARAMS,
        INPUT_BRUSH_MASKS,
        N_PARAMS
    };

    PipelineDepthOfFieldMasks(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    // Renders the channels firstChannel to firstChannel + 3, with rings of
    // samples ringSpacingScale times as far apart as the ones of the image.
    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetCombinedImageSampler& depth,
        const DescriptorSetCombinedImageSampler& tiles,
        const DescriptorSetUniformBuffer& dofParams,
        const DescriptorSetCombinedImageSampler& background,
        const DescriptorSetCombinedImageSampler& backgroundDepth,
        const DescriptorSetUniformBuffer& masksParams,
        const DescriptorSetCombinedImageSampler& brushMasks,
        int firstChannel,
        float ringSpacingScale,
        VkImageView target
    ) const;

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_IMAGE:               return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_DEPTH:               return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_TILES:               return VK_SHADER_STAGE_FRAGMENT_BIT;
            case DOF_PARAMS:                return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_BACKGROUND:          return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_BACKGROUND_DEPTH:    return VK_SHADER_STAGE_FRAGMENT_BIT;
            case MASKS_PARAMS:              return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_BRUSH_MASKS:         return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:                        return 0;
        }
    }
};
