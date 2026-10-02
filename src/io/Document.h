#pragma once

#include <vkutils/Device.h>
#include <vkutils/Image.h>

#include <filesystem>
#include <mutex>

class Document
{
public:
    Document(
        const GPU::Device& device,
        VkCommandBuffer commandBuffer,
        VkFence fenceStaging,
        VkQueue queue,
        std::mutex& queueMutex,
        const std::filesystem::path& filepath
    );

    ~Document();

    uint32_t width() const { return _pImageRGB->width(); }
    uint32_t height() const { return _pImageRGB->height(); }
    VkFormat format() const { return _pImageRGB->format(); }

    GPU::Image& imageRGB() const { return *_pImageRGB; }
    GPU::Image& imageZ() const { return *_pImageZ; }
    bool hasZBuffer() const { return _hasZBuffer; }

private:
    const GPU::Device& _device;

    GPU::Image* _pImageRGB  = nullptr;
    GPU::Image* _pImageZ    = nullptr;

    bool _hasZBuffer = false;
};