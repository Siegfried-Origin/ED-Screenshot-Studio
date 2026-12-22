#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <array>


// Moves and softens the edges of a cutout.
class PipelineCutoutEdges : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_COVERAGE = 0,
        CUTOUT_PARAMS,
        N_PARAMS
    };

    PipelineCutoutEdges(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& coverage,
        const DescriptorSetUniformBuffer& cutoutParams,
        VkImageView target
    ) const;

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_COVERAGE: return VK_SHADER_STAGE_FRAGMENT_BIT;
            case CUTOUT_PARAMS:  return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:             return 0;
        }
    }
};
