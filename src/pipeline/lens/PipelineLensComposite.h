#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <array>


// Applies the chromatic aberration and adds the glare to the image.
class PipelineLensComposite : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        INPUT_SPIKES,
        INPUT_HALATION,
        LENS_PARAMS,
        N_PARAMS
    };

    PipelineLensComposite(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetCombinedImageSampler& spikes,
        const DescriptorSetCombinedImageSampler& halation,
        const DescriptorSetUniformBuffer& lensParams,
        VkImageView target
    ) const;

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_IMAGE:    return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_SPIKES:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_HALATION: return VK_SHADER_STAGE_FRAGMENT_BIT;
            case LENS_PARAMS:    return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:             return 0;
        }
    }
};
