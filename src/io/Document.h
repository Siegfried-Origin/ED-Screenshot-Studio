#pragma once

#include <io/DepthRange.h>

#include <vkutils/Device.h>
#include <vkutils/Image.h>

#include <glm/glm.hpp>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <vector>

// Pixels of an image: linear RGB colors, and raw ZBuffer depths, empty without
// a ZBuffer.
struct DocumentPixels
{
    std::vector<float> rgb;
    std::vector<float> z;
    uint32_t width = 0;
    uint32_t height = 0;
};


class Document
{
public:
    // Reads a file.
    Document(
        const GPU::Device& device,
        VkCommandBuffer commandBuffer,
        VkFence fenceStaging,
        VkQueue queue,
        std::mutex& queueMutex,
        const std::filesystem::path& filepath
    );

    // Same with an image already in memory.
    Document(
        const GPU::Device& device,
        VkCommandBuffer commandBuffer,
        VkFence fenceStaging,
        VkQueue queue,
        std::mutex& queueMutex,
        DocumentPixels pixels
    );

    uint32_t width() const { return _pImageRGB->width(); }
    uint32_t height() const { return _pImageRGB->height(); }
    VkFormat format() const { return _pImageRGB->format(); }

    GPU::Image& imageRGB() const { return *_pImageRGB; }
    // Only exists when the document has a ZBuffer, see hasZBuffer().
    GPU::Image& imageZ() const { return *_pImageZ; }
    bool hasZBuffer() const { return _hasZBuffer; }

    // CPU copy of the ZBuffer, empty without one.
    const std::vector<float>& zbuffer() const { return _z; }

    // Raw ZBuffer depth to focus on when the user picks the given image
    // position (pixels). The closest depth within a few pixels is used so a
    // click on a thin or small object, or next to its edge, focuses on it.
    // In the sky, focuses on the farthest geometry of the image. Returns 0
    // without a ZBuffer.
    float focusDepthAt(float x, float y) const;

    // Raw ZBuffer depth of a pixel, 0 for the sky, out of the image or without
    // a ZBuffer.
    float depthAt(float x, float y) const;

    // Color of a pixel, clipped to the range of the display and encoded with a
    // square root, close to what the eye sees. The position is clamped to the
    // image.
    glm::vec3 encodedColorAt(int x, int y) const;

    // Depths of the geometry of the image.
    DepthRange depthRange() const;

private:
    const GPU::Device& _device;

    std::unique_ptr<GPU::Image> _pImageRGB;
    std::unique_ptr<GPU::Image> _pImageZ;

    bool _hasZBuffer = false;

    // CPU copy of the image, 3 encoded channels per pixel, to look for similar
    // parts.
    std::vector<uint8_t> _encodedColors;

    // CPU copy of the ZBuffer, for focus picking.
    std::vector<float> _z;
    uint32_t _zWidth = 0;
    uint32_t _zHeight = 0;

    // Smallest non zero depth: the farthest geometry.
    float _farthestDepth = 0.0f;

    // Largest depth: the nearest geometry.
    float _nearestDepth = 0.0f;
};