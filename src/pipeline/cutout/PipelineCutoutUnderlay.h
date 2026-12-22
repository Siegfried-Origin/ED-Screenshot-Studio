#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <shader/bindings/cutout/cutout_underlay.h>

#include <array>


// Adds the outline and the background of a cutout below its target.
class PipelineCutoutUnderlay : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_COVERAGE = 0,
        CUTOUT_PARAMS,
        N_PARAMS
    };

    PipelineCutoutUnderlay(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& coverage,
        const DescriptorSetUniformBuffer& cutoutParams,
        const CutoutUnderlayParams& params,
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
            case INPUT_COVERAGE: return VK_SHADER_STAGE_FRAGMENT_BIT;
            case CUTOUT_PARAMS:  return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:             return 0;
        }
    }

protected:
    virtual VkPipelineColorBlendAttachmentState colorBlendAttachmentState() const override;
};
