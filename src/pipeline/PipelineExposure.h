#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <array>
#include <cstdint>


class PipelineExposure : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_RENDER = 0,
        TONEMAP_PARAMS,
        N_PARAMS
    };

    PipelineExposure(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        uint32_t width, uint32_t height,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetUniformBuffer& tonemapParams,
        VkImageView target
    ) const;

    static constexpr VkPipelineStageFlags inputStageMask()
    {
        return VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    }

    static constexpr VkAccessFlags inputAccessMask()
    {
        return VK_ACCESS_SHADER_READ_BIT;
    }

    static constexpr VkImageLayout inputLayout()
    {
        return VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }

    static constexpr VkPipelineStageFlags targetStageMask()
    {
        return VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    }

    static constexpr VkAccessFlags targetAccessMask()
    {
        return VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    }

    static constexpr VkImageLayout targetLayout()
    {
        return VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    }

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_RENDER:      return VK_SHADER_STAGE_FRAGMENT_BIT;
            case TONEMAP_PARAMS:    return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:                return 0;
        }
    }

    static constexpr VkImageUsageFlagBits usageForTarget()
    {
        return VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    }
};