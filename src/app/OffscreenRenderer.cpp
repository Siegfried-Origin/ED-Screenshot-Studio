#include <app/OffscreenRenderer.h>

#include <vkutils/Buffer.h>
#include <vkutils/util.h>

#include <cstring>
#include <stdexcept>
#include <utility>


OffscreenRenderer::OffscreenRenderer(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    uint32_t queueIndex,
    std::mutex& queueMutex)
    : _device(device)
    , _queue(device.queue(queueIndex))
    , _queueMutex(queueMutex)
    , _renderer(device, pipelineCache, VK_FORMAT_R32G32B32A32_SFLOAT)
{
    const VkCommandPoolCreateInfo commandPoolCreateInfo = {
        VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
        VK_COMMAND_POOL_CREATE_TRANSIENT_BIT | VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        device.queueFamilyIdx(queueIndex)
    };

    VK_THROW_IF_FAILED(vkCreateCommandPool(device.device(), &commandPoolCreateInfo, nullptr, &_commandPool));

    const VkCommandBufferAllocateInfo commandBufferAllocateInfo = {
        VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr,
        _commandPool,
        VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        1
    };

    const VkFenceCreateInfo fenceCreateInfo = {
        VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr,               // sType, pNext
        VK_FENCE_CREATE_SIGNALED_BIT                                // flags
    };

    if (vkAllocateCommandBuffers(device.device(), &commandBufferAllocateInfo, &_commandBuffer) != VK_SUCCESS ||
        vkCreateFence(device.device(), &fenceCreateInfo, nullptr, &_fence) != VK_SUCCESS) {
        vkDestroyCommandPool(device.device(), _commandPool, nullptr);
        throw std::runtime_error("Failed to create the commands of the renderer");
    }
}


OffscreenRenderer::~OffscreenRenderer()
{
    // Everything which submits commands waits for their end.
    vkDestroyFence(_device.device(), _fence, nullptr);
    vkDestroyCommandPool(_device.device(), _commandPool, nullptr);
}


Document& OffscreenRenderer::open(const std::filesystem::path& filepath)
{
    close();

    return setDocument(std::make_unique<Document>(_device, _commandBuffer, _fence, _queue, _queueMutex, filepath));
}


Document& OffscreenRenderer::open(DocumentPixels pixels)
{
    close();

    return setDocument(std::make_unique<Document>(_device, _commandBuffer, _fence, _queue, _queueMutex, std::move(pixels)));
}


void OffscreenRenderer::close()
{
    _targetHDR.reset();
    _targetLDR.reset();
    _document.reset();
}


Document& OffscreenRenderer::setDocument(std::unique_ptr<Document> document)
{
    _document = std::move(document);
    _renderer.setDocument(*_document);

    const VkImageUsageFlags usage =
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

    _targetHDR = std::make_unique<GPU::Image>(
        _device, usage, VK_FORMAT_R32G32B32A32_SFLOAT, _document->width(), _document->height()
    );

    _targetLDR = std::make_unique<GPU::Image>(
        _device, usage, LDR_FORMAT, _document->width(), _document->height()
    );

    return *_document;
}


RenderedImage OffscreenRenderer::render(bool hdr)
{
    RenderedImage image;
    image.width  = _document->width();
    image.height = _document->height();

    const size_t values = (size_t)image.width * image.height * 4;
    void* pixels = nullptr;
    size_t size = 0;

    if (hdr) {
        image.hdr.resize(values);
        image.z = _document->zbuffer();
        pixels = image.hdr.data();
        size = values * sizeof(float);
    }
    else {
        image.ldr.resize(values);
        pixels = image.ldr.data();
        size = values * sizeof(uint16_t);
    }

    GPU::Buffer transferBuffer(
        _device,
        size,
        VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        readbackMemoryProperties(_device.physicalDevice())
    );

    const VkCommandBufferBeginInfo beginInfo = {
        VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
        VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr
    };

    VK_THROW_IF_FAILED(vkBeginCommandBuffer(_commandBuffer, &beginInfo));

    _renderer.cmdRender(_commandBuffer, *_targetHDR, *_targetLDR);

    GPU::Image& target = hdr ? *_targetHDR : *_targetLDR;

    target.cmdBarrierTransition(
        _commandBuffer,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_ACCESS_TRANSFER_READ_BIT,
        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL
    );

    const VkBufferImageCopy copyRegion = {
        0, 0, 0,                                    // bufferOffset, bufferRowLength, bufferImageHeight
        { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },     // imageSubresource
        { 0, 0, 0 },                                // imageOffset
        { image.width, image.height, 1 }            // imageExtent
    };

    vkCmdCopyImageToBuffer(
        _commandBuffer,
        target.image(),
        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        transferBuffer.buffer(),
        1, &copyRegion
    );

    VK_THROW_IF_FAILED(vkEndCommandBuffer(_commandBuffer));

    const VkSubmitInfo submitInfo = {
        VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr,
        0, nullptr, nullptr,                        // waitSemaphoreCount, pWaitSemaphores, pWaitDstStageMask
        1, &_commandBuffer,                         // commandBufferCount, pCommandBuffers
        0, nullptr                                  // signalSemaphoreCount, pSignalSemaphores
    };

    // Reset last: the fence must stay signaled when something fails above.
    VK_THROW_IF_FAILED(vkResetFences(_device.device(), 1, &_fence));

    {
        std::scoped_lock lock(_queueMutex);
        VK_THROW_IF_FAILED(vkQueueSubmit(_queue, 1, &submitInfo, _fence));
    }

    // The queue is free for the viewer in the meantime.
    VK_THROW_IF_FAILED(vkWaitForFences(_device.device(), 1, &_fence, VK_TRUE, UINT64_MAX));

    transferBuffer.bind();
    std::memcpy(pixels, transferBuffer.mappedMemory(), size);

    return image;
}
