#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <shader/bindings/cutout/cutout_outline.h>

#include <array>


// Computes the outline of a cutout, in two passes: along the rows, then along
// the columns.
class PipelineCutoutOutline : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_COVERAGE = 0,
        CUTOUT_PARAMS,
        N_PARAMS
    };

    PipelineCutoutOutline(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& coverage,
        const DescriptorSetUniformBuffer& cutoutParams,
        const CutoutOutlineParams& params,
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
