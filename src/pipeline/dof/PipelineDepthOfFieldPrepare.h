#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <array>


// Downscales the image to the depth of field processing resolution and
// computes the circle of confusion from the ZBuffer (stored in alpha).
// In hybrid mode, also extracts the highlights that are scattered as
// aperture shaped sprites.
class PipelineDepthOfFieldPrepare : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        INPUT_ZBUFFER,
        DOF_PARAMS,
        N_PARAMS
    };

    PipelineDepthOfFieldPrepare(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetCombinedImageSampler& zbuffer,
        const DescriptorSetUniformBuffer& dofParams,
        VkImageView targetColor,
        VkImageView targetHighlights
    ) const;

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_IMAGE:   return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_ZBUFFER: return VK_SHADER_STAGE_FRAGMENT_BIT;
            case DOF_PARAMS:    return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:            return 0;
        }
    }
};
