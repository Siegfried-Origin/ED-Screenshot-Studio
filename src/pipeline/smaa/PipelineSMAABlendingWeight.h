#pragma once

#include <pipeline/IPipelineQuad.h>
#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <array>


// ----------------------------------------------------------------------------
// SMAA second pass: blending weight calculation
// Uses the edges, the precomputed area texture and search texture to compute
// the coverage of each pixel by the detected patterns.
// ----------------------------------------------------------------------------

class PipelineSMAABlendingWeight : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_EDGES = 0,
        INPUT_AREA,
        INPUT_SEARCH,
        SMAA_PARAMS,
        N_PARAMS
    };

    PipelineSMAABlendingWeight(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    // Edges and area textures must use a bilinear sampler,
    // search texture must use a point sampler.
    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& edges,
        const DescriptorSetCombinedImageSampler& area,
        const DescriptorSetCombinedImageSampler& search,
        const DescriptorSetUniformBuffer& params,
        VkImageView target
    ) const;

    static constexpr VkFormat outputFormat()
    {
        return VK_FORMAT_R8G8B8A8_UNORM;
    }

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_EDGES:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_AREA:    return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_SEARCH:  return VK_SHADER_STAGE_FRAGMENT_BIT;
            case SMAA_PARAMS:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:            return 0;
        }
    }
};
