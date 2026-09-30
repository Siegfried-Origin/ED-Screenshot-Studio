#pragma once

#include <pipeline/IPipelineQuad.h>
#include <descriptor/DescriptorSetCombinedImageSampler.h>

#include <array>
#include <cstdint>


class PipelineBloomDownscale : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        N_PARAMS
    };

    PipelineBloomDownscale(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags,
        bool enableKarisAverage
    );

    virtual ~PipelineBloomDownscale();

    void cmdRender(
        VkCommandBuffer                             commandBuffer,
        const DescriptorSetCombinedImageSampler&    input,
        VkImageView                                 target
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

    static constexpr VkImageUsageFlags targetUsage()
    {
        return VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    }

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_IMAGE:      return VK_SHADER_STAGE_FRAGMENT_BIT;
            default: return 0;
        }
    }
};