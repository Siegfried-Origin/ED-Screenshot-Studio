#include "ImageProcessingRenderer.h"

#include <vkutils/util.h>


ImageProcessingRenderer::ImageProcessingRenderer(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache
)
    : _device(device)
    , _pipelineCache(pipelineCache)
{
    // All stages
    const VkImageUsageFlags usageAllStages = PipelineExposure::targetUsage();

    // Create sampler
    const VkSamplerCreateInfo samplerCreateInfo = {
        VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, nullptr,     // sType, pNext
        0,                                                  // flags
        VK_FILTER_LINEAR,                                   // magFilter
        VK_FILTER_LINEAR,                                   // minFilter
        VK_SAMPLER_MIPMAP_MODE_LINEAR,                      // mipmapMode
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,              // addressModeU
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,              // addressModeV
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,              // addressModeW
        0.0f,                                               // mipLodBias
        VK_FALSE,                                           // anisotropyEnable
        1.0f,                                               // maxAnisotropy
        VK_FALSE,                                           // compareEnable
        VK_COMPARE_OP_ALWAYS,                               // compareOp
        0.0f,                                               // minLod
        1.0f,                                               // maxLod
        VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK,            // borderColor
        VK_FALSE                                            // unnormalizedCoordinates
    };

    VK_THROW_IF_FAILED(vkCreateSampler(device.device(), &samplerCreateInfo, nullptr, &_samplerProcessed));

    // Create descriptor pool for all descriptor sets
    _descriptorPool = new GPU::DescriptorPool(device,
        {
            DescriptorSetCombinedImageSampler::layoutBindings(IMAGE_PROCESSED_STAGE_FLAGS), // Input image
            DescriptorSetCombinedImageSampler::layoutBindings(IMAGE_PROCESSED_STAGE_FLAGS), // Input zbuffer
            DescriptorSetCombinedImageSampler::layoutBindings(IMAGE_PROCESSED_STAGE_FLAGS), // Ping image
            DescriptorSetCombinedImageSampler::layoutBindings(IMAGE_PROCESSED_STAGE_FLAGS), // Pong image
            DescriptorSetUniformBuffer::layoutBindings(TONEMAP_PARAMS_STAGE_FLAGS)
        }
    );

    _imageInputDescriptor = new DescriptorSetCombinedImageSampler(
        device,
        *_descriptorPool,
        IMAGE_PROCESSED_STAGE_FLAGS
    );

    _imageZbufferDescriptor = new DescriptorSetCombinedImageSampler(
        device,
        *_descriptorPool,
        IMAGE_PROCESSED_STAGE_FLAGS
    );

    for (size_t i = 0; i < _imageProcessed.size(); ++i) {
        _imageProcessedDescriptor[i] = new DescriptorSetCombinedImageSampler(
            device,
            *_descriptorPool,
            IMAGE_PROCESSED_STAGE_FLAGS
        );
    }

    _tonemapParamsDescriptor = new DescriptorSetUniformBuffer(
        device,
        *_descriptorPool,
        TONEMAP_PARAMS_STAGE_FLAGS
    );

    // Create pipelines
    std::array<VkShaderStageFlags, PipelineExposure::N_PARAMS> exposureStageFlags;
    exposureStageFlags[PipelineExposure::INPUT_RENDER]      = IMAGE_PROCESSED_STAGE_FLAGS;
    exposureStageFlags[PipelineExposure::TONEMAP_PARAMS]    = TONEMAP_PARAMS_STAGE_FLAGS;

    _pipelineExposure = new PipelineExposure(
        device,
        pipelineCache,
        COMPOSITING_FORMAT,
        exposureStageFlags
    );

    // Create tonemap parameters buffer
    _tonemapParamsBuffer = new GPU::Buffer(
        device,
        sizeof(PostProcessParams),
        _tonemapParamsDescriptor->bufferUsage(),
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    _tonemapParamsDescriptor->update(*_tonemapParamsBuffer);

    _tonemapParamsBuffer->bind();
    _mappedTonemapParams = (PostProcessParams*)(_tonemapParamsBuffer->mappedMemory());

    // Set default tonemap parameters
    _tonemapParams.exposure = glm::vec4(0.0f);
    _tonemapParams.gamma = glm::vec4(1.0f);
    setTonemapParams(_tonemapParams.exposure.x, _tonemapParams.gamma.x);
}


ImageProcessingRenderer::~ImageProcessingRenderer()
{
    destroyImages();

    delete _tonemapParamsDescriptor;

    for (size_t i = 0; i < _imageProcessed.size(); ++i) {
        delete _imageProcessedDescriptor[i];
    }
    
    delete _imageInputDescriptor;
    delete _imageZbufferDescriptor;
    delete _descriptorPool;

    vkDestroySampler(_device.device(), _samplerProcessed, nullptr);

    delete _pipelineExposure;
    delete _tonemapParamsBuffer;
}


void ImageProcessingRenderer::setDocument(
    VkCommandBuffer commandBuffer,
    VkFence fenceStaging,
    VkQueue queue, 
    Document& document)
{
    destroyImages();
    createImages(document.width(), document.height(), document.format());

    // Copy input image to GPU image
    VK_THROW_IF_FAILED(vkWaitForFences(_device.device(), 1, &fenceStaging, VK_TRUE, UINT64_MAX));
    VK_THROW_IF_FAILED(vkResetFences(_device.device(), 1, &fenceStaging));

    VkCommandBufferBeginInfo beginInfo = {
        VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,     // sType, pNext
        VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,              // flags
        nullptr                                                   // pInheritanceInfo
    };

    VK_THROW_IF_FAILED(vkBeginCommandBuffer(commandBuffer, &beginInfo));

    // Copy RGB image
    document.imageRGB().cmdBarrierTransition(
        commandBuffer,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_ACCESS_TRANSFER_READ_BIT,
        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL
    );

    _inputImage->cmdBarrierTransition(
        commandBuffer,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
    );

    const VkImageCopy copyRegion = {
        { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },         // srcSubresource
        { 0, 0, 0 },                                    // srcOffset
        { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },         // dstSubresource
        { 0, 0, 0 },                                    // dstOffset
        { document.width(), document.height(), 1 }  // extent
    };

    vkCmdCopyImage(
        commandBuffer,
        document.imageRGB().image(),
        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        _inputImage->image(),
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        1,
        &copyRegion
    );

    // Copy Z image
    if (document.hasZBuffer()) {
        document.imageZ().cmdBarrierTransition(
            commandBuffer,
            VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_ACCESS_TRANSFER_READ_BIT,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL
        );

        _inputZbuffer->cmdBarrierTransition(
            commandBuffer,
            VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
        );

        const VkImageCopy copyRegionZ = {
            { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },         // srcSubresource
            { 0, 0, 0 },                                    // srcOffset
            { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },         // dstSubresource
            { 0, 0, 0 },                                    // dstOffset
            { document.width(), document.height(), 1 }      // extent
        };

        vkCmdCopyImage(
            commandBuffer,
            document.imageZ().image(),
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            _inputZbuffer->image(),
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            1,
            &copyRegionZ
        );
    }
    else {
        _inputZbuffer->cmdBarrierTransition(
            commandBuffer,
            VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
        );

        const VkClearColorValue clearValue = { 0, 0, 0, 0 };
        const VkImageSubresourceRange clearRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };

        vkCmdClearColorImage(
            commandBuffer,
            _inputZbuffer->image(),
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            &clearValue,
            1,
            &clearRange
        );
    }

    vkEndCommandBuffer(commandBuffer);

    const VkSubmitInfo submitInfo = {
        VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr,         // sType, pNext
        0, nullptr,                                     // waitSemaphoreCount, pWaitSemaphores
        nullptr,                                        // pWaitDstStageMask
        1, &commandBuffer,                              // commandBufferCount, pCommandBuffers
        0, nullptr                                      // signalSemaphoreCount, pSignalSemaphores
    };

    vkQueueSubmit(queue, 1, &submitInfo, fenceStaging);

    _imageInputDescriptor   ->update(_samplerProcessed, *_inputImage);
    _imageZbufferDescriptor ->update(_samplerProcessed, *_inputZbuffer);

    _pipelineExposure->resize(document.width(), document.height(), COMPOSITING_FORMAT);
}


