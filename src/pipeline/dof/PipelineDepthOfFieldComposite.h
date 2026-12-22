#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>

#include <array>


// Composites the blurred layers with the sharp full resolution image, and
// writes the ZBuffer of the masks applied after the depth of field.
class PipelineDepthOfFieldComposite : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        INPUT_ZBUFFER,
        INPUT_BLURRED,
        INPUT_EDGES,
        INPUT_DEPTH,
        N_PARAMS
    };

    PipelineDepthOfFieldComposite(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        VkFormat masksZbufferFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetCombinedImageSampler& zbuffer,
        const DescriptorSetCombinedImageSampler& blurred,
        const DescriptorSetCombinedImageSampler& edges,
        const DescriptorSetCombinedImageSampler& depth,
        VkImageView target,
        VkImageView targetMasksZbuffer
    ) const;

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_IMAGE:       return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_ZBUFFER:     return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_BLURRED:     return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_EDGES:       return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_DEPTH:       return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:                return 0;
        }
    }
};
