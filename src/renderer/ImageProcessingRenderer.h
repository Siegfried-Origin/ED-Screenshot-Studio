#pragma once

#include <descriptor/DescriptorSetCombinedImageSampler.h>

#include <io/Document.h>

#include <pipeline/PipelineExposure.h>
#include <pipeline/PipelineStandardAdjustments.h>
#include <pipeline/PipelineToHDR.h>
#include <pipeline/PipelineToSRGB.h>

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
        const GPU::PipelineCache& pipelineCache,
		VkFormat formatHDR
    );

    ~ImageProcessingRenderer();

    void setDocument(
        VkCommandBuffer commandBuffer,
        VkFence fenceStaging,
        VkQueue queue,
        Document& document
    );

    void setExposure(float exposure);
    void setContrast(float contrast);
    void setHighlights(float highlights);
    void setShadows(float shadows);
    void setWhite(float white);
    void setBlack(float black);
    void setClarity(float clarity);
    void setVibrance(float vibrance);
    void setSaturation(float saturation);
    void setGamma(float gamma);

    void setDefaultParameters();

    float exposure()    const { return _exposureParams.exposure; }
    float contrast()    const { return _standardAdjustmentsParams.contrast; }
    float highlights()  const { return _standardAdjustmentsParams.highlights; }
    float shadows()     const { return _standardAdjustmentsParams.shadows; }
    float white()       const { return _standardAdjustmentsParams.white; }
    float black()       const { return _standardAdjustmentsParams.black; }
    float clarity()     const { return _standardAdjustmentsParams.clarity; }
    float vibrance()    const { return _standardAdjustmentsParams.vibrance; }
    float saturation()  const { return _standardAdjustmentsParams.saturation; }
    float gamma()       const { return _standardAdjustmentsParams.gamma; }

    void cmdRender(
        VkCommandBuffer commandBuffer,
        GPU::Image& targetHDR,
        GPU::Image& targetLDR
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

    DescriptorSetUniformBuffer* _exposureParamsDescriptor = nullptr;
    DescriptorSetUniformBuffer* _standardAdjustmentsParamsDescriptor = nullptr;

    PipelineExposure*               _pipelineExposure               = nullptr;
    PipelineStandardAdjustments*    _pipelineStandardAdjustments    = nullptr;
    PipelineToHDR*                  _pipelineToHDR                  = nullptr;
    PipelineToSRGB*                 _pipelineToSRGB                 = nullptr;

    // Copy of the original image
    GPU::Image* _inputImage     = nullptr;
    GPU::Image* _inputZbuffer   = nullptr;

    // Ping pong images for processed image
    std::array<GPU::Image*, 2> _imageProcessed = { nullptr };

    // Exposure parameters
    ExposureParams _exposureParams;
    GPU::Buffer* _exposureParamsBuffer = nullptr;
    ExposureParams* _mappedExposureParams = nullptr;

    // Standard adjustments parameters
    StandardAdjustmentsParams _standardAdjustmentsParams;
    GPU::Buffer* _standardAdjustmentsParamsBuffer = nullptr;
    StandardAdjustmentsParams* _mappedStandardAdjustmentsParams = nullptr;

    const VkShaderStageFlags IMAGE_PROCESSED_STAGE_FLAGS =
        PipelineExposure::  stageFlagsForParam(PipelineExposure::   INPUT_RENDER)   |
        PipelineToHDR::     stageFlagsForParam(PipelineToHDR::      INPUT_RENDER)   |
        PipelineToSRGB::    stageFlagsForParam(PipelineToSRGB::     INPUT_RENDER);

    const VkShaderStageFlags EXPOSURE_PARAMS_STAGE_FLAGS =
        PipelineExposure::stageFlagsForParam(PipelineExposure::EXPOSURE_PARAMS);

    const VkShaderStageFlags STANDARD_ADJUSTMENTS_PARAMS_STAGE_FLAGS =
        PipelineStandardAdjustments::stageFlagsForParam(PipelineStandardAdjustments::STANDARD_ADJUSTMENTS_PARAMS);
};