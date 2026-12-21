#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <array>


// Computes the largest circle of confusion of each tile of the prepared
// image.
class PipelineDepthOfFieldTiles : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        DOF_PARAMS,
        N_PARAMS
    };

    PipelineDepthOfFieldTiles(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetUniformBuffer& dofParams,
        VkImageView target
    ) const;

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_IMAGE:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            case DOF_PARAMS:    return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:            return 0;
        }
    }
};
