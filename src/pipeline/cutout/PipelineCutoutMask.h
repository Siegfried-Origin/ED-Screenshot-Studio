#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <array>


// Combines the local masks into the part of the image kept by a cutout.
class PipelineCutoutMask : public IPipelineQuad
{
public:
    enum Params
    {
        LOCAL_MASKS_PARAMS = 0,
        LOCAL_MASKS_ZBUFFER,
        LOCAL_MASKS_BRUSH,
        N_PARAMS
    };

    PipelineCutoutMask(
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

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case LOCAL_MASKS_PARAMS:  return VK_SHADER_STAGE_FRAGMENT_BIT;
            case LOCAL_MASKS_ZBUFFER: return VK_SHADER_STAGE_FRAGMENT_BIT;
            case LOCAL_MASKS_BRUSH:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:                  return 0;
        }
    }
};
