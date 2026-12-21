#pragma once

#include <descriptor/DescriptorSetCombinedImageSampler.h>

#include <io/Document.h>

#include <pipeline/PipelineExposure.h>
#include <pipeline/PipelineMix.h>
#include <pipeline/PipelineStandardAdjustments.h>
#include <pipeline/PipelineToHDR.h>
#include <pipeline/PipelineToSRGB.h>

#include <renderpass/Bloom.h>

#include <shader/bindings/common/structs.h>

#include <vkutils/Buffer.h>
#include <vkutils/DescriptorPool.h>
#include <vkutils/Device.h>
#include <vkutils/Image.h>
#include <vkutils/PipelineCache.h>

#include <array>
#include <atomic>

#define COMPOSITING_FORMAT VK_FORMAT_R16G16B16A16_SFLOAT
#define BLOOM_MAX_STEPS 6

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

    // Adjustments of the Basic panel of Lightroom. exposure is in stops, gamma
    // is a power > 0 (1 by default), the other parameters are in [-1, 1]
    // (-100 to +100 in Lightroom), 0 by default.
    void setTemperature(float temperature);
    void setTint(float tint);
    void setExposure(float exposure);
    void setContrast(float contrast);
    void setHighlights(float highlights);
    void setShadows(float shadows);
    void setWhites(float whites);
    void setBlacks(float blacks);
    void setTexture(float texture);
    void setClarity(float clarity);
    void setVibrance(float vibrance);
    void setSaturation(float saturation);
    void setGamma(float gamma);

    void setBloomMix(float mix);

    void setDefaultParameters();

    float temperature() const { return _standardAdjustmentsParams.temperature; }
    float tint()        const { return _standardAdjustmentsParams.tint; }
    float exposure()    const { return _exposureParams.exposure; }
    float contrast()    const { return _standardAdjustmentsParams.contrast; }
    float highlights()  const { return _standardAdjustmentsParams.highlights; }
    float shadows()     const { return _standardAdjustmentsParams.shadows; }
    float whites()      const { return _standardAdjustmentsParams.whites; }
    float blacks()      const { return _standardAdjustmentsParams.blacks; }
    float texture()     const { return _standardAdjustmentsParams.texture; }
    float clarity()     const { return _standardAdjustmentsParams.clarity; }
    float vibrance()    const { return _standardAdjustmentsParams.vibrance; }
    float saturation()  const { return _standardAdjustmentsParams.saturation; }
    float gamma()       const { return _standardAdjustmentsParams.gamma; }

    float bloomMix()    const { return _mixParams.mixFactor; }

    void cmdRender(
        VkCommandBuffer commandBuffer,
        GPU::Image& targetHDR,
        GPU::Image& targetLDR
    );

    // True when the document or a parameter changed since the last
    // cmdRender(): the targets do not need to be rendered again otherwise.
    bool needsRender() const { return _needsRender; }

    // Forces the next render, e.g. after the targets were used outside of
    // the renderer. Safe to call from any thread.
    void invalidate() { _needsRender = true; }

private:
    // Copy the parameters to the GPU buffers.
    void uploadExposureParams();
    void uploadStandardAdjustmentsParams();
    void uploadMixParams();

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

    // 1 extra descriptor is used for bloom effect
    std::array<DescriptorSetCombinedImageSampler*, 3> _imageProcessedDescriptor = { nullptr };

    DescriptorSetUniformBuffer* _exposureParamsDescriptor = nullptr;
    DescriptorSetUniformBuffer* _standardAdjustmentsParamsDescriptor = nullptr;
    DescriptorSetUniformBuffer* _mixParamsDescriptor = nullptr;

    PipelineExposure*               _pipelineExposure               = nullptr;
    PipelineStandardAdjustments*    _pipelineStandardAdjustments    = nullptr;
    PipelineToHDR*                  _pipelineToHDR                  = nullptr;
    PipelineToSRGB*                 _pipelineToSRGB                 = nullptr;
    PipelineMix*                    _pipelineMix                    = nullptr;
    Bloom*                          _pipelineBloom                  = nullptr;

    // Copy of the original image
    GPU::Image* _inputImage     = nullptr;
    GPU::Image* _inputZbuffer   = nullptr;

    // Ping pong images for processed image
    // 1 extra image is used for bloom effect
    std::array<GPU::Image*, 3> _imageProcessed = { nullptr };

    // Exposure parameters
    ExposureParams _exposureParams;
    GPU::Buffer* _exposureParamsBuffer = nullptr;
    ExposureParams* _mappedExposureParams = nullptr;

    // Standard adjustments parameters
    StandardAdjustmentsParams _standardAdjustmentsParams;
    GPU::Buffer* _standardAdjustmentsParamsBuffer = nullptr;
    StandardAdjustmentsParams* _mappedStandardAdjustmentsParams = nullptr;

    // Bloom resources
    BloomResources* _bloomResources = nullptr;

    // Mix resources
    MixParams _mixParams;
    GPU::Buffer* _mixParamsBuffer = nullptr;
    MixParams* _mappedMixParams = nullptr;

    std::atomic<bool> _needsRender = true;

    const VkShaderStageFlags IMAGE_PROCESSED_STAGE_FLAGS =
        PipelineExposure::  stageFlagsForParam(PipelineExposure::   INPUT_RENDER)   |
        Bloom::             stageFlagsForParam(Bloom::              INPUT_IMAGE)    |
        PipelineMix::       stageFlagsForParam(PipelineMix::        INPUT_A)        |
        PipelineMix::       stageFlagsForParam(PipelineMix::        INPUT_B)        |
        PipelineToHDR::     stageFlagsForParam(PipelineToHDR::      INPUT_RENDER)   |
        PipelineToSRGB::    stageFlagsForParam(PipelineToSRGB::     INPUT_RENDER);

    const VkShaderStageFlags EXPOSURE_PARAMS_STAGE_FLAGS =
        PipelineExposure::stageFlagsForParam(PipelineExposure::EXPOSURE_PARAMS);

    const VkShaderStageFlags STANDARD_ADJUSTMENTS_PARAMS_STAGE_FLAGS =
        PipelineStandardAdjustments::stageFlagsForParam(PipelineStandardAdjustments::STANDARD_ADJUSTMENTS_PARAMS);

    const VkShaderStageFlags MIX_PARAMS_STAGE_FLAGS =
        PipelineMix::stageFlagsForParam(PipelineMix::MIX_PARAMS);
};