#pragma once

#include <pipeline/IPipelineCompute.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetStorageBuffer.h>

#include <shader/bindings/histogram/histogram.h>

#include <array>


// Accumulates the histogram of an 8 bit image into a storage buffer (see
// shader/histogram/histogram.comp). The buffer must be cleared beforehand.
class PipelineHistogram : public IPipelineCompute
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        HISTOGRAM,
        N_PARAMS
    };

    PipelineHistogram(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    void cmdDispatch(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetStorageBuffer& histogram,
        const HistogramParams& params,
        uint32_t width, uint32_t height
    ) const;

    static constexpr VkPipelineStageFlags histogramStageMask()
    {
        return VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    }

    static constexpr VkAccessFlags histogramAccessMask()
    {
        return VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    }

    static constexpr VkDeviceSize histogramSize()
    {
        return HISTOGRAM_CHANNELS * HISTOGRAM_BINS * sizeof(uint32_t);
    }

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_IMAGE:   return VK_SHADER_STAGE_COMPUTE_BIT;
            case HISTOGRAM:     return VK_SHADER_STAGE_COMPUTE_BIT;
            default:            return 0;
        }
    }
};
