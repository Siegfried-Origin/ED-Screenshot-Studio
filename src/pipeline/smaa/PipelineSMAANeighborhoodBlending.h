#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>

#include <array>


// ----------------------------------------------------------------------------
// SMAA third pass: neighborhood blending
// Blends each pixel with its neighbors according to the blending weights.
// ----------------------------------------------------------------------------

class PipelineSMAANeighborhoodBlending : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        INPUT_BLEND,
        N_PARAMS
    };

    PipelineSMAANeighborhoodBlending(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat format,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    // Blending weights must use a bilinear sampler
    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetCombinedImageSampler& blend,
        VkImageView target
    ) const;

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_IMAGE:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_BLEND:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:            return 0;
        }
    }
};
