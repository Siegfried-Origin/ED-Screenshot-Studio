#pragma once

#include <descriptor/DescriptorSetCombinedImageSampler.h>

#include <io/Document.h>

#include <pipeline/PipelineColorGrading.h>
#include <pipeline/PipelineDepthFog.h>
#include <pipeline/PipelineLuminanceLayers.h>
#include <pipeline/PipelineMix.h>
#include <pipeline/PipelineStandardAdjustments.h>
#include <pipeline/PipelineToHDR.h>
#include <pipeline/PipelineToSRGB.h>
#include <pipeline/lens/PipelineLensComposite.h>
#include <pipeline/masks/PipelineMaskOverlay.h>

#include <renderer/CutoutSettings.h>
#include <renderer/LocalMask.h>
#include <renderer/RetouchSpot.h>
#include <renderer/ToneCurve.h>

#include <renderpass/Bloom.h>
#include <renderpass/BrushMasks.h>
#include <renderpass/Cutout.h>
#include <renderpass/DepthOfField.h>
#include <renderpass/Glare.h>
#include <renderpass/Retouch.h>
#include <renderpass/SMAA.h>

#include <shader/bindings/common/structs.h>

#include <vkutils/Buffer.h>
#include <vkutils/DescriptorPool.h>
#include <vkutils/Device.h>
#include <vkutils/Image.h>
#include <vkutils/PipelineCache.h>

#include <array>
#include <atomic>
#include <vector>

#define COMPOSITING_FORMAT VK_FORMAT_R16G16B16A16_SFLOAT
#define LUMINANCE_LAYERS_FORMAT VK_FORMAT_R16G16_SFLOAT

// Format of the sRGB encoded target: 16 bits per channel, for the exports.
#define LDR_FORMAT VK_FORMAT_R16G16B16A16_UNORM

