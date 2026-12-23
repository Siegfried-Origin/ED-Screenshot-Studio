#include "Document.h"
#include <io/Image.h>
#include <io/Parallel.h>

#include <vkutils/util.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>


namespace {

// Smallest width or height, in pixels
constexpr uint32_t MIN_SIZE = 16;


DocumentPixels readPixels(const GPU::Device& device, const std::filesystem::path& filepath)
{
    DocumentPixels pixels;
    bool hasZBuffer = false;

    const std::string ext = io::lowercaseExtension(filepath);

    if (ext == ".tiff" || ext == ".tif") {
        io::Image::load_tiff(filepath, pixels.rgb, pixels.z, pixels.width, pixels.height, hasZBuffer);
    }
    else if (ext == ".exr") {
        io::Image::load_exr(filepath, pixels.rgb, pixels.z, pixels.width, pixels.height, hasZBuffer);
    }
    else {
        throw std::runtime_error("Unsupported image format: " + filepath.u8string());
    }

    // The effects work on images reduced several times.
    if (pixels.width < MIN_SIZE || pixels.height < MIN_SIZE) {
        throw std::runtime_error("Image too small: " + filepath.u8string());
    }

    VkPhysicalDeviceProperties properties;
    vkGetPhysicalDeviceProperties(device.physicalDevice(), &properties);

    if (std::max(pixels.width, pixels.height) > properties.limits.maxImageDimension2D) {
        throw std::runtime_error("Image too large for the graphics card: " + filepath.u8string());
    }

    return pixels;
}

} // namespace


Document::Document(
    const GPU::Device& device,
    VkCommandBuffer commandBuffer,
    VkFence fenceStaging,
    VkQueue queue,
    std::mutex& queueMutex,
    const std::filesystem::path& filepath)
    : Document(device, commandBuffer, fenceStaging, queue, queueMutex, readPixels(device, filepath))
{
}


