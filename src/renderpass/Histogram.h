#pragma once

#include <renderpass/IRenderPass.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetStorageBuffer.h>

#include <pipeline/histogram/PipelineHistogram.h>

#include <shader/bindings/histogram/histogram.h>

#include <vkutils/Buffer.h>
#include <vkutils/DescriptorPool.h>
#include <vkutils/Device.h>
#include <vkutils/Image.h>
#include <vkutils/PipelineCache.h>

#include <array>
#include <cstdint>


// ----------------------------------------------------------------------------
// Histogram result
// ----------------------------------------------------------------------------

struct HistogramData
{
    enum Channel
    {
        Red         = HISTOGRAM_CHANNEL_RED,
        Green       = HISTOGRAM_CHANNEL_GREEN,
        Blue        = HISTOGRAM_CHANNEL_BLUE,
        Luminance   = HISTOGRAM_CHANNEL_LUMINANCE,
        ChannelCount = HISTOGRAM_CHANNELS
    };

    static constexpr uint32_t BinCount = HISTOGRAM_BINS;

    // Number of pixels per channel and per 8 bit value.
    std::array<std::array<uint32_t, BinCount>, ChannelCount> bins = {};

    // Number of pixels counted (in the crop).
    uint64_t pixelCount = 0;

    // False until a histogram was computed for the current image.
    bool valid = false;
};


// ----------------------------------------------------------------------------
// Histogram
// ---------
// Computes on the GPU the histogram of an 8 bit image (typically the
// displayed one) and reads it back without stalling: the result of a
// cmdCompute() is fetched by collect() once its command buffer completed,
// usually on the next frame.
// ----------------------------------------------------------------------------

class Histogram : public IRenderPass
{
public:
    Histogram(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache
    );

    virtual ~Histogram();

    // Sets the image to analyze and clears the result. The image must not be
    // in use by a pending cmdCompute().
    void setInput(const GPU::Image& image);

    // Records the computation of the histogram of the input image (the one
    // given to setInput()) within the region.
    void cmdCompute(
        VkCommandBuffer commandBuffer,
        GPU::Image& input,
        const HistogramParams& region
    );

    // Fetches the result of the last cmdCompute(), whose command buffer must
    // have completed. Does nothing when there is no new result.
    void collect();

    const HistogramData& data() const { return _data; }

private:
    PipelineHistogram* _pipeline = nullptr;

    GPU::DescriptorPool* _descriptorPool = nullptr;
    DescriptorSetCombinedImageSampler* _inputDescriptor = nullptr;
    DescriptorSetStorageBuffer* _histogramDescriptor = nullptr;

    // Texels are fetched, without filtering.
    VkSampler _sampler = VK_NULL_HANDLE;

    // Counters written by the GPU, copied to the host visible buffer once
    // complete.
    GPU::Buffer* _histogramBuffer = nullptr;
    GPU::Buffer* _readbackBuffer = nullptr;

    uint32_t _inputWidth = 0;
    uint32_t _inputHeight = 0;

    // True when a cmdCompute() was recorded and its result not collected.
    bool _pending = false;

    HistogramData _data;

    static constexpr VkShaderStageFlags STAGE_FLAGS = VK_SHADER_STAGE_COMPUTE_BIT;
};
