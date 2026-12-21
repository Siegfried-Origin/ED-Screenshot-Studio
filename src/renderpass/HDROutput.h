#pragma once

#include <renderpass/IRenderPass.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>

#include <pipeline/PipelineHDROutput.h>

#include <vkutils/DescriptorPool.h>
#include <vkutils/Device.h>
#include <vkutils/Image.h>
#include <vkutils/PipelineCache.h>


// ----------------------------------------------------------------------------
// HDROutput
// ---------
// Shows the interface on a HDR display. The interface is first rendered to
// image(), with the same sRGB encoded values as on a SDR display: it looks the
// same, blending included. The values over 1 are brighter than the SDR white.
// cmdRender() then converts this image to the format of the swapchain.
// ----------------------------------------------------------------------------

class HDROutput : public IRenderPass
{
public:
    HDROutput(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache
    );

    virtual ~HDROutput();

    // Sets the size and the format of the swapchain. The previous image() must
    // not be in use by a pending cmdRender().
    void resize(uint32_t width, uint32_t height, const VkSurfaceFormatKHR& targetFormat);

    // Image to render the interface to, as a color attachment.
    GPU::Image& image() { return *_image; }

    // Records the conversion of image() to the swapchain image, left in the
    // present layout.
    // sdrWhite: luminance of the value 1 of image(), in nits.
    void cmdRender(
        VkCommandBuffer commandBuffer,
        VkImage target,
        VkImageView targetView,
        float sdrWhite
    );

    static constexpr VkFormat imageFormat() { return VK_FORMAT_R16G16B16A16_SFLOAT; }

private:
    PipelineHDROutput* _pipeline = nullptr;

    GPU::DescriptorPool* _descriptorPool = nullptr;
    DescriptorSetCombinedImageSampler* _imageDescriptor = nullptr;

    // Texels are fetched, without filtering.
    VkSampler _sampler = VK_NULL_HANDLE;

    GPU::Image* _image = nullptr;

    // True for a HDR10 target, false for scRGB.
    bool _hdr10 = false;

    static constexpr VkShaderStageFlags STAGE_FLAGS = VK_SHADER_STAGE_FRAGMENT_BIT;
};
