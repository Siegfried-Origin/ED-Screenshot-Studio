#pragma once

#include <pipeline/IPipelineCompute.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetStorageImage.h>

#include <shader/bindings/lens/glare_streak.h>

#include <array>


// Pass of a light streak in one direction (see shader/lens/glare_streak.comp).
class PipelineGlareStreak : public IPipelineCompute
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        TARGET,
        N_PARAMS
    };

    PipelineGlareStreak(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    // width and height: size of the target.
    void cmdDispatch(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetStorageImage& target,
        const GlareStreakParams& params,
        uint32_t width, uint32_t height
    ) const;

    static constexpr VkPipelineStageFlags targetStageMask()
    {
        return VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    }

    static constexpr VkAccessFlags targetAccessMask()
    {
        return VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    }

    static constexpr VkImageLayout targetLayout()
    {
        return VK_IMAGE_LAYOUT_GENERAL;
    }

    static constexpr VkImageUsageFlags targetUsage()
    {
        return VK_IMAGE_USAGE_STORAGE_BIT;
    }

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_IMAGE:   return VK_SHADER_STAGE_COMPUTE_BIT;
            case TARGET:        return VK_SHADER_STAGE_COMPUTE_BIT;
            default:            return 0;
        }
    }
};
