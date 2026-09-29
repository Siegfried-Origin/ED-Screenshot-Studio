#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>

#include <array>


class PipelineToSRGB : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_RENDER = 0,
        N_PARAMS
    };

    PipelineToSRGB(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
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