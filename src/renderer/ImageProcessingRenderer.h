#pragma once

#include <descriptor/DescriptorSetCombinedImageSampler.h>

#include <io/Document.h>

#include <pipeline/PipelineLuminanceLayers.h>
#include <pipeline/PipelineMix.h>
#include <pipeline/PipelineStandardAdjustments.h>
#include <pipeline/PipelineToHDR.h>
#include <pipeline/PipelineToSRGB.h>

#include <renderpass/Bloom.h>
#include <renderpass/DepthOfField.h>

#include <shader/bindings/common/structs.h>

#include <vkutils/Buffer.h>
#include <vkutils/DescriptorPool.h>
#include <vkutils/Device.h>
#include <vkutils/Image.h>
#include <vkutils/PipelineCache.h>

#include <array>
#include <atomic>

#define COMPOSITING_FORMAT VK_FORMAT_R16G16B16A16_SFLOAT
#define LUMINANCE_LAYERS_FORMAT VK_FORMAT_R16G16_SFLOAT

// Format of the sRGB encoded target: 16 bits per channel, for the exports.
#define LDR_FORMAT VK_FORMAT_R16G16B16A16_UNORM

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

    // The images of the document are used by cmdRender(): the document must
    // stay alive until another one is set.
    void setDocument(Document& document);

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

    // Operator mapping the highlights to the range of the LDR target. The HDR
    // target is left as is.
    void setToneMapping(ToneMapping toneMapping);

    void setBloomMix(float mix);

    // Depth of field, available when the document has a ZBuffer.
    // focusDepth: raw ZBuffer depth to focus on (see Document::focusDepthAt()).
    // blur: blur of the far background, in [0, 1] (0 disables the effect).
    // focusRange: part of the scene kept sharp around the focus, in [0, 1).
    void setFocusDepth(float focusDepth);
    void setDepthOfFieldBlur(float blur);
    void setDepthOfFieldRange(float focusRange);

    // Shape of the aperture: number of diaphragm blades (< 3 for a circular
    // aperture), rotation of the polygon in degrees and curvature of the
    // blades in [0, 1] (0: straight edges, 1: circular aperture).
    void setApertureBladeCount(int bladeCount);
    void setApertureRotation(float degrees);
    void setApertureBladeCurvature(float curvature);

    // Rendering of the depth of field: hybrid (gather with scattered
    // highlights, default) or layered (better occlusions, slower).
    void setDepthOfFieldLayered(bool layered);

    void setDefaultParameters();

    float temperature() const { return _standardAdjustmentsParams.temperature; }
    float tint()        const { return _standardAdjustmentsParams.tint; }
    float exposure()    const { return _standardAdjustmentsParams.exposure; }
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

    ToneMapping toneMapping() const { return (ToneMapping)_toneMappingParams.toneMapping; }

    float bloomMix()    const { return _mixParams.mixFactor; }

    float focusDepth()          const { return _depthOfFieldParams.focusDepth; }
    float depthOfFieldBlur()    const { return _depthOfFieldBlur; }
    float depthOfFieldRange()   const { return _depthOfFieldParams.focusRange; }
    int   apertureBladeCount()  const { return (int)_depthOfFieldParams.bladeCount; }
    float apertureRotation()    const { return _apertureRotation; }
    float apertureBladeCurvature() const { return _depthOfFieldParams.bladeCurvature; }
    bool  depthOfFieldLayered() const { return _depthOfFieldParams.layered > 0.5f; }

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
    void uploadStandardAdjustmentsParams();
    void uploadToneMappingParams();
    void uploadMixParams();
    void uploadDepthOfFieldParams();

    // True when the depth of field pass has something to do.
    bool depthOfFieldEnabled() const;

    // True when the bloom is mixed in the image.
    bool bloomEnabled() const;

    // True when an adjustment uses the luminance layers.
    bool localAdjustmentsEnabled() const;

    void createImages(uint32_t width, uint32_t height);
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

    DescriptorSetCombinedImageSampler* _luminanceLayersDescriptor = nullptr;

    DescriptorSetUniformBuffer* _standardAdjustmentsParamsDescriptor = nullptr;
    DescriptorSetUniformBuffer* _toneMappingParamsDescriptor = nullptr;
    DescriptorSetUniformBuffer* _mixParamsDescriptor = nullptr;
    DescriptorSetUniformBuffer* _depthOfFieldParamsDescriptor = nullptr;

    PipelineLuminanceLayers*        _pipelineLuminanceLayers        = nullptr;
    PipelineStandardAdjustments*    _pipelineStandardAdjustments    = nullptr;
    PipelineToHDR*                  _pipelineToHDR                  = nullptr;
    PipelineToSRGB*                 _pipelineToSRGB                 = nullptr;
    PipelineMix*                    _pipelineMix                    = nullptr;
    Bloom*                          _pipelineBloom                  = nullptr;
    DepthOfField*                   _pipelineDepthOfField           = nullptr;

    // Original image and its depth, owned by the document (no depth: nullptr)
    GPU::Image* _inputImage     = nullptr;
    GPU::Image* _inputZbuffer   = nullptr;

    // Ping pong images for processed image
    // 1 extra image is used for bloom effect
    std::array<GPU::Image*, 3> _imageProcessed = { nullptr };

    // Luminance layers of the input of the standard adjustments, kept between
    // two renders: they are only computed again when this input changed, not
    // when an adjustment did.
    GPU::Image* _luminanceLayers = nullptr;
    bool _luminanceLayersOutdated = true;

    // Standard adjustments parameters
    StandardAdjustmentsParams _standardAdjustmentsParams;
    GPU::Buffer* _standardAdjustmentsParamsBuffer = nullptr;
    StandardAdjustmentsParams* _mappedStandardAdjustmentsParams = nullptr;

    // Tone mapping parameters
    ToneMappingParams _toneMappingParams;
    GPU::Buffer* _toneMappingParamsBuffer = nullptr;
    ToneMappingParams* _mappedToneMappingParams = nullptr;

    // Bloom resources
    BloomResources* _bloomResources = nullptr;

    // Mix resources
    MixParams _mixParams;
    GPU::Buffer* _mixParamsBuffer = nullptr;
    MixParams* _mappedMixParams = nullptr;

    // Depth of field resources
    DepthOfFieldParams _depthOfFieldParams;
    GPU::Buffer* _depthOfFieldParamsBuffer = nullptr;
    DepthOfFieldParams* _mappedDepthOfFieldParams = nullptr;
    DepthOfFieldResources* _depthOfFieldResources = nullptr;

    // Blur requested through setDepthOfFieldBlur(), in [0, 1].
    float _depthOfFieldBlur = 0.0f;

    // Aperture rotation requested through setApertureRotation(), in degrees.
    float _apertureRotation = 0.0f;

    std::atomic<bool> _needsRender = true;

    const VkShaderStageFlags IMAGE_PROCESSED_STAGE_FLAGS =
        DepthOfField::      stageFlagsForParam(DepthOfField::       INPUT_IMAGE)    |
        DepthOfField::      stageFlagsForParam(DepthOfField::       INPUT_ZBUFFER)  |
        Bloom::             stageFlagsForParam(Bloom::              INPUT_IMAGE)    |
        PipelineMix::       stageFlagsForParam(PipelineMix::        INPUT_A)        |
        PipelineMix::       stageFlagsForParam(PipelineMix::        INPUT_B)        |
        PipelineLuminanceLayers::    stageFlagsForParam(PipelineLuminanceLayers::    INPUT_RENDER) |
        PipelineStandardAdjustments::stageFlagsForParam(PipelineStandardAdjustments::INPUT_RENDER) |
        PipelineStandardAdjustments::stageFlagsForParam(PipelineStandardAdjustments::INPUT_LAYERS) |
        PipelineToHDR::     stageFlagsForParam(PipelineToHDR::      INPUT_RENDER)   |
        PipelineToSRGB::    stageFlagsForParam(PipelineToSRGB::     INPUT_RENDER);

    const VkShaderStageFlags STANDARD_ADJUSTMENTS_PARAMS_STAGE_FLAGS =
        PipelineStandardAdjustments::stageFlagsForParam(PipelineStandardAdjustments::STANDARD_ADJUSTMENTS_PARAMS);

    const VkShaderStageFlags TONE_MAPPING_PARAMS_STAGE_FLAGS =
        PipelineToSRGB::stageFlagsForParam(PipelineToSRGB::TONE_MAPPING_PARAMS);

    const VkShaderStageFlags MIX_PARAMS_STAGE_FLAGS =
        PipelineMix::stageFlagsForParam(PipelineMix::MIX_PARAMS);

    const VkShaderStageFlags DEPTH_OF_FIELD_PARAMS_STAGE_FLAGS =
        DepthOfField::stageFlagsForParam(DepthOfField::DOF_PARAMS);
};