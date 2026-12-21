#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <array>


// Color mixer and vignette, on the adjusted image.
class PipelineColorGrading : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_RENDER = 0,
        COLOR_GRADING_PARAMS,
        N_PARAMS
    };

    PipelineColorGrading(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetUniformBuffer& colorGradingParams,
        VkImageView target
    ) const;

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_RENDER:         return VK_SHADER_STAGE_FRAGMENT_BIT;
            case COLOR_GRADING_PARAMS: return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:                   return 0;
        }
    }
};
