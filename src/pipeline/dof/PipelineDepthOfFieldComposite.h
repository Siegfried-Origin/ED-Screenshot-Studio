#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <array>


// Composites the blurred background and foreground layers with the sharp
// full resolution image.
class PipelineDepthOfFieldComposite : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        INPUT_ZBUFFER,
        INPUT_BACKGROUND,
        INPUT_FOREGROUND,
        INPUT_SCATTER,
        DOF_PARAMS,
        N_PARAMS
    };

    PipelineDepthOfFieldComposite(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetCombinedImageSampler& zbuffer,
        const DescriptorSetCombinedImageSampler& background,
        const DescriptorSetCombinedImageSampler& foreground,
        const DescriptorSetCombinedImageSampler& scatter,
        const DescriptorSetUniformBuffer& dofParams,
        VkImageView target
    ) const;

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_IMAGE:       return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_ZBUFFER:     return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_BACKGROUND:  return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_FOREGROUND:  return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_SCATTER:     return VK_SHADER_STAGE_FRAGMENT_BIT;
            case DOF_PARAMS:        return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:                return 0;
        }
    }
};
