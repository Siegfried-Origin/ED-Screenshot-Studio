#pragma once

#include <vkutils/Device.h>
#include <vkutils/Image.h>

#include <filesystem>

class Document
{
    Document(
        const GPU::Device& device,
        VkCommandBuffer commandBuffer,
        VkFence fenceStaging,
        VkQueue queue,
        const std::filesystem::path& filepath
    );

    ~Document();

private:
    const GPU::Device& _device;

    GPU::Image* _pImageRGB  = nullptr;
    GPU::Image* _pImageZ    = nullptr;

    bool _hasZBuffer = false;
};