// Format of the target for a HDR display: sRGB encoded, with values over 1.
#define HDR_DISPLAY_FORMAT VK_FORMAT_R16G16B16A16_SFLOAT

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

    // Spots replaced in the original image, before any other effect. The
    // ZBuffer is left as is.
    void setRetouches(const std::vector<RetouchSpot>& spots);

    // Smooths the jagged edges of the image, before any effect.
    void setAntialiasing(bool antialiasing);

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

    // Brightest value of the HDR display, relative to the SDR white: the tone
    // mapping brings the highlights of the HDR display target to this range.
    void setDisplayHeadroom(float headroom);

    // Tone curves of all the channels, then of the red, green and blue ones,
    // on the tone mapped image.
    void setToneCurves(const std::array<ToneCurve, 4>& curves);

    // Color mixer (HSL panel of Lightroom): hue, saturation and luminance of
    // the COLOR_MIXER_* color ranges, in [-1, 1], 0 by default.
    using ColorMixerValues = std::array<float, COLOR_MIXER_COLORS>;

    void setColorMixer(const ColorMixerValues& hue, const ColorMixerValues& saturation, const ColorMixerValues& luminance);

    void setBloomMix(float mix);

    // Red glow of the film around the light sources, in [0, 1].
    void setHalation(float halation);

    // Diffraction spikes of the light sources, along the normals of the blades
    // of the aperture: strength and length, in [0, 1]. A circular aperture has
    // none.
    void setDiffractionSpikes(float strength, float length);

    // Linear luminance over which a pixel is a light source, for the halation
    // and the spikes.
    void setGlareThreshold(float threshold);

    // Color fringes toward the corners of the image: strength, in [0, 5], and
    // spread, see LensParams.
    void setChromaticAberration(float strength, float spread);

    // Vignette, see ColorGradingParams.
    void setVignette(float amount, float midpoint, float feather, float roundness);

    // Frame of the vignette, the crop rectangle: center and half size, in
    // pixels, in the space of the image rotated around its center.
    void setVignetteFrame(const vec2& center, const vec2& halfSize, float cosAngle, float sinAngle);

    // Film grain: strength and roughness in [0, 1], size in pixels.
    void setGrain(float amount, float size, float roughness);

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

    // Quality of the depth of field: fast (default) for editing, or high for
    // the final image (full resolution up to a size, denser samples and more
    // layers, slower). It is not reset by setDefaultParameters().
    void setDepthOfFieldHighQuality(bool highQuality);

    // While a setting is being dragged, the high quality depth of field is
    // rendered in fast quality, to follow the mouse. The final quality is
    // rendered once the preview is over.
    void setPreview(bool preview);

    // Fog between the camera and the geometry, available when the document has
    // a ZBuffer.
    // amount: opacity of the thickest fog, in [0, 1] (0 disables the effect).
    // distance: where the fog gets thick, as a position in the depth range of
    // the document (see DepthRange).
    // softness: spread of the fog over the depth range, in [0, 1] (0.25 is a
    // uniform fog).
    // color: sRGB encoded.
    // sky: fog in front of the sky, in [0, 1].
    void setFogAmount(float amount);
    void setFogDistance(float distance);
    void setFogSoftness(float softness);
    void setFogColor(const glm::vec3& color);
    void setFogSky(float sky);

    // Masks with their own adjustments, added to the ones above. overlay is
    // the index of the mask shown over the LDR target, -1 for none.
    void setLocalMasks(const std::vector<LocalMask>& masks, int overlay = -1);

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

    bool antialiasing() const { return _antialiasing; }

    ToneMapping toneMapping() const { return (ToneMapping)_toneMappingParams.toneMapping; }

    float bloomMix()    const { return _mixParams.mixFactor; }

    float focusDepth()          const { return _depthOfFieldParams.focusDepth; }
    float depthOfFieldBlur()    const { return _depthOfFieldBlur; }
    float depthOfFieldRange()   const { return _depthOfFieldParams.focusRange; }
    int   apertureBladeCount()  const { return (int)_depthOfFieldParams.bladeCount; }
    float apertureRotation()    const { return _apertureRotation; }
    float apertureBladeCurvature() const { return _depthOfFieldParams.bladeCurvature; }
    bool  depthOfFieldHighQuality() const { return _depthOfFieldHighQuality; }

    // Isolates the part of the image chosen by the local masks. The alpha of the
    // targets is then the opacity of the image, whose color is not multiplied by
    // it. Not done while a mask is shown over the image.
    void setCutout(const CutoutSettings& settings);

    // targetDisplay: optional, the LDR target with the highlights of a HDR
    // display (HDR_DISPLAY_FORMAT).
    void cmdRender(
        VkCommandBuffer commandBuffer,
        GPU::Image& targetHDR,
        GPU::Image& targetLDR,
        GPU::Image* targetDisplay = nullptr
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

    // Depth of field parameters and resources that depend on the quality.
    void setDepthOfFieldSampling();
    void updateDepthOfFieldQuality(bool highQuality);
    void resizeDepthOfField();

    // ZBuffer of the masks: after the depth of field, it also describes the
    // blurred edges of the objects (see DepthOfFieldResources).
    const DescriptorSetCombinedImageSampler& masksZbufferDescriptor() const;
    GPU::Image& masksZbuffer() const;
    void uploadLensParams();
    void uploadColorGradingParams();
    void uploadFinishingParams();
    void uploadDepthFogParams();

    // Renders the scene again, instead of keeping it from the last render.
    void invalidateScene();

    // Same, for a change of the image which the light sources come from: the
    // spikes and the halation are rendered again too.
    void invalidateSceneEffects();

    // First passes, up to the bloom: what the camera sees, before the
    // adjustments. Sets _scene.
    void cmdRenderScene(VkCommandBuffer commandBuffer);

    // Converts a mask for the shaders. channel: channel of a painted mask.
    LocalMaskParams localMaskParams(const LocalMask& mask, int channel) const;

    // True when the fog pass has something to do.
    bool depthFogEnabled() const;

    // True when the depth of field pass has something to do.
    bool depthOfFieldEnabled() const;

    // True when the lens pass has something to do: any of its effects.
    bool lensEnabled() const;
    bool spikesEnabled() const;
    bool halationEnabled() const;

    // True when the color grading pass has something to do.
    bool colorGradingEnabled() const;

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

    // ZBuffer of the masks without a depth of field (see local_masks.h).
    DescriptorSetCombinedImageSampler* _masksZbufferDescriptor  = nullptr;

    // 1 extra descriptor is used for bloom effect
    std::array<DescriptorSetCombinedImageSampler*, 3> _imageProcessedDescriptor = { nullptr };

    DescriptorSetCombinedImageSampler* _luminanceLayersDescriptor = nullptr;

    DescriptorSetUniformBuffer* _standardAdjustmentsParamsDescriptor = nullptr;
    DescriptorSetUniformBuffer* _toneMappingParamsDescriptor = nullptr;
    DescriptorSetUniformBuffer* _mixParamsDescriptor = nullptr;
    DescriptorSetUniformBuffer* _depthOfFieldParamsDescriptor = nullptr;
    DescriptorSetUniformBuffer* _lensParamsDescriptor = nullptr;
    DescriptorSetUniformBuffer* _colorGradingParamsDescriptor = nullptr;
    DescriptorSetUniformBuffer* _finishingParamsDescriptor = nullptr;
    DescriptorSetUniformBuffer* _depthFogParamsDescriptor = nullptr;
    DescriptorSetUniformBuffer* _localMasksParamsDescriptor = nullptr;
    DescriptorSetUniformBuffer* _depthOfFieldMasksParamsDescriptor = nullptr;

    // Painted masks
    DescriptorSetCombinedImageSampler* _brushMasksDescriptor = nullptr;

    // Retouched image
    DescriptorSetCombinedImageSampler* _retouchDescriptor = nullptr;

    PipelineLuminanceLayers*        _pipelineLuminanceLayers        = nullptr;
    PipelineStandardAdjustments*    _pipelineStandardAdjustments    = nullptr;
    PipelineToHDR*                  _pipelineToHDR                  = nullptr;
    PipelineToSRGB*                 _pipelineToSRGB                 = nullptr;
    PipelineToSRGB*                 _pipelineToExtendedSRGB         = nullptr;
    PipelineMix*                    _pipelineMix                    = nullptr;
    Bloom*                          _pipelineBloom                  = nullptr;
    DepthOfField*                   _pipelineDepthOfField           = nullptr;
    Glare*                          _pipelineGlare                  = nullptr;
    PipelineLensComposite*          _pipelineLensComposite          = nullptr;
    PipelineColorGrading*           _pipelineColorGrading           = nullptr;
    PipelineDepthFog*               _pipelineDepthFog               = nullptr;
    PipelineMaskOverlay*            _pipelineMaskOverlay            = nullptr;
    PipelineMaskOverlay*            _pipelineMaskOverlayHDR         = nullptr;
    BrushMasks*                     _brushMasks                     = nullptr;
    Retouch*                        _retouch                        = nullptr;
    SMAA*                           _pipelineSMAA                   = nullptr;
    Cutout*                         _cutout                         = nullptr;

    // Original image and its depth, owned by the document (no depth: nullptr)
    GPU::Image* _inputImage     = nullptr;
    GPU::Image* _inputZbuffer   = nullptr;

    // Ping pong images for processed image. The extra one is used by the bloom
    // effect, then replaces the one which holds the scene.
    std::array<GPU::Image*, 3> _imageProcessed = { nullptr };

    // Output of the first passes, kept between two renders: one of the images
    // above, or the original or retouched image without any effect.
    struct Scene
    {
        GPU::Image* image = nullptr;
        DescriptorSetCombinedImageSampler* descriptor = nullptr;
    };

    Scene _scene;
    bool _sceneOutdated = true;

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
    ToneMappingParams _toneMappingParams = { TONE_MAPPING_NONE, 1.0f };
    GPU::Buffer* _toneMappingParamsBuffer = nullptr;
    ToneMappingParams* _mappedToneMappingParams = nullptr;

    // Antialiasing resources
    SMAAResources* _smaaResources = nullptr;
    bool _antialiasing = false;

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

    // Local masks blurred with the image by the depth of field, rendered
    // apart from the scene.
    DepthOfFieldMasksParams _depthOfFieldMasksParams = {};
    GPU::Buffer* _depthOfFieldMasksParamsBuffer = nullptr;
    DepthOfFieldMasksParams* _mappedDepthOfFieldMasksParams = nullptr;
    bool _depthOfFieldMasksOutdated = true;

    // The blurred masks are a preview, with fewer samples.
    bool _depthOfFieldMasksPreview = false;

    // Lens resources. The spikes and the halation are kept between two renders,
    // as the luminance layers.
    LensParams _lensParams = {};
    GPU::Buffer* _lensParamsBuffer = nullptr;
    LensParams* _mappedLensParams = nullptr;
    GlareResources* _glareResources = nullptr;
    float _diffractionLength = 0.0f;
    bool _spikesOutdated = true;
    bool _halationOutdated = true;

    // Color grading parameters
    ColorGradingParams _colorGradingParams = {};
    GPU::Buffer* _colorGradingParamsBuffer = nullptr;
    ColorGradingParams* _mappedColorGradingParams = nullptr;

    // Finishing parameters
    FinishingParams _finishingParams = {};
    GPU::Buffer* _finishingParamsBuffer = nullptr;
    FinishingParams* _mappedFinishingParams = nullptr;

    // Blur requested through setDepthOfFieldBlur(), in [0, 1].
    float _depthOfFieldBlur = 0.0f;

    // Aperture rotation requested through setApertureRotation(), in degrees.
    float _apertureRotation = 0.0f;

    // Quality requested through setDepthOfFieldHighQuality().
    bool _depthOfFieldHighQuality = false;

    // Quality of the next render: the fast one during a preview.
    bool _depthOfFieldRenderHighQuality = false;
    bool _preview = false;

    // The images of the depth of field do not have its resolution yet.
    bool _depthOfFieldResizeNeeded = false;

    // Fog resources
    DepthFogParams _depthFogParams = {};
    GPU::Buffer* _depthFogParamsBuffer = nullptr;
    DepthFogParams* _mappedDepthFogParams = nullptr;

    // Local masks resources
    LocalMasksParams _localMasksParams = {};
    GPU::Buffer* _localMasksParamsBuffer = nullptr;
    LocalMasksParams* _mappedLocalMasksParams = nullptr;

    // True when a mask uses the luminance layers.
    bool _localMasksUseLayers = false;

    // True when a mask is shown over the LDR and HDR display targets.
    bool _maskOverlayEnabled = false;

    // Depths and size of the document
    DepthRange _depthRange;
    uint32_t _width = 0;
    uint32_t _height = 0;

    std::atomic<bool> _needsRender = true;

    const VkShaderStageFlags IMAGE_PROCESSED_STAGE_FLAGS =
        Retouch::           stageFlagsForParam(Retouch::            SCRATCH)        |
        SMAA::              stageFlagsForParam(SMAA::               INPUT_IMAGE)    |
        SMAA::              stageFlagsForParam(SMAA::               INPUT_DEPTH)    |
        PipelineDepthFog::  stageFlagsForParam(PipelineDepthFog::   INPUT_RENDER)   |
        PipelineDepthFog::  stageFlagsForParam(PipelineDepthFog::   INPUT_ZBUFFER)  |
        DepthOfField::      stageFlagsForParam(DepthOfField::       INPUT_IMAGE)    |
        DepthOfField::      stageFlagsForParam(DepthOfField::       INPUT_ZBUFFER)  |
        Glare::             stageFlagsForParam(Glare::              INPUT_IMAGE)    |
        PipelineLensComposite::stageFlagsForParam(PipelineLensComposite::INPUT_IMAGE) |
        PipelineColorGrading::stageFlagsForParam(PipelineColorGrading::INPUT_RENDER) |
        Bloom::             stageFlagsForParam(Bloom::              INPUT_IMAGE)    |
        PipelineMix::       stageFlagsForParam(PipelineMix::        INPUT_A)        |
        PipelineMix::       stageFlagsForParam(PipelineMix::        INPUT_B)        |
        PipelineLuminanceLayers::    stageFlagsForParam(PipelineLuminanceLayers::    INPUT_RENDER) |
        PipelineStandardAdjustments::stageFlagsForParam(PipelineStandardAdjustments::INPUT_RENDER) |
        PipelineStandardAdjustments::stageFlagsForParam(PipelineStandardAdjustments::INPUT_LAYERS) |
        PipelineStandardAdjustments::stageFlagsForParam(PipelineStandardAdjustments::LOCAL_MASKS_ZBUFFER) |
        PipelineStandardAdjustments::stageFlagsForParam(PipelineStandardAdjustments::LOCAL_MASKS_BRUSH) |
        PipelineMaskOverlay::stageFlagsForParam(PipelineMaskOverlay::LOCAL_MASKS_ZBUFFER) |
        PipelineMaskOverlay::stageFlagsForParam(PipelineMaskOverlay::LOCAL_MASKS_BRUSH) |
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

    const VkShaderStageFlags LENS_PARAMS_STAGE_FLAGS =
        Glare::stageFlagsForParam(Glare::LENS_PARAMS) |
        PipelineLensComposite::stageFlagsForParam(PipelineLensComposite::LENS_PARAMS);

    const VkShaderStageFlags COLOR_GRADING_PARAMS_STAGE_FLAGS =
        PipelineColorGrading::stageFlagsForParam(PipelineColorGrading::COLOR_GRADING_PARAMS);

    const VkShaderStageFlags FINISHING_PARAMS_STAGE_FLAGS =
        PipelineToHDR:: stageFlagsForParam(PipelineToHDR:: FINISHING_PARAMS) |
        PipelineToSRGB::stageFlagsForParam(PipelineToSRGB::FINISHING_PARAMS);

    const VkShaderStageFlags DEPTH_FOG_PARAMS_STAGE_FLAGS =
        PipelineDepthFog::stageFlagsForParam(PipelineDepthFog::DEPTH_FOG_PARAMS);

    const VkShaderStageFlags DEPTH_OF_FIELD_MASKS_PARAMS_STAGE_FLAGS =
        DepthOfField::stageFlagsForParam(DepthOfField::MASKS_PARAMS);

    const VkShaderStageFlags LOCAL_MASKS_PARAMS_STAGE_FLAGS =
        PipelineStandardAdjustments::stageFlagsForParam(PipelineStandardAdjustments::LOCAL_MASKS_PARAMS) |
        PipelineMaskOverlay::stageFlagsForParam(PipelineMaskOverlay::LOCAL_MASKS_PARAMS);
};