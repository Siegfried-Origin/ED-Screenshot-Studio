#include <pipeline/lens/PipelineGlareStreak.h>

#include <shader/lens/glare_streak.comp.h>

#include <vkutils/util.h>

#include <cassert>


PipelineGlareStreak::PipelineGlareStreak(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags)
    : IPipelineCompute(
        "PipelineGlareStreak",
        device,
        pipelineCache,
        glare_streak_comp_size,
        glare_streak_comp,
        {
            DescriptorSetCombinedImageSampler:: layoutBindings(stageFlags[INPUT_IMAGE]),
            DescriptorSetStorageImage::         layoutBindings(stageFlags[TARGET])
        },
        {
            { VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(GlareStreakParams) }   // stageFlags, offset, size
        }
    )
{
    for (size_t i = 0; i < stageFlags.size(); ++i) {
        assert(stageFlags[i] & stageFlagsForParam(static_cast<Params>(i)));
    }
}


void PipelineGlareStreak::cmdDispatch(
    VkCommandBuffer commandBuffer,
    const DescriptorSetCombinedImageSampler& input,
    const DescriptorSetStorageImage& target,
    const GlareStreakParams& params,
    uint32_t width, uint32_t height) const
{
    for (const auto& [set, descriptorSet] : std::vector<std::pair<uint32_t, const IDescriptorSet*>>{
        { SET_IMAGE,  &input },
        { SET_TARGET, &target }
    }) {
        descriptorSet->bind(
            commandBuffer,
            VK_PIPELINE_BIND_POINT_COMPUTE,
            pipelineLayout(),
            set
        );
    }

    cmdBindPipeline(commandBuffer);

    vkCmdPushConstants(
        commandBuffer,
        pipelineLayout(),
        VK_SHADER_STAGE_COMPUTE_BIT,
        0, sizeof(GlareStreakParams),
        &params
    );

    vkCmdDispatch(
        commandBuffer,
        get_n_workgroups(width, GLARE_STREAK_GROUP_SIZE),
        get_n_workgroups(height, GLARE_STREAK_GROUP_SIZE),
        1
    );
}
