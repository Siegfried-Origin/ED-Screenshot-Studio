#pragma once

#include <pipeline/IPipelineGraphics.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <array>
#include <cstdint>


// Scatters the highlights as sprites with the shape of the aperture, one
// instance per pixel of the highlights image, blended additively. The
// highlights image and the target have the same size.
class PipelineDepthOfFieldScatter : public IPipelineGraphics
{
public:
    enum Params
    {
        INPUT_HIGHLIGHTS = 0,
        INPUT_IMAGE,
        INPUT_FOREGROUND,
        DOF_PARAMS,
        N_PARAMS
    };

    PipelineDepthOfFieldScatter(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    virtual ~PipelineDepthOfFieldScatter();

    void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& highlights,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetCombinedImageSampler& foreground,
        const DescriptorSetUniformBuffer& dofParams,
        VkImageView target
    ) const;

    static constexpr VkPipelineStageFlags inputStageMask()
    {
        return VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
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
            case INPUT_HIGHLIGHTS:  return VK_SHADER_STAGE_VERTEX_BIT;
            case INPUT_IMAGE:       return VK_SHADER_STAGE_FRAGMENT_BIT;
            case INPUT_FOREGROUND:  return VK_SHADER_STAGE_FRAGMENT_BIT;
            case DOF_PARAMS:        return VK_SHADER_STAGE_FRAGMENT_BIT;
            default:                return 0;
        }
    }

protected:
    virtual void createPipeline();

private:
    VkShaderModule _vertexShaderModule = VK_NULL_HANDLE;
    VkShaderModule _fragmentShaderModule = VK_NULL_HANDLE;
};