Document::Document(
    const GPU::Device& device,
    VkCommandBuffer commandBuffer,
    VkFence fenceStaging,
    VkQueue queue,
    std::mutex& queueMutex,
    DocumentPixels pixels)
    : _device(device)
    , _hasZBuffer(!pixels.z.empty())
{
    const std::vector<float>& rgb = pixels.rgb;
    std::vector<float>& z = pixels.z;

    const uint32_t width  = pixels.width;
    const uint32_t height = pixels.height;

    if (width < MIN_SIZE || height < MIN_SIZE) {
        throw std::runtime_error("Image too small");
    }

    // Prepare data for GPU transfer
    GPU::Buffer stagingBufferRGB(
        _device,
        4 * sizeof(float) * width * height,
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    // The depth is only uploaded when the image has one.
    std::unique_ptr<GPU::Buffer> stagingBufferZ;

    if (_hasZBuffer) {
        stagingBufferZ = std::make_unique<GPU::Buffer>(
            _device,
            sizeof(float) * width * height,
            VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
        );
    }

    std::vector<GPU::Buffer*> stagingBuffers = { &stagingBufferRGB };

    if (stagingBufferZ) {
        stagingBuffers.push_back(stagingBufferZ.get());
    }

    for (GPU::Buffer* buffer : stagingBuffers) {
        buffer->bind();
    }

    _encodedColors.resize(rgb.size());

    float* rgba = reinterpret_cast<float*>(stagingBufferRGB.mappedMemory());

    io::parallelFor((size_t)width * height, [&](size_t begin, size_t end) {
        for (size_t i = begin; i < end; i++) {
            // The GPU image has an alpha channel
            const float pixel[4] = { rgb[3 * i + 0], rgb[3 * i + 1], rgb[3 * i + 2], 1.0f };
            std::memcpy(&rgba[4 * i], pixel, sizeof(pixel));

            for (size_t c = 0; c < 3; c++) {
                // The comparison also turns invalid values (NaN) into 0
                _encodedColors[3 * i + c] = (uint8_t)((pixel[c] > 0.0f) ? std::sqrt(std::min(pixel[c], 1.0f)) * 255.0f + 0.5f : 0.0f);
            }
        }
    });

    if (stagingBufferZ) {
        std::memcpy(stagingBufferZ->mappedMemory(), z.data(), z.size() * sizeof(float));
    }

    for (GPU::Buffer* buffer : stagingBuffers) {
        buffer->refreshHostToDeviceMemory();
        buffer->unbind();
    }

    // Create GPU images for RGB and Z
    _pImageRGB = std::make_unique<GPU::Image>(
        _device,
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        VK_FORMAT_R32G32B32A32_SFLOAT,
        width, height
    );

    if (_hasZBuffer) {
        _pImageZ = std::make_unique<GPU::Image>(
            _device,
            VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_FORMAT_R32_SFLOAT,
            width, height
        );
    }

    // Tranfer data from staging buffers to GPU images. The queue is only
    // locked from here: reading the file above can take a while.
    std::scoped_lock lock(queueMutex);

    VK_THROW_IF_FAILED(vkWaitForFences(_device.device(), 1, &fenceStaging, VK_TRUE, UINT64_MAX));

    const VkCommandBufferBeginInfo beginInfo = {
        VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        nullptr,
        VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
        nullptr
    };

    VK_THROW_IF_FAILED(vkBeginCommandBuffer(commandBuffer, &beginInfo));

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
    if (_hasZBuffer) {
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
            stagingBufferZ->buffer(),
            _pImageZ->image(),
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            1,
            &copyRegionZ
        );
    }

    VK_THROW_IF_FAILED(vkEndCommandBuffer(commandBuffer));

    const VkSubmitInfo submitInfo = {
        VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr,     // sType, pNext
        0, nullptr, nullptr,                        // waitSemaphoreCount, pWaitSemaphores, pWaitDstStageMask
        1,& commandBuffer,                          // commandBufferCount, pCommandBuffers
        0, nullptr                                  // signalSemaphoreCount, pSignalSemaphores
    };

    // Reset right before the submission: if anything failed before, the fence
    // is still signaled and the next wait on it does not block forever.
    VK_THROW_IF_FAILED(vkResetFences(_device.device(), 1, &fenceStaging));
    VK_THROW_IF_FAILED(vkQueueSubmit(queue, 1, &submitInfo, fenceStaging));

    // Wait for the transfer to complete before deleting the staging buffers
    VK_THROW_IF_FAILED(vkWaitForFences(_device.device(), 1, &fenceStaging, VK_TRUE, UINT64_MAX));

    // Keep the depth for focus picking
    if (_hasZBuffer) {
        _z = std::move(z);
        _zWidth = width;
        _zHeight = height;

        float farthest = std::numeric_limits<float>::max();

        for (const float depth : _z) {
            if (depth > 0.0f && depth < farthest) {
                farthest = depth;
            }

            _nearestDepth = std::max(_nearestDepth, depth);
        }

        _farthestDepth = (farthest < std::numeric_limits<float>::max()) ? farthest : 0.0f;
    }
}


float Document::focusDepthAt(float x, float y) const
{
    if (_z.empty()) {
        return 0.0f;
    }

    // Search radius in pixels
    const int radius = 2;

    const int cx = std::clamp((int)std::floor(x), 0, (int)_zWidth - 1);
    const int cy = std::clamp((int)std::floor(y), 0, (int)_zHeight - 1);

    float closest = 0.0f;

    for (int py = std::max(cy - radius, 0); py <= std::min(cy + radius, (int)_zHeight - 1); py++) {
        for (int px = std::max(cx - radius, 0); px <= std::min(cx + radius, (int)_zWidth - 1); px++) {
            // Reversed depth: the closest is the largest
            closest = std::max(closest, _z[(size_t)py * _zWidth + px]);
        }
    }

    return (closest > 0.0f) ? closest : _farthestDepth;
}


float Document::depthAt(float x, float y) const
{
    if (_z.empty() || x < 0.0f || y < 0.0f || x >= (float)_zWidth || y >= (float)_zHeight) {
        return 0.0f;
    }

    return _z[(size_t)y * _zWidth + (size_t)x];
}


glm::vec3 Document::encodedColorAt(int x, int y) const
{
    const size_t px = (size_t)std::clamp(x, 0, (int)width()  - 1);
    const size_t py = (size_t)std::clamp(y, 0, (int)height() - 1);

    const uint8_t* color = &_encodedColors[3 * (py * width() + px)];

    return glm::vec3(color[0], color[1], color[2]) / 255.0f;
}


DepthRange Document::depthRange() const
{
    // No geometry at all: any range will do.
    return (_farthestDepth > 0.0f) ? DepthRange{ _nearestDepth, _farthestDepth } : DepthRange();
}
