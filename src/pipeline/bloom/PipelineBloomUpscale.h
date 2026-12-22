#pragma once

#include <pipeline/IPipelineQuad.h>
#include <descriptor/DescriptorSetCombinedImageSampler.h>

#include <array>
#include <cstdint>


class PipelineBloomUpscale : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        N_PARAMS
    };

    PipelineBloomUpscale(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags,
        float filterRadius = 1.f
    );

    virtual ~PipelineBloomUpscale();

    void cmdRender(
        VkCommandBuffer                             commandBuffer,
        const DescriptorSetCombinedImageSampler&    input,
        VkImageView                                 target,
        bool blend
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
        // Blending reads the target.
        return VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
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

protected:
    // We need to override this method since we need to activate blending
    virtual void createPipeline();
};