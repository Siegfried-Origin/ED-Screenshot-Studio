#pragma once

#include <vkutils/Device.h>
#include <vkutils/Image.h>

#include <filesystem>

class Document
{
public:
    Document(
        const GPU::Device& device,
        VkCommandBuffer commandBuffer,
        VkFence fenceStaging,
        VkQueue queue,
        const std::filesystem::path& filepath
    );

    ~Document();

    GPU::Image& imageRGB() const { return *_pImageRGB; }
    GPU::Image& imageZ() const { return *_pImageZ; }
    bool hasZBuffer() const { return _hasZBuffer; }

private:
    const GPU::Device& _device;

    GPU::Image* _pImageRGB  = nullptr;
    GPU::Image* _pImageZ    = nullptr;

    bool _hasZBuffer = false;
};