#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <array>


// Draws the subject of a cutout and the rest of the image, with their opacity.
class PipelineCutoutComposite : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_RENDER = 0,
        INPUT_COVERAGE,
        CUTOUT_PARAMS,
        N_PARAMS
    };

    PipelineCutoutComposite(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetCombinedImageSampler& coverage,
        const DescriptorSetUniformBuffer& cutoutParams,
        VkImageView target
    ) const;

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_RENDER:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_COVERAGE: return VK_SHADER_STAGE_FRAGMENT_BIT;
            case CUTOUT_PARAMS:  return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:             return 0;
        }
    }
};
