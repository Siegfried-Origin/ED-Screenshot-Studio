#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <array>


// Extracts the light sources of the image at the resolution of the glare.
class PipelineGlarePrepare : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        LENS_PARAMS,
        N_PARAMS
    };

    PipelineGlarePrepare(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetUniformBuffer& lensParams,
        VkImageView target
    ) const;

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_IMAGE: return VK_SHADER_STAGE_FRAGMENT_BIT;
            case LENS_PARAMS: return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:          return 0;
        }
    }
};
