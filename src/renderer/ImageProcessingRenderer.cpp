#include "ImageProcessingRenderer.h"

#include <vkutils/util.h>

#include <algorithm>
#include <cfloat>
#include <cmath>


namespace {

constexpr double PI = 3.14159265358979323846;

// Area of the aperture relative to the disc of the same radius, to keep the
// energy of the scattered highlights. Integrated numerically over one blade:
// the polygon has no simple closed form once the blades are curved (see
// aperture_radius() in dof_common.glsl).
float apertureAreaRatio(float bladeCount, float bladeCurvature)
{
    if (bladeCount < 3.0f) {
        return 1.0f;
    }

    constexpr int N_STEPS = 64;

    const double sector = 2.0 * PI / bladeCount;

    double area = 0.0;

    for (int i = 0; i < N_STEPS; i++) {
        const double a = ((i + 0.5) / N_STEPS - 0.5) * sector;
        const double polygon = std::cos(0.5 * sector) / std::cos(a);
        const double radius = polygon + (1.0 - polygon) * bladeCurvature;

        area += 0.5 * radius * radius * sector / N_STEPS;
    }

    return (float)(area * bladeCount / PI);
}

} // namespace


ImageProcessingRenderer::ImageProcessingRenderer(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    VkFormat formatHDR
)
    : _device(device)
    , _pipelineCache(pipelineCache)
{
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
    std::vector<std::vector<VkDescriptorSetLayoutBinding>> descriptorSetLayoutBindings = {
        DescriptorSetCombinedImageSampler::layoutBindings(IMAGE_PROCESSED_STAGE_FLAGS), // Input image
        DescriptorSetCombinedImageSampler::layoutBindings(IMAGE_PROCESSED_STAGE_FLAGS), // Input zbuffer
        DescriptorSetCombinedImageSampler::layoutBindings(IMAGE_PROCESSED_STAGE_FLAGS), // Ping image
        DescriptorSetCombinedImageSampler::layoutBindings(IMAGE_PROCESSED_STAGE_FLAGS), // Pong image
        DescriptorSetCombinedImageSampler::layoutBindings(IMAGE_PROCESSED_STAGE_FLAGS), // Extra image for bloom effect
        DescriptorSetCombinedImageSampler::layoutBindings(IMAGE_PROCESSED_STAGE_FLAGS), // Luminance layers
        DescriptorSetUniformBuffer::layoutBindings(STANDARD_ADJUSTMENTS_PARAMS_STAGE_FLAGS),
        DescriptorSetUniformBuffer::layoutBindings(TONE_MAPPING_PARAMS_STAGE_FLAGS),
        DescriptorSetUniformBuffer::layoutBindings(MIX_PARAMS_STAGE_FLAGS),
        DescriptorSetUniformBuffer::layoutBindings(DEPTH_OF_FIELD_PARAMS_STAGE_FLAGS),
        DescriptorSetUniformBuffer::layoutBindings(LENS_PARAMS_STAGE_FLAGS),
        DescriptorSetUniformBuffer::layoutBindings(COLOR_GRADING_PARAMS_STAGE_FLAGS),
        DescriptorSetUniformBuffer::layoutBindings(FINISHING_PARAMS_STAGE_FLAGS)
    };

    std::vector<std::vector<VkDescriptorSetLayoutBinding>> bloomBindings = BloomResources::layoutBindings(BLOOM_MAX_STEPS);

    descriptorSetLayoutBindings.insert(
        descriptorSetLayoutBindings.end(),
        bloomBindings.begin(),
        bloomBindings.end()
    );

    std::vector<std::vector<VkDescriptorSetLayoutBinding>> depthOfFieldBindings = DepthOfFieldResources::layoutBindings();

    descriptorSetLayoutBindings.insert(
        descriptorSetLayoutBindings.end(),
        depthOfFieldBindings.begin(),
        depthOfFieldBindings.end()
    );

    std::vector<std::vector<VkDescriptorSetLayoutBinding>> glareBindings = GlareResources::layoutBindings();

    descriptorSetLayoutBindings.insert(
        descriptorSetLayoutBindings.end(),
        glareBindings.begin(),
        glareBindings.end()
    );

    _descriptorPool = new GPU::DescriptorPool(device, descriptorSetLayoutBindings);

    // Create descriptor sets
    _imageInputDescriptor   = new DescriptorSetCombinedImageSampler(device, *_descriptorPool, IMAGE_PROCESSED_STAGE_FLAGS);
    _imageZbufferDescriptor = new DescriptorSetCombinedImageSampler(device, *_descriptorPool, IMAGE_PROCESSED_STAGE_FLAGS);

    for (size_t i = 0; i < _imageProcessed.size(); ++i) {
        _imageProcessedDescriptor[i] = new DescriptorSetCombinedImageSampler(device, *_descriptorPool, IMAGE_PROCESSED_STAGE_FLAGS);
    }

    _luminanceLayersDescriptor              = new DescriptorSetCombinedImageSampler(device, *_descriptorPool, IMAGE_PROCESSED_STAGE_FLAGS);
    _standardAdjustmentsParamsDescriptor    = new DescriptorSetUniformBuffer(device, *_descriptorPool, STANDARD_ADJUSTMENTS_PARAMS_STAGE_FLAGS);
    _toneMappingParamsDescriptor            = new DescriptorSetUniformBuffer(device, *_descriptorPool, TONE_MAPPING_PARAMS_STAGE_FLAGS);
    _mixParamsDescriptor                    = new DescriptorSetUniformBuffer(device, *_descriptorPool, MIX_PARAMS_STAGE_FLAGS);
    _depthOfFieldParamsDescriptor           = new DescriptorSetUniformBuffer(device, *_descriptorPool, DEPTH_OF_FIELD_PARAMS_STAGE_FLAGS);

    _lensParamsDescriptor                   = new DescriptorSetUniformBuffer(device, *_descriptorPool, LENS_PARAMS_STAGE_FLAGS);
    _colorGradingParamsDescriptor           = new DescriptorSetUniformBuffer(device, *_descriptorPool, COLOR_GRADING_PARAMS_STAGE_FLAGS);
    _finishingParamsDescriptor              = new DescriptorSetUniformBuffer(device, *_descriptorPool, FINISHING_PARAMS_STAGE_FLAGS);

    // Create pipelines
    {
        std::array<VkShaderStageFlags, PipelineMix::N_PARAMS> mixStageFlags;
        mixStageFlags[PipelineMix::INPUT_A] = IMAGE_PROCESSED_STAGE_FLAGS;
        mixStageFlags[PipelineMix::INPUT_B] = IMAGE_PROCESSED_STAGE_FLAGS;
        mixStageFlags[PipelineMix::MIX_PARAMS] = MIX_PARAMS_STAGE_FLAGS;

        _pipelineMix = new PipelineMix(device, pipelineCache, COMPOSITING_FORMAT, mixStageFlags);
    }

    {
        std::array<VkShaderStageFlags, PipelineLuminanceLayers::N_PARAMS> luminanceLayersStageFlags;
        luminanceLayersStageFlags[PipelineLuminanceLayers::INPUT_RENDER] = IMAGE_PROCESSED_STAGE_FLAGS;

        _pipelineLuminanceLayers = new PipelineLuminanceLayers(device, pipelineCache, LUMINANCE_LAYERS_FORMAT, luminanceLayersStageFlags);
    }

    {
        std::array<VkShaderStageFlags, PipelineStandardAdjustments::N_PARAMS> standardAdjustmentsStageFlags;
        standardAdjustmentsStageFlags[PipelineStandardAdjustments::INPUT_RENDER] = IMAGE_PROCESSED_STAGE_FLAGS;
        standardAdjustmentsStageFlags[PipelineStandardAdjustments::INPUT_LAYERS] = IMAGE_PROCESSED_STAGE_FLAGS;
        standardAdjustmentsStageFlags[PipelineStandardAdjustments::STANDARD_ADJUSTMENTS_PARAMS] = STANDARD_ADJUSTMENTS_PARAMS_STAGE_FLAGS;

        _pipelineStandardAdjustments = new PipelineStandardAdjustments(device, pipelineCache, COMPOSITING_FORMAT, standardAdjustmentsStageFlags);
    }

    {
        std::array<VkShaderStageFlags, PipelineToHDR::N_PARAMS> toHDRStageFlags;
        toHDRStageFlags[PipelineToHDR::INPUT_RENDER] = IMAGE_PROCESSED_STAGE_FLAGS;
        toHDRStageFlags[PipelineToHDR::FINISHING_PARAMS] = FINISHING_PARAMS_STAGE_FLAGS;

        _pipelineToHDR = new PipelineToHDR(device, pipelineCache, formatHDR, toHDRStageFlags);
    }

    {
        std::array<VkShaderStageFlags, PipelineToSRGB::N_PARAMS> toSRGBStageFlags;
        toSRGBStageFlags[PipelineToSRGB::INPUT_RENDER] = IMAGE_PROCESSED_STAGE_FLAGS;
        toSRGBStageFlags[PipelineToSRGB::TONE_MAPPING_PARAMS] = TONE_MAPPING_PARAMS_STAGE_FLAGS;
        toSRGBStageFlags[PipelineToSRGB::FINISHING_PARAMS] = FINISHING_PARAMS_STAGE_FLAGS;

        _pipelineToSRGB = new PipelineToSRGB(device, pipelineCache, LDR_FORMAT, toSRGBStageFlags);
    }

    {
        std::array<VkShaderStageFlags, Bloom::N_PARAMS> bloomStageFlags;
        bloomStageFlags[Bloom::INPUT_IMAGE] = IMAGE_PROCESSED_STAGE_FLAGS;

        _pipelineBloom = new Bloom(device, pipelineCache, COMPOSITING_FORMAT, bloomStageFlags, BLOOM_MAX_STEPS);
    }

    {
        std::array<VkShaderStageFlags, DepthOfField::N_PARAMS> depthOfFieldStageFlags;
        depthOfFieldStageFlags[DepthOfField::INPUT_IMAGE] = IMAGE_PROCESSED_STAGE_FLAGS;
        depthOfFieldStageFlags[DepthOfField::INPUT_ZBUFFER] = IMAGE_PROCESSED_STAGE_FLAGS;
        depthOfFieldStageFlags[DepthOfField::DOF_PARAMS] = DEPTH_OF_FIELD_PARAMS_STAGE_FLAGS;

        _pipelineDepthOfField = new DepthOfField(device, pipelineCache, COMPOSITING_FORMAT, depthOfFieldStageFlags);
    }

    {
        std::array<VkShaderStageFlags, Glare::N_PARAMS> glareStageFlags;
        glareStageFlags[Glare::INPUT_IMAGE] = IMAGE_PROCESSED_STAGE_FLAGS;
        glareStageFlags[Glare::LENS_PARAMS] = LENS_PARAMS_STAGE_FLAGS;

        _pipelineGlare = new Glare(device, pipelineCache, COMPOSITING_FORMAT, glareStageFlags);
    }

    {
        std::array<VkShaderStageFlags, PipelineLensComposite::N_PARAMS> lensCompositeStageFlags;
        lensCompositeStageFlags[PipelineLensComposite::INPUT_IMAGE] = IMAGE_PROCESSED_STAGE_FLAGS;
        lensCompositeStageFlags[PipelineLensComposite::INPUT_SPIKES] = Glare::internalStageFlags();
        lensCompositeStageFlags[PipelineLensComposite::INPUT_HALATION] = Glare::internalStageFlags();
        lensCompositeStageFlags[PipelineLensComposite::LENS_PARAMS] = LENS_PARAMS_STAGE_FLAGS;

        _pipelineLensComposite = new PipelineLensComposite(device, pipelineCache, COMPOSITING_FORMAT, lensCompositeStageFlags);
    }

    {
        std::array<VkShaderStageFlags, PipelineColorGrading::N_PARAMS> colorGradingStageFlags;
        colorGradingStageFlags[PipelineColorGrading::INPUT_RENDER] = IMAGE_PROCESSED_STAGE_FLAGS;
        colorGradingStageFlags[PipelineColorGrading::COLOR_GRADING_PARAMS] = COLOR_GRADING_PARAMS_STAGE_FLAGS;

        _pipelineColorGrading = new PipelineColorGrading(device, pipelineCache, COMPOSITING_FORMAT, colorGradingStageFlags);
    }

    // Create standard adjustments parameters buffer
    _standardAdjustmentsParamsBuffer = new GPU::Buffer(
        device,
        sizeof(StandardAdjustmentsParams),
        _standardAdjustmentsParamsDescriptor->bufferUsage(),
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    _standardAdjustmentsParamsDescriptor->update(*_standardAdjustmentsParamsBuffer);

    _standardAdjustmentsParamsBuffer->bind();
    _mappedStandardAdjustmentsParams = (StandardAdjustmentsParams*)(_standardAdjustmentsParamsBuffer->mappedMemory());

    // Create tone mapping parameters buffer
    _toneMappingParamsBuffer = new GPU::Buffer(
        device,
        sizeof(ToneMappingParams),
        _toneMappingParamsDescriptor->bufferUsage(),
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    _toneMappingParamsDescriptor->update(*_toneMappingParamsBuffer);

    _toneMappingParamsBuffer->bind();
    _mappedToneMappingParams = (ToneMappingParams*)(_toneMappingParamsBuffer->mappedMemory());

    // Create bloom resources
    _bloomResources = new BloomResources(device, *_descriptorPool, COMPOSITING_FORMAT, BLOOM_MAX_STEPS);

    // Create mix parameters buffer
    _mixParamsBuffer = new GPU::Buffer(
        device,
        sizeof(MixParams),
        _mixParamsDescriptor->bufferUsage(),
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    _mixParamsDescriptor->update(*_mixParamsBuffer);

    _mixParamsBuffer->bind();
    _mappedMixParams = (MixParams*)(_mixParamsBuffer->mappedMemory());

    // Create depth of field parameters buffer
    _depthOfFieldParamsBuffer = new GPU::Buffer(
        device,
        sizeof(DepthOfFieldParams),
        _depthOfFieldParamsDescriptor->bufferUsage(),
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    _depthOfFieldParamsDescriptor->update(*_depthOfFieldParamsBuffer);

    _depthOfFieldParamsBuffer->bind();
    _mappedDepthOfFieldParams = (DepthOfFieldParams*)(_depthOfFieldParamsBuffer->mappedMemory());

    // Create lens parameters buffer
    _lensParamsBuffer = new GPU::Buffer(
        device,
        sizeof(LensParams),
        _lensParamsDescriptor->bufferUsage(),
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    _lensParamsDescriptor->update(*_lensParamsBuffer);

    _lensParamsBuffer->bind();
    _mappedLensParams = (LensParams*)(_lensParamsBuffer->mappedMemory());

    // Create color grading parameters buffer
    _colorGradingParamsBuffer = new GPU::Buffer(
        device,
        sizeof(ColorGradingParams),
        _colorGradingParamsDescriptor->bufferUsage(),
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    _colorGradingParamsDescriptor->update(*_colorGradingParamsBuffer);

    _colorGradingParamsBuffer->bind();
    _mappedColorGradingParams = (ColorGradingParams*)(_colorGradingParamsBuffer->mappedMemory());

    // Create finishing parameters buffer
    _finishingParamsBuffer = new GPU::Buffer(
        device,
        sizeof(FinishingParams),
        _finishingParamsDescriptor->bufferUsage(),
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    _finishingParamsDescriptor->update(*_finishingParamsBuffer);

    _finishingParamsBuffer->bind();
    _mappedFinishingParams = (FinishingParams*)(_finishingParamsBuffer->mappedMemory());

    // Create glare resources
    _glareResources = new GlareResources(device, *_descriptorPool, COMPOSITING_FORMAT);

    // Create depth of field resources
    _depthOfFieldResources = new DepthOfFieldResources(device, *_descriptorPool, COMPOSITING_FORMAT);

    _depthOfFieldParams.focusDepth = 1.0f;
    _depthOfFieldParams.blurRadius = 0.0f;
    _depthOfFieldParams.focusRange = 0.0f;
    _depthOfFieldParams.maxRadius  = 0.0f;
    _depthOfFieldParams.downscale  = 2.0f;
    _depthOfFieldParams.tileSize   = 1.0f;
    _depthOfFieldParams.bladeCount = 0.0f;
    _depthOfFieldParams.bladeRotation = 0.0f;
    _depthOfFieldParams.bladeCurvature = 0.0f;
    _depthOfFieldParams.apertureAreaRatio = 1.0f;
    _depthOfFieldParams.layered = 0.0f;

    setDefaultParameters();
}


ImageProcessingRenderer::~ImageProcessingRenderer()
{
    destroyImages();

    delete _luminanceLayersDescriptor;
    delete _standardAdjustmentsParamsDescriptor;
    delete _toneMappingParamsDescriptor;
    delete _mixParamsDescriptor;
    delete _depthOfFieldParamsDescriptor;
    delete _lensParamsDescriptor;
    delete _colorGradingParamsDescriptor;
    delete _finishingParamsDescriptor;

    for (size_t i = 0; i < _imageProcessed.size(); ++i) {
        delete _imageProcessedDescriptor[i];
    }
    
    delete _imageInputDescriptor;
    delete _imageZbufferDescriptor;
    delete _descriptorPool;

    vkDestroySampler(_device.device(), _samplerProcessed, nullptr);

    delete _pipelineLuminanceLayers;
    delete _pipelineStandardAdjustments;
    delete _pipelineToHDR;
    delete _pipelineToSRGB;
    delete _pipelineMix;

    delete _pipelineBloom;
    delete _pipelineDepthOfField;
    delete _pipelineGlare;
    delete _pipelineLensComposite;
    delete _pipelineColorGrading;

    delete _standardAdjustmentsParamsBuffer;
    delete _toneMappingParamsBuffer;
    delete _mixParamsBuffer;
    delete _depthOfFieldParamsBuffer;
    delete _lensParamsBuffer;
    delete _colorGradingParamsBuffer;
    delete _finishingParamsBuffer;

    delete _bloomResources;
    delete _depthOfFieldResources;
    delete _glareResources;
}


void ImageProcessingRenderer::setDocument(Document& document)
{
    destroyImages();
    createImages(document.width(), document.height());

    // The images of the document are read directly.
    _inputImage = &document.imageRGB();
    _imageInputDescriptor->update(_samplerProcessed, *_inputImage);

    _inputZbuffer = nullptr;

    if (document.hasZBuffer()) {
        _inputZbuffer = &document.imageZ();
        _imageZbufferDescriptor->update(_samplerProcessed, *_inputZbuffer);
    }

    _pipelineLuminanceLayers    ->resize(document.width(), document.height());
    _pipelineStandardAdjustments->resize(document.width(), document.height());
    _pipelineToHDR              ->resize(document.width(), document.height());
    _pipelineToSRGB             ->resize(document.width(), document.height());
    _pipelineMix                ->resize(document.width(), document.height());

    _pipelineBloom              ->resize(document.width(), document.height());
    _bloomResources             ->resize(document.width(), document.height());

    _pipelineDepthOfField       ->resize(document.width(), document.height());
    _depthOfFieldResources      ->resize(document.width(), document.height());

    _pipelineGlare              ->resize(document.width(), document.height());
    _glareResources             ->resize(document.width(), document.height());
    _pipelineLensComposite      ->resize(document.width(), document.height());
    _pipelineColorGrading       ->resize(document.width(), document.height());

    _lensParams.glareDownscale = (int)Glare::downscale(document.width(), document.height());

    _depthOfFieldParams.maxRadius = DepthOfField::maxRadius(document.width(), document.height());
    _depthOfFieldParams.downscale = (float)DepthOfField::downscale(document.width(), document.height());
    _depthOfFieldParams.tileSize  = (float)DepthOfField::tileSize(document.width(), document.height());

    setDefaultParameters();
}


void ImageProcessingRenderer::setTemperature(float temperature)
{
    _standardAdjustmentsParams.temperature = temperature;
    uploadStandardAdjustmentsParams();
}


void ImageProcessingRenderer::setTint(float tint)
{
    _standardAdjustmentsParams.tint = tint;
    uploadStandardAdjustmentsParams();
}


void ImageProcessingRenderer::setExposure(float exposure)
{
    _standardAdjustmentsParams.exposure = exposure;
    uploadStandardAdjustmentsParams();
}


void ImageProcessingRenderer::setContrast(float contrast)
{
    _standardAdjustmentsParams.contrast = contrast;
    uploadStandardAdjustmentsParams();
}


void ImageProcessingRenderer::setHighlights(float highlights)
{
    _standardAdjustmentsParams.highlights = highlights;
    uploadStandardAdjustmentsParams();
}


void ImageProcessingRenderer::setShadows(float shadows)
{
    _standardAdjustmentsParams.shadows = shadows;
    uploadStandardAdjustmentsParams();
}


void ImageProcessingRenderer::setWhites(float whites)
{
    _standardAdjustmentsParams.whites = whites;
    uploadStandardAdjustmentsParams();
}


void ImageProcessingRenderer::setBlacks(float blacks)
{
    _standardAdjustmentsParams.blacks = blacks;
    uploadStandardAdjustmentsParams();
}


void ImageProcessingRenderer::setTexture(float texture)
{
    _standardAdjustmentsParams.texture = texture;
    uploadStandardAdjustmentsParams();
}


void ImageProcessingRenderer::setClarity(float clarity)
{
    _standardAdjustmentsParams.clarity = clarity;
    uploadStandardAdjustmentsParams();
}


void ImageProcessingRenderer::setVibrance(float vibrance)
{
    _standardAdjustmentsParams.vibrance = vibrance;
    uploadStandardAdjustmentsParams();
}


void ImageProcessingRenderer::setSaturation(float saturation)
{
    _standardAdjustmentsParams.saturation = saturation;
    uploadStandardAdjustmentsParams();
}


void ImageProcessingRenderer::setGamma(float gamma)
{
    _standardAdjustmentsParams.gamma = gamma;
    uploadStandardAdjustmentsParams();
}


void ImageProcessingRenderer::setToneMapping(ToneMapping toneMapping)
{
    _toneMappingParams.toneMapping = (int)toneMapping;
    uploadToneMappingParams();
}


void ImageProcessingRenderer::setToneCurves(const std::array<ToneCurve, 4>& curves)
{
    const std::vector<float> all    = curves[0].sample(TONE_CURVE_SIZE);
    const std::vector<float> red    = curves[1].sample(TONE_CURVE_SIZE);
    const std::vector<float> green  = curves[2].sample(TONE_CURVE_SIZE);
    const std::vector<float> blue   = curves[3].sample(TONE_CURVE_SIZE);

    for (size_t i = 0; i < TONE_CURVE_SIZE; ++i) {
        _finishingParams.toneCurves[i] = vec4(red[i], green[i], blue[i], all[i]);
    }

    _finishingParams.toneCurvesEnabled = std::any_of(
        curves.begin(), curves.end(),
        [](const ToneCurve& curve) { return !curve.isIdentity(); }
    );

    uploadFinishingParams();
}


void ImageProcessingRenderer::setColorMixer(
    const ColorMixerValues& hue,
    const ColorMixerValues& saturation,
    const ColorMixerValues& luminance)
{
    _colorGradingParams.colorMixerEnabled = 0;

    for (size_t i = 0; i < COLOR_MIXER_COLORS; ++i) {
        _colorGradingParams.colorMixer[i] = vec4(hue[i], saturation[i], luminance[i], 0.0f);

        if (hue[i] != 0.0f || saturation[i] != 0.0f || luminance[i] != 0.0f) {
            _colorGradingParams.colorMixerEnabled = 1;
        }
    }

    uploadColorGradingParams();
}


void ImageProcessingRenderer::setHalation(float halation)
{
    _lensParams.halation = halation;
    uploadLensParams();
}


void ImageProcessingRenderer::setDiffractionSpikes(float strength, float length)
{
    _spikesOutdated |= length != _diffractionLength;

    _lensParams.spikes = strength;
    _diffractionLength = length;
    uploadLensParams();
}


void ImageProcessingRenderer::setGlareThreshold(float threshold)
{
    if (threshold != _lensParams.glareThreshold) {
        _spikesOutdated = true;
        _halationOutdated = true;
    }

    _lensParams.glareThreshold = threshold;
    uploadLensParams();
}


void ImageProcessingRenderer::setChromaticAberration(float chromaticAberration)
{
    _lensParams.chromaticAberration = chromaticAberration;
    uploadLensParams();
}


void ImageProcessingRenderer::setVignette(float amount, float midpoint, float feather, float roundness)
{
    _colorGradingParams.vignetteAmount    = amount;
    _colorGradingParams.vignetteMidpoint  = midpoint;
    _colorGradingParams.vignetteFeather   = feather;
    _colorGradingParams.vignetteRoundness = roundness;
    uploadColorGradingParams();
}


void ImageProcessingRenderer::setVignetteFrame(const vec2& center, const vec2& halfSize, float cosAngle, float sinAngle)
{
    // Called for each frame: only render again when the vignette changes.
    const bool changed =
        center.x   != _colorGradingParams.frameCenterX   || center.y   != _colorGradingParams.frameCenterY    ||
        halfSize.x != _colorGradingParams.frameHalfWidth || halfSize.y != _colorGradingParams.frameHalfHeight ||
        cosAngle   != _colorGradingParams.frameCos       || sinAngle   != _colorGradingParams.frameSin;

    if (!changed) {
        return;
    }

    _colorGradingParams.frameCenterX    = center.x;
    _colorGradingParams.frameCenterY    = center.y;
    _colorGradingParams.frameHalfWidth  = halfSize.x;
    _colorGradingParams.frameHalfHeight = halfSize.y;
    _colorGradingParams.frameCos        = cosAngle;
    _colorGradingParams.frameSin        = sinAngle;

    const bool needsRender = _needsRender || _colorGradingParams.vignetteAmount != 0.0f;

    uploadColorGradingParams();
    _needsRender = needsRender;
}


void ImageProcessingRenderer::setGrain(float amount, float size, float roughness)
{
    _finishingParams.grainAmount    = amount;
    _finishingParams.grainSize      = size;
    _finishingParams.grainRoughness = roughness;
    uploadFinishingParams();
}


void ImageProcessingRenderer::setBloomMix(float mix)
{
    _mixParams.mixFactor = mix;
    uploadMixParams();
}


void ImageProcessingRenderer::setFocusDepth(float focusDepth)
{
    // The circle of confusion is relative to the focus depth: keep it
    // positive (0 is the sky, at infinity).
    _depthOfFieldParams.focusDepth = std::max(focusDepth, FLT_MIN);
    uploadDepthOfFieldParams();
}


void ImageProcessingRenderer::setDepthOfFieldBlur(float blur)
{
    _depthOfFieldBlur = std::clamp(blur, 0.0f, 1.0f);
    _depthOfFieldParams.blurRadius = _depthOfFieldBlur * _depthOfFieldParams.maxRadius;
    uploadDepthOfFieldParams();
}


void ImageProcessingRenderer::setDepthOfFieldRange(float focusRange)
{
    _depthOfFieldParams.focusRange = std::clamp(focusRange, 0.0f, 0.99f);
    uploadDepthOfFieldParams();
}


void ImageProcessingRenderer::setApertureBladeCount(int bladeCount)
{
    _depthOfFieldParams.bladeCount = (bladeCount >= 3) ? (float)bladeCount : 0.0f;
    _depthOfFieldParams.apertureAreaRatio = apertureAreaRatio(_depthOfFieldParams.bladeCount, _depthOfFieldParams.bladeCurvature);
    uploadDepthOfFieldParams();
}


void ImageProcessingRenderer::setApertureRotation(float degrees)
{
    _apertureRotation = degrees;
    _depthOfFieldParams.bladeRotation = degrees * (float)PI / 180.0f;
    uploadDepthOfFieldParams();
}


void ImageProcessingRenderer::setApertureBladeCurvature(float curvature)
{
    _depthOfFieldParams.bladeCurvature = std::clamp(curvature, 0.0f, 1.0f);
    _depthOfFieldParams.apertureAreaRatio = apertureAreaRatio(_depthOfFieldParams.bladeCount, _depthOfFieldParams.bladeCurvature);
    uploadDepthOfFieldParams();
}


void ImageProcessingRenderer::setDepthOfFieldLayered(bool layered)
{
    _depthOfFieldParams.layered = layered ? 1.0f : 0.0f;
    uploadDepthOfFieldParams();
}


bool ImageProcessingRenderer::depthOfFieldEnabled() const
{
    return _inputZbuffer != nullptr && _depthOfFieldParams.blurRadius > 0.0f;
}


bool ImageProcessingRenderer::spikesEnabled() const
{
    return _lensParams.spikes > 0.0f && _depthOfFieldParams.bladeCount >= 3.0f && _depthOfFieldParams.bladeCurvature < 1.0f;
}


bool ImageProcessingRenderer::halationEnabled() const
{
    return _lensParams.halation > 0.0f;
}


bool ImageProcessingRenderer::lensEnabled() const
{
    return spikesEnabled() || halationEnabled() || _lensParams.chromaticAberration > 0.0f;
}


bool ImageProcessingRenderer::colorGradingEnabled() const
{
    return _colorGradingParams.colorMixerEnabled != 0 || _colorGradingParams.vignetteAmount != 0.0f;
}


bool ImageProcessingRenderer::bloomEnabled() const
{
    return _mixParams.mixFactor > 0.0f;
}


bool ImageProcessingRenderer::localAdjustmentsEnabled() const
{
    return _standardAdjustmentsParams.contrast   != 0.0f
        || _standardAdjustmentsParams.highlights != 0.0f
        || _standardAdjustmentsParams.shadows    != 0.0f
        || _standardAdjustmentsParams.texture    != 0.0f
        || _standardAdjustmentsParams.clarity    != 0.0f;
}


void ImageProcessingRenderer::uploadStandardAdjustmentsParams()
{
    std::memcpy(_mappedStandardAdjustmentsParams, &_standardAdjustmentsParams, sizeof(StandardAdjustmentsParams));
    _needsRender = true;
}


void ImageProcessingRenderer::uploadToneMappingParams()
{
    std::memcpy(_mappedToneMappingParams, &_toneMappingParams, sizeof(ToneMappingParams));
    _needsRender = true;
}


void ImageProcessingRenderer::uploadMixParams()
{
    std::memcpy(_mappedMixParams, &_mixParams, sizeof(MixParams));
    _luminanceLayersOutdated = true;
    _needsRender = true;
}


void ImageProcessingRenderer::uploadDepthOfFieldParams()
{
    std::memcpy(_mappedDepthOfFieldParams, &_depthOfFieldParams, sizeof(DepthOfFieldParams));
    _luminanceLayersOutdated = true;
    _spikesOutdated = true;
    _halationOutdated = true;
    _needsRender = true;

    // The spikes depend on the shape of the aperture
    uploadLensParams();
}


void ImageProcessingRenderer::uploadLensParams()
{
    LensParams params = _lensParams;
    params.spikes = spikesEnabled() ? _lensParams.spikes : 0.0f;

    std::memcpy(_mappedLensParams, &params, sizeof(LensParams));
    _luminanceLayersOutdated = true;
    _needsRender = true;
}


void ImageProcessingRenderer::uploadColorGradingParams()
{
    std::memcpy(_mappedColorGradingParams, &_colorGradingParams, sizeof(ColorGradingParams));
    _needsRender = true;
}


void ImageProcessingRenderer::uploadFinishingParams()
{
    std::memcpy(_mappedFinishingParams, &_finishingParams, sizeof(FinishingParams));
    _needsRender = true;
}


void ImageProcessingRenderer::setDefaultParameters()
{
    // Set default standard adjustments parameters
    setTemperature  (0.0f);
    setTint         (0.0f);
    setExposure     (0.0f);
    setContrast     (0.0f);
    setHighlights   (0.0f);
    setShadows      (0.0f);
    setWhites       (0.0f);
    setBlacks       (0.0f);
    setTexture      (0.0f);
    setClarity      (0.0f);
    setVibrance     (0.0f);
    setSaturation   (0.0f);
    setGamma        (1.0f);

    setToneMapping  (ToneMapping::None);

    setToneCurves   ({});
    setColorMixer   ({}, {}, {});

    setBloomMix     (0.0f);

    // Set default lens and film parameters. The frame of the vignette depends
    // on the crop, it is left as is.
    setHalation             (0.0f);
    setDiffractionSpikes    (0.0f, 0.5f);
    setGlareThreshold       (0.8f);
    setChromaticAberration  (0.0f);
    setVignette             (0.0f, 0.5f, 0.5f, 0.0f);
    setGrain                (0.0f, 1.5f, 0.5f);

    // Set default depth of field parameters. The focus depth depends on the
    // document, it is left as is.
    setDepthOfFieldBlur (0.0f);
    setDepthOfFieldRange(0.0f);

    // A photo lens: 7 diaphragm blades.
    setApertureBladeCount(7);
    setApertureRotation (0.0f);
    setApertureBladeCurvature(0.0f);

    setDepthOfFieldLayered(false);
}


void ImageProcessingRenderer::cmdRender(
    VkCommandBuffer commandBuffer,
    GPU::Image& targetHDR,
    GPU::Image& targetLDR)
{
    uint32_t iPingPong = 0;

    // Reset image access
    for (size_t i = 0; i < _imageProcessed.size(); i++) {
        _imageProcessed[i]->resetImageAccess();
    }

    // Output of the last pass: the input of the next one.
    GPU::Image* src = _inputImage;
    DescriptorSetCombinedImageSampler* srcDescriptor = _imageInputDescriptor;

    // Depth of field pass. First, like the lens it simulates, on the original
    // image.
    if (depthOfFieldEnabled()) {
        GPU::Image& dst = *_imageProcessed[1 - iPingPong];

        iPingPong = 1 - iPingPong;

        for (GPU::Image* input : { _inputImage, _inputZbuffer }) {
            input->cmdBarrierTransition(
                commandBuffer,
                DepthOfField::inputStageMask(),
                DepthOfField::inputAccessMask(),
                DepthOfField::inputLayout()
            );
        }

        dst.cmdBarrierTransition(
            commandBuffer,
            DepthOfField::targetStageMask(),
            DepthOfField::targetAccessMask(),
            DepthOfField::targetLayout()
        );

        _pipelineDepthOfField->cmdRender(
            commandBuffer,
            *_imageInputDescriptor,
            *_imageZbufferDescriptor,
            *_depthOfFieldParamsDescriptor,
            *_depthOfFieldResources,
            dst.imageView()
        );

        src = _imageProcessed[iPingPong];
        srcDescriptor = _imageProcessedDescriptor[iPingPong];
    }

    // Lens pass: chromatic aberration, diffraction spikes and halation.
    if (lensEnabled()) {
        GPU::Image& dst = *_imageProcessed[1 - iPingPong];

        iPingPong = 1 - iPingPong;

        // The input of the glare and of the composite are read by the same
        // stage, with the same layout.
        src->cmdBarrierTransition(
            commandBuffer,
            Glare::inputStageMask(),
            Glare::inputAccessMask(),
            Glare::inputLayout()
        );

        const bool renderSpikes   = spikesEnabled()   && _spikesOutdated;
        const bool renderHalation = halationEnabled() && _halationOutdated;

        if (renderSpikes || renderHalation) {
            const Glare::Spikes spikes = {
                (int)_depthOfFieldParams.bladeCount,
                _depthOfFieldParams.bladeRotation,
                _depthOfFieldParams.bladeCurvature,
                _diffractionLength
            };

            _pipelineGlare->cmdRender(
                commandBuffer,
                *srcDescriptor,
                *_lensParamsDescriptor,
                *_glareResources,
                renderSpikes ? &spikes : nullptr,
                renderHalation
            );

            _spikesOutdated   &= !renderSpikes;
            _halationOutdated &= !renderHalation;
        }

        // Bound even when they are not used
        for (GPU::Image* glare : { &_glareResources->spikes(), &_glareResources->halation() }) {
            glare->cmdBarrierTransition(
                commandBuffer,
                PipelineLensComposite::inputStageMask(),
                PipelineLensComposite::inputAccessMask(),
                PipelineLensComposite::inputLayout()
            );
        }

        dst.cmdBarrierTransition(
            commandBuffer,
            PipelineLensComposite::targetStageMask(),
            PipelineLensComposite::targetAccessMask(),
            PipelineLensComposite::targetLayout()
        );

        _pipelineLensComposite->cmdRender(
            commandBuffer,
            *srcDescriptor,
            _glareResources->spikesSource(),
            _glareResources->halationSource(),
            *_lensParamsDescriptor,
            dst.imageView()
        );

        src = _imageProcessed[iPingPong];
        srcDescriptor = _imageProcessedDescriptor[iPingPong];
    }

    // Bloom pass. Skipped when it is not mixed in: it would leave the image
    // unchanged.
    if (bloomEnabled()) {
        DescriptorSetCombinedImageSampler& bloomSrcDescriptor   = *_imageProcessedDescriptor[2];

        GPU::Image& bloomSrc    = *_imageProcessed[2];

        GPU::Image& dst         = *_imageProcessed[1 - iPingPong];

        iPingPong = 1 - iPingPong;

        src->cmdBarrierTransition(
            commandBuffer,
            Bloom::inputStageMask(),
            Bloom::inputAccessMask(),
            Bloom::inputLayout()
        );

        bloomSrc.cmdBarrierTransition(
            commandBuffer,
            Bloom::targetStageMask(),
            Bloom::targetAccessMask(),
            Bloom::targetLayout()
        );

        _pipelineBloom->cmdRender(
            commandBuffer,
            *srcDescriptor,
            *_bloomResources,
            bloomSrc.imageView()
        );

        // Mix bloom
        src->cmdBarrierTransition(
            commandBuffer,
            PipelineMix::inputStageMask(),
            PipelineMix::inputAccessMask(),
            PipelineMix::inputLayout()
        );

        bloomSrc.cmdBarrierTransition(
            commandBuffer,
            PipelineMix::inputStageMask(),
            PipelineMix::inputAccessMask(),
            PipelineMix::inputLayout()
        );

        dst.cmdBarrierTransition(
            commandBuffer,
            PipelineMix::targetStageMask(),
            PipelineMix::targetAccessMask(),
            PipelineMix::targetLayout()
        );

        _pipelineMix->cmdRender(
            commandBuffer,
            *srcDescriptor,
            bloomSrcDescriptor,
            *_mixParamsDescriptor,
            dst.imageView()
        );

        src = _imageProcessed[iPingPong];
        srcDescriptor = _imageProcessedDescriptor[iPingPong];
    }

    // Luminance layers pass. Skipped when the layers are not used, or are still
    // the ones of the image to adjust.
    if (localAdjustmentsEnabled() && _luminanceLayersOutdated) {
        src->cmdBarrierTransition(
            commandBuffer,
            PipelineLuminanceLayers::inputStageMask(),
            PipelineLuminanceLayers::inputAccessMask(),
            PipelineLuminanceLayers::inputLayout()
        );

        _luminanceLayers->cmdBarrierTransition(
            commandBuffer,
            PipelineLuminanceLayers::targetStageMask(),
            PipelineLuminanceLayers::targetAccessMask(),
            PipelineLuminanceLayers::targetLayout()
        );

        _pipelineLuminanceLayers->cmdRender(
            commandBuffer,
            *srcDescriptor,
            _luminanceLayers->imageView()
        );

        _luminanceLayersOutdated = false;
    }

    // Standard adjustments pass
    {
        GPU::Image& dst = *_imageProcessed[1 - iPingPong];

        iPingPong = 1 - iPingPong;

        src->cmdBarrierTransition(
            commandBuffer,
            PipelineStandardAdjustments::inputStageMask(),
            PipelineStandardAdjustments::inputAccessMask(),
            PipelineStandardAdjustments::inputLayout()
        );

        // Bound even when they are not used
        _luminanceLayers->cmdBarrierTransition(
            commandBuffer,
            PipelineStandardAdjustments::inputStageMask(),
            PipelineStandardAdjustments::inputAccessMask(),
            PipelineStandardAdjustments::inputLayout()
        );

        dst.cmdBarrierTransition(
            commandBuffer,
            PipelineStandardAdjustments::targetStageMask(),
            PipelineStandardAdjustments::targetAccessMask(),
            PipelineStandardAdjustments::targetLayout()
        );

        _pipelineStandardAdjustments->cmdRender(
            commandBuffer,
            *srcDescriptor,
            *_luminanceLayersDescriptor,
            *_standardAdjustmentsParamsDescriptor,
            dst.imageView()
        );
    }

    // Color grading pass
    if (colorGradingEnabled()) {
        DescriptorSetCombinedImageSampler& srcDescriptor = *_imageProcessedDescriptor[iPingPong];
        GPU::Image& src = *_imageProcessed[iPingPong];
        GPU::Image& dst = *_imageProcessed[1 - iPingPong];

        iPingPong = 1 - iPingPong;

        src.cmdBarrierTransition(
            commandBuffer,
            PipelineColorGrading::inputStageMask(),
            PipelineColorGrading::inputAccessMask(),
            PipelineColorGrading::inputLayout()
        );

        dst.cmdBarrierTransition(
            commandBuffer,
            PipelineColorGrading::targetStageMask(),
            PipelineColorGrading::targetAccessMask(),
            PipelineColorGrading::targetLayout()
        );

        _pipelineColorGrading->cmdRender(
            commandBuffer,
            srcDescriptor,
            *_colorGradingParamsDescriptor,
            dst.imageView()
        );
    }

    // HDR pass (transform to target HDR format)
    {
        DescriptorSetCombinedImageSampler& srcDescriptor = *_imageProcessedDescriptor[iPingPong];
        GPU::Image& src = *_imageProcessed[iPingPong];

        src.cmdBarrierTransition(
            commandBuffer,
            PipelineToHDR::inputStageMask(),
            PipelineToHDR::inputAccessMask(),
            PipelineToHDR::inputLayout()
        );

        targetHDR.cmdBarrierTransition(
            commandBuffer,
            PipelineToHDR::targetStageMask(),
            PipelineToHDR::targetAccessMask(),
            PipelineToHDR::targetLayout()
        );

        _pipelineToHDR->cmdRender(
            commandBuffer,
            srcDescriptor,
            *_finishingParamsDescriptor,
            targetHDR.targetView()
        );
    }

    // LDR tonemapping pass
    {
        DescriptorSetCombinedImageSampler& srcDescriptor = *_imageProcessedDescriptor[iPingPong];
        GPU::Image& src = *_imageProcessed[iPingPong];

        src.cmdBarrierTransition(
            commandBuffer,
            PipelineToSRGB::inputStageMask(),
            PipelineToSRGB::inputAccessMask(),
            PipelineToSRGB::inputLayout()
        );

        targetLDR.cmdBarrierTransition(
            commandBuffer,
            PipelineToSRGB::targetStageMask(),
            PipelineToSRGB::targetAccessMask(),
            PipelineToSRGB::targetLayout()
        );

        _pipelineToSRGB->cmdRender(
            commandBuffer,
            srcDescriptor,
            *_toneMappingParamsDescriptor,
            *_finishingParamsDescriptor,
            targetLDR.targetView()
        );
    }

    _needsRender = false;
}


void ImageProcessingRenderer::createImages(uint32_t width, uint32_t height)
{
    for (size_t i = 0; i < _imageProcessed.size(); ++i) {
        _imageProcessed[i] = new GPU::Image(
            _device,
            VK_IMAGE_USAGE_TRANSFER_SRC_BIT | _imageProcessedDescriptor[i]->imageUsage() | PipelineStandardAdjustments::targetUsage(),
            COMPOSITING_FORMAT,
            width, height
        );

        _imageProcessedDescriptor[i]->update(_samplerProcessed, *_imageProcessed[i]);
    }

    _luminanceLayers = new GPU::Image(
        _device,
        _luminanceLayersDescriptor->imageUsage() | PipelineLuminanceLayers::targetUsage(),
        LUMINANCE_LAYERS_FORMAT,
        width, height
    );

    _luminanceLayersDescriptor->update(_samplerProcessed, *_luminanceLayers);
    _luminanceLayersOutdated = true;
    _spikesOutdated = true;
    _halationOutdated = true;
}


void ImageProcessingRenderer::destroyImages()
{
    for (size_t i = 0; i < _imageProcessed.size(); ++i) {
        delete _imageProcessed[i];
        _imageProcessed[i] = nullptr;
    }

    delete _luminanceLayers;
    _luminanceLayers = nullptr;
}
