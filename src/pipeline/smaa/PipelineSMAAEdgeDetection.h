#pragma once

#include <pipeline/IPipelineQuad.h>
#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <array>


// ----------------------------------------------------------------------------
// SMAA first pass: color edge detection with optional depth predication
// Outputs the edges in a RG texture (R: left edge, G: top edge)
// ----------------------------------------------------------------------------

class PipelineSMAAEdgeDetection : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        INPUT_DEPTH,
        SMAA_PARAMS,
        N_PARAMS
    };

    PipelineSMAAEdgeDetection(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    // The target is cleared: the shader discards pixels without edges.
    // The depth is only read when predication is enabled in the parameters.
    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetCombinedImageSampler& depth,
        const DescriptorSetUniformBuffer& params,
        VkImageView target
    ) const;

    static constexpr VkFormat outputFormat()
    {
        return VK_FORMAT_R8G8_UNORM;
    }

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_IMAGE:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_DEPTH:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            case SMAA_PARAMS:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:            return 0;
        }
    }
};
