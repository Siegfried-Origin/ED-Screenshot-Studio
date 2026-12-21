#include <pipeline/histogram/PipelineHistogram.h>

#include <shader/histogram/histogram.comp.h>

#include <vkutils/util.h>

#include <cassert>


PipelineHistogram::PipelineHistogram(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags)
    : IPipelineCompute(
        "PipelineHistogram",
        device,
        pipelineCache,
        histogram_comp_size,
        histogram_comp,
        {
            DescriptorSetCombinedImageSampler:: layoutBindings(stageFlags[INPUT_IMAGE]),
            DescriptorSetStorageBuffer::        layoutBindings(stageFlags[HISTOGRAM])
        },
        {
            { VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(HistogramParams) }     // stageFlags, offset, size
        }
    )
{
    for (size_t i = 0; i < stageFlags.size(); ++i) {
        assert(stageFlags[i] & stageFlagsForParam(static_cast<Params>(i)));
    }
}


void PipelineHistogram::cmdDispatch(
    VkCommandBuffer commandBuffer,
    const DescriptorSetCombinedImageSampler& input,
    const DescriptorSetStorageBuffer& histogram,
    const HistogramParams& params,
    uint32_t width, uint32_t height) const
{
    for (const auto& [set, descriptorSet] : std::vector<std::pair<uint32_t, const IDescriptorSet*>>{
        { SET_IMAGE,     &input },
        { SET_HISTOGRAM, &histogram }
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
        0, sizeof(HistogramParams),
        &params
    );

    vkCmdDispatch(
        commandBuffer,
        get_n_workgroups(width, HISTOGRAM_GROUP_WIDTH),
        get_n_workgroups(height, HISTOGRAM_GROUP_HEIGHT),
        1
    );
}
