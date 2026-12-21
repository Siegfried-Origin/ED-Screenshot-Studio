#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>

#include <array>


class PipelineLuminanceLayers : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_RENDER = 0,
        N_PARAMS
    };

    PipelineLuminanceLayers(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat format,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        VkImageView target
    ) const;

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_RENDER:      return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:                return 0;
        }
    }
};