void ImageProcessingRenderer::setTonemapParams(float exposure, float gamma)
{
    _tonemapParams.exposure = glm::vec4(exposure);
    _tonemapParams.gamma    = glm::vec4(gamma);

    std::memcpy(_mappedTonemapParams, &_tonemapParams, sizeof(PostProcessParams));
}


void ImageProcessingRenderer::cmdRender(
    VkCommandBuffer commandBuffer,
    GPU::Image& target)
{
    //uint32_t iPingPong = 0;
    _inputImage->cmdBarrierTransition(
        commandBuffer,
        PipelineExposure::inputStageMask(),
        PipelineExposure::inputAccessMask(),
        PipelineExposure::inputLayout()
    );

    target.cmdBarrierTransition(
        commandBuffer,
        PipelineExposure::targetStageMask(),
        PipelineExposure::targetAccessMask(),
        PipelineExposure::targetLayout()
    );

    _pipelineExposure->cmdRender(
        commandBuffer,
        *_imageInputDescriptor,
        *_tonemapParamsDescriptor,
        target.imageView()
    );
}


void ImageProcessingRenderer::createImages(uint32_t width, uint32_t height, VkFormat srcImageFormat)
{
    _inputImage = new GPU::Image(
        _device,
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | _imageInputDescriptor->imageUsage() | PipelineExposure::targetUsage(),
        srcImageFormat,
        width, height
    );

    _inputZbuffer = new GPU::Image(
        _device,
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | _imageZbufferDescriptor->imageUsage() | PipelineExposure::targetUsage(),
        VK_FORMAT_R32_SFLOAT,
        width, height
    );

    for (size_t i = 0; i < _imageProcessed.size(); ++i) {
        _imageProcessed[i] = new GPU::Image(
            _device,
            _imageProcessedDescriptor[i]->imageUsage() | PipelineExposure::targetUsage(),
            COMPOSITING_FORMAT,
            width, height
        );

        _imageProcessedDescriptor[i]->update(_samplerProcessed, *_imageProcessed[i]);
    }
}


void ImageProcessingRenderer::destroyImages()
{
    delete _inputImage;
    _inputImage = nullptr;

    delete _inputZbuffer;
    _inputZbuffer = nullptr;

    for (size_t i = 0; i < _imageProcessed.size(); ++i) {
        delete _imageProcessed[i];
        _imageProcessed[i] = nullptr;
    }
}
