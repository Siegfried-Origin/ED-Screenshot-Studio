#pragma once

#include <descriptor/DescriptorSetCombinedImageSampler.h>

#include <io/Document.h>

#include <pipeline/PipelineExposure.h>

#include <shader/bindings/common/structs.h>

#include <vkutils/Buffer.h>
#include <vkutils/DescriptorPool.h>
#include <vkutils/Device.h>
#include <vkutils/Image.h>
#include <vkutils/PipelineCache.h>

#include <array>

#define COMPOSITING_FORMAT VK_FORMAT_R16G16B16A16_SFLOAT


class ImageProcessingRenderer
{
public:
    ImageProcessingRenderer(
        const GPU::Device&        device,
        const GPU::PipelineCache& pipelineCache
    );

    ~ImageProcessingRenderer();

    void setDocument(
        VkCommandBuffer commandBuffer,
        VkFence fenceStaging,
        VkQueue queue,
        Document& document
    );

    void setTonemapParams(float exposure, float gamma);

    glm::vec4 exposure() const { return _tonemapParams.exposure; }
    glm::vec4 gamma() const { return _tonemapParams.gamma; }

    void cmdRender(
        VkCommandBuffer commandBuffer,
        GPU::Image& target
    );

private:
    void createImages(uint32_t width, uint32_t height, VkFormat srcImageFormat);
    void destroyImages();

private:
    // References to external objects
    const GPU::Device&          _device;
    const GPU::PipelineCache&   _pipelineCache;

    VkSampler _samplerProcessed = VK_NULL_HANDLE;

    GPU::DescriptorPool* _descriptorPool = nullptr;

    DescriptorSetCombinedImageSampler* _imageInputDescriptor    = nullptr;
    DescriptorSetCombinedImageSampler* _imageZbufferDescriptor  = nullptr;

    std::array<DescriptorSetCombinedImageSampler*, 2> _imageProcessedDescriptor = { nullptr };

    DescriptorSetUniformBuffer* _tonemapParamsDescriptor = nullptr;

    PipelineExposure* _pipelineExposure = nullptr;

    // Copy of the original image
    GPU::Image* _inputImage     = nullptr;
    GPU::Image* _inputZbuffer   = nullptr;

    // Ping pong images for processed image
    std::array<GPU::Image*, 2> _imageProcessed = { nullptr };

    // Tonemap parameters
    PostProcessParams _tonemapParams;
    GPU::Buffer* _tonemapParamsBuffer = nullptr;
    PostProcessParams* _mappedTonemapParams = nullptr;

    const VkShaderStageFlags IMAGE_PROCESSED_STAGE_FLAGS =
        PipelineExposure::stageFlagsForParam(PipelineExposure::INPUT_RENDER);

    const VkShaderStageFlags TONEMAP_PARAMS_STAGE_FLAGS =
        PipelineExposure::stageFlagsForParam(PipelineExposure::TONEMAP_PARAMS);
};