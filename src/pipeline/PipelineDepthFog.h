#pragma once

#include <pipeline/IPipelineQuad.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <array>


// Adds a fog whose thickness follows the distance given by the ZBuffer.
class PipelineDepthFog : public IPipelineQuad
{
public:
    enum Params
    {
        INPUT_RENDER = 0,
        INPUT_ZBUFFER,
        DEPTH_FOG_PARAMS,
        N_PARAMS
    };

    PipelineDepthFog(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetCombinedImageSampler& zbuffer,
        const DescriptorSetUniformBuffer& depthFogParams,
        VkImageView target
    ) const;

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_RENDER:     return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_ZBUFFER:    return VK_SHADER_STAGE_FRAGMENT_BIT;
            case DEPTH_FOG_PARAMS: return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:               return 0;
        }
    }
};
