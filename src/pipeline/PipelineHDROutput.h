#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>

#include <shader/bindings/hdr_output.h>

#include <array>


class PipelineHDROutput : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        N_PARAMS
    };

    PipelineHDROutput(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const HDROutputParams& params,
        VkImageView target
    ) const;

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_IMAGE:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:            return 0;
        }
    }
};
