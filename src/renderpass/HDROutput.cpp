#include <renderpass/HDROutput.h>

#include <vkutils/util.h>


HDROutput::HDROutput(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache)
    : IRenderPass(device, pipelineCache)
{
    std::array<VkShaderStageFlags, PipelineHDROutput::N_PARAMS> stageFlags;
    stageFlags[PipelineHDROutput::INPUT_IMAGE] = STAGE_FLAGS;

    // The format of the swapchain is set by resize().
    _pipeline = new PipelineHDROutput(device, pipelineCache, VK_FORMAT_UNDEFINED, stageFlags);

    _descriptorPool = new GPU::DescriptorPool(device, {
        DescriptorSetCombinedImageSampler::layoutBindings(STAGE_FLAGS)
    });

    _imageDescriptor = new DescriptorSetCombinedImageSampler(device, *_descriptorPool, STAGE_FLAGS);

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
}


HDROutput::~HDROutput()
{
    delete _image;

    delete _imageDescriptor;
    delete _descriptorPool;

    vkDestroySampler(_device.device(), _sampler, nullptr);

    delete _pipeline;
}


void HDROutput::resize(uint32_t width, uint32_t height, const VkSurfaceFormatKHR& targetFormat)
{
    delete _image;
    _image = nullptr;

    _image = new GPU::Image(
        "HDR interface",
        _device,
        DescriptorSetCombinedImageSampler::imageUsage() | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
        imageFormat(),
        width, height
    );

    _imageDescriptor->update(_sampler, *_image);
    _pipeline->resize(width, height, targetFormat.format);

    _hdr10 = targetFormat.colorSpace == VK_COLOR_SPACE_HDR10_ST2084_EXT;
}


void HDROutput::cmdRender(
    VkCommandBuffer commandBuffer,
    VkImage target,
    VkImageView targetView,
    float sdrWhite)
{
    _image->cmdBarrierTransition(
        commandBuffer,
        PipelineHDROutput::inputStageMask(),
        PipelineHDROutput::inputAccessMask(),
        PipelineHDROutput::inputLayout()
    );

    VkImageMemoryBarrier barrierTarget = {
        VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr,    // sType, pNext
        VK_ACCESS_NONE,                                     // srcAccessMask
        PipelineHDROutput::targetAccessMask(),              // dstAccessMask
        VK_IMAGE_LAYOUT_UNDEFINED,                          // oldLayout
        PipelineHDROutput::targetLayout(),                  // newLayout
        VK_QUEUE_FAMILY_IGNORED,                            // srcQueueFamilyIndex
        VK_QUEUE_FAMILY_IGNORED,                            // dstQueueFamilyIndex
        target,                                             // image
        { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }           // subresourceRange
    };

    const auto cmdTargetBarrier = [&](VkPipelineStageFlags dstStageMask) {
        vkCmdPipelineBarrier(
            commandBuffer,
            PipelineHDROutput::targetStageMask(),           // srcStageMask
            dstStageMask,                                   // dstStageMask
            0,                                              // dependencyFlags
            0, nullptr,                                     // pMemoryBarriers
            0, nullptr,                                     // pBufferMemoryBarriers
            1, &barrierTarget                               // pImageMemoryBarriers
        );
    };

    cmdTargetBarrier(PipelineHDROutput::targetStageMask());

    _pipeline->cmdRender(commandBuffer, *_imageDescriptor, { sdrWhite, _hdr10 ? 1 : 0 }, targetView);

    barrierTarget.srcAccessMask = PipelineHDROutput::targetAccessMask();
    barrierTarget.dstAccessMask = VK_ACCESS_NONE;
    barrierTarget.oldLayout = PipelineHDROutput::targetLayout();
    barrierTarget.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    cmdTargetBarrier(VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
}
