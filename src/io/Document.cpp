#include "Document.h"
#include <io/Image.h>

#include <vkutils/util.h>


Document::Document(
    const GPU::Device& device,
    VkCommandBuffer commandBuffer,
    VkFence fenceStaging,
    VkQueue queue,
    const std::filesystem::path& filepath)
    : _device(device)
{
    std::vector<float> rgb;
    std::vector<float> z;

    uint32_t width = 0;
    uint32_t height = 0;

    if (filepath.extension() == ".tiff" || filepath.extension() == ".tif") {
        io::Image::load_tiff(filepath, rgb, z, width, height, _hasZBuffer);
    }
    else if (filepath.extension() == ".exr") {
        io::Image::load_exr(filepath, rgb, z, width, height, _hasZBuffer);
    }
    else {
        throw std::runtime_error("Unsupported image format: " + filepath.string());
    }

    // Prepare data for GPU transfer
    GPU::Buffer stagingBufferRGB(
        _device,
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        rgb.size() * sizeof(float)
    );

    GPU::Buffer stagingBufferZ(
        _device,
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        z.size() * sizeof(float)
    );

    for (auto& buffer : { &stagingBufferRGB, &stagingBufferZ }) {
        buffer->bind();
    }

    void* pDataRGB = stagingBufferRGB.mappedMemory();
    void* pDataZ = stagingBufferZ.mappedMemory();

    memcpy(pDataRGB, rgb.data(), rgb.size() * sizeof(float));

    if (_hasZBuffer) {
        memcpy(pDataZ, z.data(), z.size() * sizeof(float));
    }
    else {
        memset(pDataZ, 0, z.size() * sizeof(float));
    }

    for (auto& buffer : { &stagingBufferRGB, &stagingBufferZ }) {
        buffer->refreshHostToDeviceMemory();
        buffer->unbind();
    }

    // Create GPU images for RGB and Z
    _pImageRGB = new GPU::Image(
        _device,
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        VK_FORMAT_R32G32B32_SFLOAT,
        width, height
    );

    _pImageZ = new GPU::Image(
        _device,
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        VK_FORMAT_R32_SFLOAT,
        width, height
    );

    // Tranfer data from staging buffers to GPU images
    VK_THROW_IF_FAILED(vkWaitForFences(_device.device(), 1, &fenceStaging, VK_TRUE, UINT64_MAX));
    VK_THROW_IF_FAILED(vkResetFences(_device.device(), 1, &fenceStaging));

    const VkCommandBufferBeginInfo beginInfo = {
        VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        nullptr,
        VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
        nullptr
    };

    vkBeginCommandBuffer(commandBuffer, &beginInfo);

    // Copy RGB
    _pImageRGB->cmdBarrierTransition(
        commandBuffer,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
    );

    const VkBufferImageCopy copyRegionRGB = {
        0, 0, 0,                                    // bufferOffset, bufferRowLength, bufferImageHeight
        { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },     // imageSubresource
        { 0, 0, 0 },                                // imageOffset
        { width, height, 1 }                        // imageExtent
    };

    vkCmdCopyBufferToImage(
        commandBuffer,
        stagingBufferRGB.buffer(),
        _pImageRGB->image(),
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        1,
        &copyRegionRGB
    );

    // Copy Z
    _pImageZ->cmdBarrierTransition(
        commandBuffer,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
    );

    const VkBufferImageCopy copyRegionZ = {
        0, 0, 0,                                    // bufferOffset, bufferRowLength, bufferImageHeight
        { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },     // imageSubresource
        { 0, 0, 0 },                                // imageOffset
        { width, height, 1 }                        // imageExtent
    };

    vkCmdCopyBufferToImage(
        commandBuffer,
        stagingBufferZ.buffer(),
        _pImageZ->image(),
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        1,
        &copyRegionZ
    );

    vkEndCommandBuffer(commandBuffer);

    const VkSubmitInfo submitInfo = {
        VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr,     // sType, pNext
        0, nullptr, nullptr,                        // waitSemaphoreCount, pWaitSemaphores, pWaitDstStageMask
        1,& commandBuffer,                          // commandBufferCount, pCommandBuffers
        0, nullptr                                  // signalSemaphoreCount, pSignalSemaphores
    };

    vkQueueSubmit(queue, 1, &submitInfo, fenceStaging);
}


Document::~Document()
{
    delete _pImageRGB;
    delete _pImageZ;
}