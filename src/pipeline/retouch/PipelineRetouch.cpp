#include <pipeline/retouch/PipelineRetouch.h>

#include <shader/retouch/retouch.comp.h>

#include <vkutils/util.h>

#include <cassert>


PipelineRetouch::PipelineRetouch(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags)
    : IPipelineCompute(
        "PipelineRetouch",
        device,
        pipelineCache,
        retouch_comp_size,
        retouch_comp,
        {
            DescriptorSetCombinedImageSampler:: layoutBindings(stageFlags[INPUT_IMAGE]),
            DescriptorSetCombinedImageSampler:: layoutBindings(stageFlags[INPUT_MASK]),
            DescriptorSetStorageImage::         layoutBindings(stageFlags[TARGET]),
            DescriptorSetStorageBuffer::        layoutBindings(stageFlags[PYRAMID])
        },
        {
            { VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(RetouchParams) }   // stageFlags, offset, size
        }
    )
{
    for (size_t i = 0; i < stageFlags.size(); ++i) {
        assert(stageFlags[i] & stageFlagsForParam(static_cast<Params>(i)));
    }
}


void PipelineRetouch::cmdBind(
    VkCommandBuffer commandBuffer,
    const DescriptorSetCombinedImageSampler& input,
    const DescriptorSetCombinedImageSampler& mask,
    const DescriptorSetStorageImage& target,
    const DescriptorSetStorageBuffer& pyramid) const
{
    for (const auto& [set, descriptorSet] : std::vector<std::pair<uint32_t, const IDescriptorSet*>>{
        { SET_IMAGE,   &input },
        { SET_MASK,    &mask },
        { SET_RETOUCHED,  &target },
        { SET_PYRAMID, &pyramid }
    }) {
        descriptorSet->bind(
            commandBuffer,
            VK_PIPELINE_BIND_POINT_COMPUTE,
            pipelineLayout(),
            set
        );
    }

    cmdBindPipeline(commandBuffer);
}


void PipelineRetouch::cmdDispatch(
    VkCommandBuffer commandBuffer,
    const RetouchParams& params,
    const ivec2& size) const
{
    vkCmdPushConstants(
        commandBuffer,
        pipelineLayout(),
        VK_SHADER_STAGE_COMPUTE_BIT,
        0, sizeof(RetouchParams),
        &params
    );

    vkCmdDispatch(
        commandBuffer,
        get_n_workgroups((uint32_t)size.x, RETOUCH_GROUP_SIZE),
        get_n_workgroups((uint32_t)size.y, RETOUCH_GROUP_SIZE),
        1
    );
}
