#include <renderpass/Histogram.h>

#include <vkutils/util.h>

#include <cstring>


static_assert(
    sizeof(HistogramData::bins) == PipelineHistogram::histogramSize(),
    "The histogram data must match the layout of the histogram buffer"
);


Histogram::Histogram(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache)
    : IRenderPass(device, pipelineCache)
{
    std::array<VkShaderStageFlags, PipelineHistogram::N_PARAMS> stageFlags;
    stageFlags[PipelineHistogram::INPUT_IMAGE] = STAGE_FLAGS;
    stageFlags[PipelineHistogram::HISTOGRAM] = STAGE_FLAGS;

    _pipeline = new PipelineHistogram(device, pipelineCache, stageFlags);

    // Descriptors
    _descriptorPool = new GPU::DescriptorPool(device, {
        DescriptorSetCombinedImageSampler:: layoutBindings(STAGE_FLAGS),
        DescriptorSetStorageBuffer::        layoutBindings(STAGE_FLAGS)
    });

    _inputDescriptor     = new DescriptorSetCombinedImageSampler(device, *_descriptorPool, STAGE_FLAGS);
    _histogramDescriptor = new DescriptorSetStorageBuffer(device, *_descriptorPool, STAGE_FLAGS);

    const VkSamplerCreateInfo samplerCreateInfo = {
        VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, nullptr,     // sType, pNext
        0,                                                  // flags
        VK_FILTER_NEAREST,                                  // magFilter
        VK_FILTER_NEAREST,                                  // minFilter
        VK_SAMPLER_MIPMAP_MODE_NEAREST,                     // mipmapMode
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,              // addressModeU
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,              // addressModeV
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,              // addressModeW
        0.0f,                                               // mipLodBias
        VK_FALSE,                                           // anisotropyEnable
        1.0f,                                               // maxAnisotropy
        VK_FALSE,                                           // compareEnable
        VK_COMPARE_OP_ALWAYS,                               // compareOp
        0.0f,                                               // minLod
        0.0f,                                               // maxLod
        VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK,            // borderColor
        VK_FALSE                                            // unnormalizedCoordinates
    };

    VK_THROW_IF_FAILED(vkCreateSampler(device.device(), &samplerCreateInfo, nullptr, &_sampler));

    // Buffers
    _histogramBuffer = new GPU::Buffer(
        "Histogram",
        device,
        PipelineHistogram::histogramSize(),
        DescriptorSetStorageBuffer::bufferUsage() | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT
    );

    _histogramDescriptor->update(_histogramBuffer);

    _readbackBuffer = new GPU::Buffer(
        "Histogram readback",
        device,
        PipelineHistogram::histogramSize(),
        VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    _readbackBuffer->bind();
}


Histogram::~Histogram()
{
    delete _inputDescriptor;
    delete _histogramDescriptor;
    delete _descriptorPool;

    vkDestroySampler(_device.device(), _sampler, nullptr);

    delete _pipeline;

    delete _histogramBuffer;
    delete _readbackBuffer;
}


void Histogram::setInput(const GPU::Image& image)
{
    _inputDescriptor->update(_sampler, image);

    _inputWidth = image.width();
    _inputHeight = image.height();

    _pending = false;
    _data = HistogramData();
}


void Histogram::cmdCompute(
    VkCommandBuffer commandBuffer,
    GPU::Image& input,
    const HistogramParams& region)
{
    input.cmdBarrierTransition(
        commandBuffer,
        PipelineHistogram::inputStageMask(),
        PipelineHistogram::inputAccessMask(),
        PipelineHistogram::inputLayout()
    );

    // Clear the counters
    vkCmdFillBuffer(commandBuffer, _histogramBuffer->buffer(), 0, VK_WHOLE_SIZE, 0);

    const auto cmdBufferBarrier = [&](
        const GPU::Buffer& buffer,
        VkPipelineStageFlags srcStageMask, VkAccessFlags srcAccessMask,
        VkPipelineStageFlags dstStageMask, VkAccessFlags dstAccessMask)
    {
        const VkBufferMemoryBarrier barrier = {
            VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER, nullptr,   // sType, pNext
            srcAccessMask,                                      // srcAccessMask
            dstAccessMask,                                      // dstAccessMask
            VK_QUEUE_FAMILY_IGNORED,                            // srcQueueFamilyIndex
            VK_QUEUE_FAMILY_IGNORED,                            // dstQueueFamilyIndex
            buffer.buffer(),                                    // buffer
            0, VK_WHOLE_SIZE                                    // offset, size
        };

        vkCmdPipelineBarrier(
            commandBuffer,
            srcStageMask,                   // srcStageMask
            dstStageMask,                   // dstStageMask
            0,                              // dependencyFlags
            0, nullptr,                     // pMemoryBarriers
            1, &barrier,                    // pBufferMemoryBarriers
            0, nullptr                      // pImageMemoryBarriers
        );
    };

    cmdBufferBarrier(
        *_histogramBuffer,
        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
        PipelineHistogram::histogramStageMask(), PipelineHistogram::histogramAccessMask()
    );

    _pipeline->cmdDispatch(
        commandBuffer,
        *_inputDescriptor,
        *_histogramDescriptor,
        region,
        _inputWidth, _inputHeight
    );

    // Copy the counters for the host
    cmdBufferBarrier(
        *_histogramBuffer,
        PipelineHistogram::histogramStageMask(), VK_ACCESS_SHADER_WRITE_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT
    );

    const VkBufferCopy copyRegion = {
        0, 0,                                   // srcOffset, dstOffset
        PipelineHistogram::histogramSize()      // size
    };

    vkCmdCopyBuffer(commandBuffer, _histogramBuffer->buffer(), _readbackBuffer->buffer(), 1, &copyRegion);

    cmdBufferBarrier(
        *_readbackBuffer,
        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_READ_BIT
    );

    _pending = true;
}


void Histogram::collect()
{
    if (!_pending) {
        return;
    }

    std::memcpy(_data.bins.data(), _readbackBuffer->mappedMemory(), sizeof(_data.bins));

    // Every counted pixel is in exactly one bin of each channel.
    _data.pixelCount = 0;

    for (uint32_t count : _data.bins[HistogramData::Red]) {
        _data.pixelCount += count;
    }

    _data.valid = true;
    _pending = false;
}
