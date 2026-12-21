#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <array>


// Shows a local mask as a transparent color, blended over the target.
class PipelineMaskOverlay : public IPipelineQuad
{
public:
    enum Params
    {
        LOCAL_MASKS_PARAMS = 0,
        LOCAL_MASKS_ZBUFFER,
        LOCAL_MASKS_BRUSH,
        N_PARAMS
    };

    PipelineMaskOverlay(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetUniformBuffer& localMasksParams,
        const DescriptorSetCombinedImageSampler& localMasksZbuffer,
        const DescriptorSetCombinedImageSampler& localMasksBrush,
        VkImageView target
    ) const;

    static constexpr VkAccessFlags targetAccessMask()
    {
        // Blending reads the target.
        return VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    }

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case LOCAL_MASKS_PARAMS:  return VK_SHADER_STAGE_FRAGMENT_BIT;
            case LOCAL_MASKS_ZBUFFER: return VK_SHADER_STAGE_FRAGMENT_BIT;
            case LOCAL_MASKS_BRUSH:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:                  return 0;
        }
    }

protected:
    virtual VkPipelineColorBlendAttachmentState colorBlendAttachmentState() const override;
};
