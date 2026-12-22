#include "ImageProcessingRenderer.h"

#include <vkutils/util.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>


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


float sRGBToLinear(float value)
{
    return (value <= 0.04045f) ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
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
        DescriptorSetUniformBuffer::layoutBindings(FINISHING_PARAMS_STAGE_FLAGS),
        DescriptorSetUniformBuffer::layoutBindings(DEPTH_FOG_PARAMS_STAGE_FLAGS),
        DescriptorSetUniformBuffer::layoutBindings(LOCAL_MASKS_PARAMS_STAGE_FLAGS),
        DescriptorSetUniformBuffer::layoutBindings(DEPTH_OF_FIELD_MASKS_PARAMS_STAGE_FLAGS),
        DescriptorSetCombinedImageSampler::layoutBindings(IMAGE_PROCESSED_STAGE_FLAGS, LOCAL_MASKS_ZBUFFER_IMAGES), // Masks zbuffer
        DescriptorSetCombinedImageSampler::layoutBindings(IMAGE_PROCESSED_STAGE_FLAGS), // Painted masks
        DescriptorSetCombinedImageSampler::layoutBindings(IMAGE_PROCESSED_STAGE_FLAGS)  // Retouched image
    };

    std::vector<std::vector<VkDescriptorSetLayoutBinding>> smaaBindings = SMAAResources::layoutBindings();

    descriptorSetLayoutBindings.insert(
        descriptorSetLayoutBindings.end(),
        smaaBindings.begin(),
        smaaBindings.end()
    );

    std::vector<std::vector<VkDescriptorSetLayoutBinding>> bloomBindings = BloomResources::layoutBindings(BLOOM_MAX_STEPS);

    descriptorSetLayoutBindings.insert(
        descriptorSetLayoutBindings.end(),
        bloomBindings.begin(),
        bloomBindings.end()
    );

    std::vector<std::vector<VkDescriptorSetLayoutBinding>> depthOfFieldBindings = DepthOfFieldResources::layoutBindings(IMAGE_PROCESSED_STAGE_FLAGS);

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
    _masksZbufferDescriptor = new DescriptorSetCombinedImageSampler(device, *_descriptorPool, IMAGE_PROCESSED_STAGE_FLAGS, LOCAL_MASKS_ZBUFFER_IMAGES);

    for (size_t i = 0; i < _imageProcessed.size(); ++i) {
        _imageProcessedDescriptor[i] = new DescriptorSetCombinedImageSampler(device, *_descriptorPool, IMAGE_PROCESSED_STAGE_FLAGS);
    }

    _luminanceLayersDescriptor              = new DescriptorSetCombinedImageSampler(device, *_descriptorPool, IMAGE_PROCESSED_STAGE_FLAGS);
    _standardAdjustmentsParamsDescriptor    = new DescriptorSetUniformBuffer(device, *_descriptorPool, STANDARD_ADJUSTMENTS_PARAMS_STAGE_FLAGS);
    _toneMappingParamsDescriptor            = new DescriptorSetUniformBuffer(device, *_descriptorPool, TONE_MAPPING_PARAMS_STAGE_FLAGS);
    _mixParamsDescriptor                    = new DescriptorSetUniformBuffer(device, *_descriptorPool, MIX_PARAMS_STAGE_FLAGS);
    _depthOfFieldParamsDescriptor           = new DescriptorSetUniformBuffer(device, *_descriptorPool, DEPTH_OF_FIELD_PARAMS_STAGE_FLAGS);
    _depthFogParamsDescriptor               = new DescriptorSetUniformBuffer(device, *_descriptorPool, DEPTH_FOG_PARAMS_STAGE_FLAGS);
    _localMasksParamsDescriptor             = new DescriptorSetUniformBuffer(device, *_descriptorPool, LOCAL_MASKS_PARAMS_STAGE_FLAGS);
    _depthOfFieldMasksParamsDescriptor      = new DescriptorSetUniformBuffer(device, *_descriptorPool, DEPTH_OF_FIELD_MASKS_PARAMS_STAGE_FLAGS);
    _brushMasksDescriptor                   = new DescriptorSetCombinedImageSampler(device, *_descriptorPool, IMAGE_PROCESSED_STAGE_FLAGS);
    _retouchDescriptor                      = new DescriptorSetCombinedImageSampler(device, *_descriptorPool, IMAGE_PROCESSED_STAGE_FLAGS);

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
        standardAdjustmentsStageFlags[PipelineStandardAdjustments::LOCAL_MASKS_PARAMS] = LOCAL_MASKS_PARAMS_STAGE_FLAGS;
        standardAdjustmentsStageFlags[PipelineStandardAdjustments::LOCAL_MASKS_ZBUFFER] = IMAGE_PROCESSED_STAGE_FLAGS;
        standardAdjustmentsStageFlags[PipelineStandardAdjustments::LOCAL_MASKS_BRUSH] = IMAGE_PROCESSED_STAGE_FLAGS;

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
        _pipelineToExtendedSRGB = new PipelineToSRGB(device, pipelineCache, HDR_DISPLAY_FORMAT, toSRGBStageFlags, PipelineToSRGB::Range::HDR);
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
        depthOfFieldStageFlags[DepthOfField::MASKS_PARAMS] = DEPTH_OF_FIELD_MASKS_PARAMS_STAGE_FLAGS;
        depthOfFieldStageFlags[DepthOfField::INPUT_BRUSH_MASKS] = IMAGE_PROCESSED_STAGE_FLAGS;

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

    {
        std::array<VkShaderStageFlags, PipelineDepthFog::N_PARAMS> depthFogStageFlags;
        depthFogStageFlags[PipelineDepthFog::INPUT_RENDER] = IMAGE_PROCESSED_STAGE_FLAGS;
        depthFogStageFlags[PipelineDepthFog::INPUT_ZBUFFER] = IMAGE_PROCESSED_STAGE_FLAGS;
        depthFogStageFlags[PipelineDepthFog::DEPTH_FOG_PARAMS] = DEPTH_FOG_PARAMS_STAGE_FLAGS;

        _pipelineDepthFog = new PipelineDepthFog(device, pipelineCache, COMPOSITING_FORMAT, depthFogStageFlags);
    }

    {
        std::array<VkShaderStageFlags, PipelineMaskOverlay::N_PARAMS> maskOverlayStageFlags;
        maskOverlayStageFlags[PipelineMaskOverlay::LOCAL_MASKS_PARAMS] = LOCAL_MASKS_PARAMS_STAGE_FLAGS;
        maskOverlayStageFlags[PipelineMaskOverlay::LOCAL_MASKS_ZBUFFER] = IMAGE_PROCESSED_STAGE_FLAGS;
        maskOverlayStageFlags[PipelineMaskOverlay::LOCAL_MASKS_BRUSH] = IMAGE_PROCESSED_STAGE_FLAGS;

        _pipelineMaskOverlay = new PipelineMaskOverlay(device, pipelineCache, LDR_FORMAT, maskOverlayStageFlags);
        _pipelineMaskOverlayHDR = new PipelineMaskOverlay(device, pipelineCache, HDR_DISPLAY_FORMAT, maskOverlayStageFlags);
    }

    _brushMasks = new BrushMasks(device, pipelineCache);

    {
        std::array<VkShaderStageFlags, Retouch::N_PARAMS> retouchStageFlags;
        retouchStageFlags[Retouch::SCRATCH] = IMAGE_PROCESSED_STAGE_FLAGS;

        _retouch = new Retouch(device, pipelineCache, COMPOSITING_FORMAT, retouchStageFlags);
    }

    {
        std::array<VkShaderStageFlags, SMAA::N_PARAMS> smaaStageFlags;
        smaaStageFlags[SMAA::INPUT_IMAGE] = IMAGE_PROCESSED_STAGE_FLAGS;
        smaaStageFlags[SMAA::INPUT_DEPTH] = IMAGE_PROCESSED_STAGE_FLAGS;

        _pipelineSMAA = new SMAA(device, pipelineCache, COMPOSITING_FORMAT, smaaStageFlags);
    }

    _cutout = new Cutout(
        device,
        pipelineCache,
        COMPOSITING_FORMAT,
        { formatHDR, LDR_FORMAT, HDR_DISPLAY_FORMAT },
        LOCAL_MASKS_PARAMS_STAGE_FLAGS,
        IMAGE_PROCESSED_STAGE_FLAGS
    );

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

    // Create antialiasing resources
    _smaaResources = new SMAAResources(device, *_descriptorPool);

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
    _depthOfFieldResources = new DepthOfFieldResources(device, *_descriptorPool, COMPOSITING_FORMAT, IMAGE_PROCESSED_STAGE_FLAGS);

    // Create fog parameters buffer
    _depthFogParamsBuffer = new GPU::Buffer(
        device,
        sizeof(DepthFogParams),
        _depthFogParamsDescriptor->bufferUsage(),
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    _depthFogParamsDescriptor->update(*_depthFogParamsBuffer);

    _depthFogParamsBuffer->bind();
    _mappedDepthFogParams = (DepthFogParams*)(_depthFogParamsBuffer->mappedMemory());

    // Create local masks parameters buffer
    _localMasksParamsBuffer = new GPU::Buffer(
        device,
        sizeof(LocalMasksParams),
        _localMasksParamsDescriptor->bufferUsage(),
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    _localMasksParamsDescriptor->update(*_localMasksParamsBuffer);

    _localMasksParamsBuffer->bind();
    _mappedLocalMasksParams = (LocalMasksParams*)(_localMasksParamsBuffer->mappedMemory());

    // Create parameters buffer of the masks blurred by the depth of field
    _depthOfFieldMasksParamsBuffer = new GPU::Buffer(
        device,
        sizeof(DepthOfFieldMasksParams),
        _depthOfFieldMasksParamsDescriptor->bufferUsage(),
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    _depthOfFieldMasksParamsDescriptor->update(*_depthOfFieldMasksParamsBuffer);

    _depthOfFieldMasksParamsBuffer->bind();
    _mappedDepthOfFieldMasksParams = (DepthOfFieldMasksParams*)(_depthOfFieldMasksParamsBuffer->mappedMemory());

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
    setDepthOfFieldSampling();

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
    delete _depthFogParamsDescriptor;
    delete _localMasksParamsDescriptor;
    delete _depthOfFieldMasksParamsDescriptor;
    delete _brushMasksDescriptor;
    delete _retouchDescriptor;

    for (size_t i = 0; i < _imageProcessed.size(); ++i) {
        delete _imageProcessedDescriptor[i];
    }
    
    delete _imageInputDescriptor;
    delete _imageZbufferDescriptor;
    delete _masksZbufferDescriptor;
    delete _descriptorPool;

    vkDestroySampler(_device.device(), _samplerProcessed, nullptr);

    delete _pipelineLuminanceLayers;
    delete _pipelineStandardAdjustments;
    delete _pipelineToHDR;
    delete _pipelineToSRGB;
    delete _pipelineToExtendedSRGB;
    delete _pipelineMix;

    delete _pipelineBloom;
    delete _pipelineDepthOfField;
    delete _pipelineGlare;
    delete _pipelineLensComposite;
    delete _pipelineColorGrading;
    delete _pipelineDepthFog;
    delete _pipelineMaskOverlay;
    delete _pipelineMaskOverlayHDR;
    delete _brushMasks;
    delete _retouch;
    delete _pipelineSMAA;
    delete _cutout;

    delete _standardAdjustmentsParamsBuffer;
    delete _toneMappingParamsBuffer;
    delete _mixParamsBuffer;
    delete _depthOfFieldParamsBuffer;
    delete _lensParamsBuffer;
    delete _colorGradingParamsBuffer;
    delete _finishingParamsBuffer;
    delete _depthFogParamsBuffer;
    delete _localMasksParamsBuffer;
    delete _depthOfFieldMasksParamsBuffer;

    delete _smaaResources;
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
    }

    // The standard adjustments always bind a ZBuffer, for the masks. It is
    // not read without a depth: any image will do. Nor are the blurred masks
    // without a depth of field.
    const GPU::Image& zbuffer = _inputZbuffer ? *_inputZbuffer : *_inputImage;

    _imageZbufferDescriptor->update(_samplerProcessed, zbuffer);

    for (uint32_t i = 0; i < LOCAL_MASKS_ZBUFFER_IMAGES; ++i) {
        _masksZbufferDescriptor->update(_samplerProcessed, zbuffer, i);
    }

    // Same for the painted masks, until there is one.
    _brushMasksDescriptor->update(_samplerProcessed, *_inputImage);

    _depthRange = document.depthRange();
    _width  = document.width();
    _height = document.height();

    _pipelineLuminanceLayers    ->resize(document.width(), document.height());
    _pipelineStandardAdjustments->resize(document.width(), document.height());
    _pipelineToHDR              ->resize(document.width(), document.height());
    _pipelineToSRGB             ->resize(document.width(), document.height());
    _pipelineToExtendedSRGB     ->resize(document.width(), document.height());
    _pipelineMix                ->resize(document.width(), document.height());

    _pipelineSMAA               ->resize(document.width(), document.height());
    _smaaResources              ->resize(document.width(), document.height());

    _pipelineBloom              ->resize(document.width(), document.height());
    _bloomResources             ->resize(document.width(), document.height());

    _pipelineGlare              ->resize(document.width(), document.height());
    _glareResources             ->resize(document.width(), document.height());
    _pipelineLensComposite      ->resize(document.width(), document.height());
    _pipelineColorGrading       ->resize(document.width(), document.height());

    _lensParams.glareDownscale = (int)Glare::downscale(document.width(), document.height());

    _pipelineDepthFog           ->resize(document.width(), document.height());
    _pipelineMaskOverlay        ->resize(document.width(), document.height());
    _pipelineMaskOverlayHDR     ->resize(document.width(), document.height());
    _brushMasks                 ->resize(document.width(), document.height());
    _retouch                    ->resize(document.width(), document.height());
    _cutout                     ->resize(document.width(), document.height());

    resizeDepthOfField();

    setDefaultParameters();
}


void ImageProcessingRenderer::setRetouches(const std::vector<RetouchSpot>& spots)
{
    if (_retouch->setSpots(spots)) {
        invalidateSceneEffects();
        _needsRender = true;
    }
}


void ImageProcessingRenderer::setAntialiasing(bool antialiasing)
{
    if (antialiasing != _antialiasing) {
        _antialiasing = antialiasing;
        invalidateSceneEffects();
        _needsRender = true;
    }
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


void ImageProcessingRenderer::setDisplayHeadroom(float headroom)
{
    // Set at every frame: the image is only rendered again when it changed.
    if (headroom != _toneMappingParams.displayHeadroom) {
        _toneMappingParams.displayHeadroom = headroom;
        uploadToneMappingParams();
    }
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


void ImageProcessingRenderer::setChromaticAberration(float strength, float spread)
{
    _lensParams.chromaticAberration = strength;
    _lensParams.chromaticAberrationSpread = spread;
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


void ImageProcessingRenderer::setDepthOfFieldHighQuality(bool highQuality)
{
    _depthOfFieldHighQuality = highQuality;
    updateDepthOfFieldQuality(highQuality);
}


void ImageProcessingRenderer::setPreview(bool preview)
{
    _preview = preview;

    // Final quality after a preview.
    if (!_preview && depthOfFieldEnabled()) {
        updateDepthOfFieldQuality(_depthOfFieldHighQuality);

        if (_depthOfFieldMasksPreview) {
            _depthOfFieldMasksOutdated = true;
            _needsRender = true;
        }
    }
}


void ImageProcessingRenderer::updateDepthOfFieldQuality(bool highQuality)
{
    if (highQuality == _depthOfFieldRenderHighQuality) {
        return;
    }

    _depthOfFieldRenderHighQuality = highQuality;

    setDepthOfFieldSampling();

    // The processing resolution changes with the quality, but its images may
    // still be used by the last frame: they are resized by the next render.
    _depthOfFieldResizeNeeded = _width > 0 && _height > 0;

    uploadDepthOfFieldParams();
}


const DescriptorSetCombinedImageSampler& ImageProcessingRenderer::masksZbufferDescriptor() const
{
    return depthOfFieldEnabled() ? _depthOfFieldResources->masksZbufferSource() : *_masksZbufferDescriptor;
}


GPU::Image& ImageProcessingRenderer::masksZbuffer() const
{
    return depthOfFieldEnabled() ? _depthOfFieldResources->masksZbuffer() : *_inputZbuffer;
}


void ImageProcessingRenderer::setDepthOfFieldSampling()
{
    const DepthOfField::Sampling sampling = DepthOfField::sampling(_depthOfFieldRenderHighQuality);

    _depthOfFieldParams.ringSpacing = sampling.ringSpacing;
    _depthOfFieldParams.maxRings    = sampling.maxRings;
    _depthOfFieldParams.layerCount  = sampling.layerCount;
}


void ImageProcessingRenderer::resizeDepthOfField()
{
    _pipelineDepthOfField   ->resize(_width, _height, _depthOfFieldRenderHighQuality);
    _depthOfFieldResources  ->resize(_width, _height, _depthOfFieldRenderHighQuality);

    _depthOfFieldParams.maxRadius = DepthOfField::maxRadius(_width, _height);
    _depthOfFieldParams.downscale = (float)DepthOfField::downscale(_width, _height, _depthOfFieldRenderHighQuality);
    _depthOfFieldParams.tileSize  = (float)DepthOfField::tileSize(_width, _height, _depthOfFieldRenderHighQuality);
    _depthOfFieldParams.blurRadius = _depthOfFieldBlur * _depthOfFieldParams.maxRadius;

    _depthOfFieldResizeNeeded = false;
}


void ImageProcessingRenderer::setFogAmount(float amount)
{
    _depthFogParams.amount = std::clamp(amount, 0.0f, 1.0f);
    uploadDepthFogParams();
}


void ImageProcessingRenderer::setFogDistance(float distance)
{
    _depthFogParams.log2Depth = _depthRange.log2DepthAt(distance);
    uploadDepthFogParams();
}


void ImageProcessingRenderer::setFogSoftness(float softness)
{
    // From 2, a wall of fog, to 1/8, a haze over the whole scene. A softness
    // of 0.25 gives 1.
    _depthFogParams.falloff = std::exp2(1.0f - 4.0f * std::clamp(softness, 0.0f, 1.0f));
    uploadDepthFogParams();
}


void ImageProcessingRenderer::setFogColor(const glm::vec3& color)
{
    _depthFogParams.color = glm::vec3(sRGBToLinear(color.r), sRGBToLinear(color.g), sRGBToLinear(color.b));
    uploadDepthFogParams();
}


void ImageProcessingRenderer::setFogSky(float sky)
{
    _depthFogParams.sky = std::clamp(sky, 0.0f, 1.0f);
    uploadDepthFogParams();
}


void ImageProcessingRenderer::setLocalMasks(const std::vector<LocalMask>& masks, int overlay)
{
    _localMasksParams.count = 0;
    _localMasksUseLayers = false;
    _maskOverlayEnabled = false;

    std::vector<LocalMaskParams> cutoutMasks;
    int channel = 0;

    // The masks in use and the one shown are blurred with the image by the
    // depth of field, one channel each: as the scene seen through the lens,
    // before its blur.
    DepthOfFieldMasksParams dofMasks = {};

    for (size_t i = 0; i < masks.size(); ++i) {
        const LocalMask& mask = masks[i];
        const bool isBrush = mask.type == LOCAL_MASK_BRUSH;

        // Hidden masks keep their channel, to be shown again right away.
        if (isBrush) {
            if (channel == BRUSH_MASKS_MAX) {
                continue;
            }

            _brushMasks->setStrokes(channel, mask.strokes);
            _brushMasks->requireImage();
        }

        LocalMaskParams params = localMaskParams(mask, isBrush ? channel++ : -1);

        if (mask.needsZBuffer() && _inputZbuffer == nullptr) {
            continue;
        }

        const bool inUse = mask.enabled && mask.amount > 0.0f && mask.hasAdjustments();

        if ((inUse || (int)i == overlay) && dofMasks.count < DOF_BLURRED_MASKS_MAX) {
            LocalMaskParams& blurred = dofMasks.masks[dofMasks.count];

            blurred.geometry = params.geometry;
            blurred.shape    = params.shape;
            blurred.type     = params.type;
            blurred.channel  = params.channel;

            params.blurredChannel = dofMasks.count++;
        }

        if ((int)i == overlay) {
            _localMasksParams.overlay = params;
            _localMasksParams.overlay.amount = 1.0f;
            _maskOverlayEnabled = true;
        }

        // The masks without effect cost nothing.
        if (inUse && _localMasksParams.count < LOCAL_MASKS_MAX) {
            _localMasksParams.masks[_localMasksParams.count++] = params;
            _localMasksUseLayers |= mask.hasLocalToneAdjustments();
        }

        if (mask.enabled && mask.cutout != CUTOUT_UNUSED) {
            cutoutMasks.push_back(params);
        }
    }

    while (channel < BRUSH_MASKS_MAX) {
        _brushMasks->setStrokes(channel++, {});
    }

    _cutout->setMasks(cutoutMasks);

    std::memcpy(_mappedLocalMasksParams, &_localMasksParams, sizeof(LocalMasksParams));
    _needsRender = true;

    // Only a change of the shapes of the blurred masks blurs them again, not
    // a change of their adjustments. The image keeps its blur.
    if (std::memcmp(&dofMasks, &_depthOfFieldMasksParams, sizeof(DepthOfFieldMasksParams)) != 0) {
        _depthOfFieldMasksParams = dofMasks;
        std::memcpy(_mappedDepthOfFieldMasksParams, &_depthOfFieldMasksParams, sizeof(DepthOfFieldMasksParams));
        _depthOfFieldMasksOutdated = true;
    }
}


void ImageProcessingRenderer::setCutout(const CutoutSettings& settings)
{
    _cutout->setSettings(settings);
    _needsRender = true;
}


LocalMaskParams ImageProcessingRenderer::localMaskParams(const LocalMask& mask, int channel) const
{
    const glm::vec2 size((float)_width, (float)_height);

    LocalMaskParams params = {};

    switch ((LocalMaskType)mask.type) {
        case LocalMaskType::Depth: {
            // Stops over the whole depth range
            const float extent = _depthRange.log2DepthAt(0.0f) - _depthRange.log2DepthAt(1.0f);

            params.shape.x = _depthRange.log2DepthAt(mask.depthFar);
            params.shape.y = _depthRange.log2DepthAt(mask.depthNear);
            params.shape.z = std::max(mask.depthFeather * extent, 1e-3f);

            // The ends of the range must include the last depths, whatever the
            // rounding errors of log2.
            params.shape.x -= 1e-3f;
            params.shape.y += 1e-3f;
            break;
        }

        case LocalMaskType::Linear:
            params.geometry = glm::vec4(mask.start * size, mask.end * size);
            break;

        case LocalMaskType::Radial: {
            const float angle = mask.rotation * (float)PI / 180.0f;

            params.geometry = glm::vec4(mask.center * size, glm::max(mask.radii * size.y, glm::vec2(1.0f)));
            params.shape = glm::vec4(std::cos(angle), std::sin(angle), std::max(mask.radialFeather, 0.01f), 0.0f);
            break;
        }

        default:
            break;
    }

    params.type    = mask.type;
    params.channel = channel;
    params.invert  = mask.invert ? 1.0f : 0.0f;
    params.amount  = mask.amount;
    params.cutout  = mask.cutout;
    params.blurredChannel = -1;

    params.tone   = glm::vec4(mask.exposure, mask.contrast, mask.highlights, mask.shadows);
    params.detail = glm::vec4(mask.whites, mask.blacks, mask.texture, mask.clarity);
    params.color  = glm::vec4(mask.temperature, mask.tint, mask.vibrance, mask.saturation);

    return params;
}


bool ImageProcessingRenderer::depthFogEnabled() const
{
    return _inputZbuffer != nullptr && _depthFogParams.amount > 0.0f;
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
        || _standardAdjustmentsParams.clarity    != 0.0f
        || _localMasksUseLayers;
}


void ImageProcessingRenderer::invalidateScene()
{
    _sceneOutdated = true;
    _luminanceLayersOutdated = true;
}


void ImageProcessingRenderer::invalidateSceneEffects()
{
    invalidateScene();
    _spikesOutdated = true;
    _halationOutdated = true;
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
    invalidateScene();
    _needsRender = true;
}


void ImageProcessingRenderer::uploadDepthOfFieldParams()
{
    std::memcpy(_mappedDepthOfFieldParams, &_depthOfFieldParams, sizeof(DepthOfFieldParams));
    invalidateSceneEffects();
    _needsRender = true;

    // The spikes depend on the shape of the aperture
    uploadLensParams();
}


void ImageProcessingRenderer::uploadLensParams()
{
    LensParams params = _lensParams;
    params.spikes = spikesEnabled() ? _lensParams.spikes : 0.0f;

    std::memcpy(_mappedLensParams, &params, sizeof(LensParams));
    invalidateScene();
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


void ImageProcessingRenderer::uploadDepthFogParams()
{
    std::memcpy(_mappedDepthFogParams, &_depthFogParams, sizeof(DepthFogParams));
    invalidateSceneEffects();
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
    setChromaticAberration  (0.0f, 0.0f);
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

    // Set default fog parameters
    setFogAmount    (0.0f);
    setFogDistance  (0.5f);
    setFogSoftness  (0.25f);
    setFogColor     (glm::vec3(0.75f, 0.8f, 0.85f));
    setFogSky       (0.0f);

    setAntialiasing (false);
    setLocalMasks   ({});
    setRetouches    ({});
    setCutout       ({});
}


void ImageProcessingRenderer::cmdRenderScene(VkCommandBuffer commandBuffer)
{
    uint32_t iPingPong = 0;

    // Reset image access
    for (size_t i = 0; i < _imageProcessed.size(); i++) {
        _imageProcessed[i]->resetImageAccess();
    }

    // Output of the last pass: the input of the next one.
    GPU::Image* src = _inputImage;
    DescriptorSetCombinedImageSampler* srcDescriptor = _imageInputDescriptor;

    // Retouched image, kept between two renders. The first processed image is
    // free: the next pass writes the second one.
    if (_retouch->enabled()) {
        if (_retouch->outdated()) {
            const GPU::Image* previousImage = _retouch->image();

            _retouch->cmdRender(commandBuffer, *_inputImage, *_imageProcessed[iPingPong], *_imageProcessedDescriptor[iPingPong]);

            if (_retouch->image() != previousImage) {
                _retouchDescriptor->update(_samplerProcessed, *_retouch->image());
            }
        }

        src = _retouch->image();
        srcDescriptor = _retouchDescriptor;
    }

    // Antialiasing pass. First, on the edges as the game drew them: the next
    // passes would blur them or change their contrast.
    if (_antialiasing) {
        GPU::Image& dst = *_imageProcessed[1 - iPingPong];

        iPingPong = 1 - iPingPong;

        // Without a ZBuffer, the input image is bound in its place, see
        // setDocument().
        for (GPU::Image* input : { src, _inputZbuffer ? _inputZbuffer : _inputImage }) {
            input->cmdBarrierTransition(
                commandBuffer,
                SMAA::inputStageMask(),
                SMAA::inputAccessMask(),
                SMAA::inputLayout()
            );
        }

        dst.cmdBarrierTransition(
            commandBuffer,
            SMAA::targetStageMask(),
            SMAA::targetAccessMask(),
            SMAA::targetLayout()
        );

        _pipelineSMAA->cmdRender(
            commandBuffer,
            *srcDescriptor,
            *_imageZbufferDescriptor,
            _inputZbuffer != nullptr,
            *_smaaResources,
            dst.imageView()
        );

        src = _imageProcessed[iPingPong];
        srcDescriptor = _imageProcessedDescriptor[iPingPong];
    }

    // Fog pass. Before the lens: it belongs to the scene.
    if (depthFogEnabled()) {
        GPU::Image& dst = *_imageProcessed[1 - iPingPong];

        iPingPong = 1 - iPingPong;

        for (GPU::Image* input : { src, _inputZbuffer }) {
            input->cmdBarrierTransition(
                commandBuffer,
                PipelineDepthFog::inputStageMask(),
                PipelineDepthFog::inputAccessMask(),
                PipelineDepthFog::inputLayout()
            );
        }

        dst.cmdBarrierTransition(
            commandBuffer,
            PipelineDepthFog::targetStageMask(),
            PipelineDepthFog::targetAccessMask(),
            PipelineDepthFog::targetLayout()
        );

        _pipelineDepthFog->cmdRender(
            commandBuffer,
            *srcDescriptor,
            *_imageZbufferDescriptor,
            *_depthFogParamsDescriptor,
            dst.imageView()
        );

        src = _imageProcessed[iPingPong];
        srcDescriptor = _imageProcessedDescriptor[iPingPong];
    }

    // Depth of field pass. Before the other effects, like the lens it
    // simulates.
    if (depthOfFieldEnabled()) {
        GPU::Image& dst = *_imageProcessed[1 - iPingPong];

        iPingPong = 1 - iPingPong;

        for (GPU::Image* input : { src, _inputZbuffer }) {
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
            *srcDescriptor,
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

    _scene.image = src;
    _scene.descriptor = srcDescriptor;
}


void ImageProcessingRenderer::cmdRender(
    VkCommandBuffer commandBuffer,
    GPU::Image& targetHDR,
    GPU::Image& targetLDR,
    GPU::Image* targetDisplay)
{
    // The depth of field follows the sliders in fast quality. An up to date
    // scene is kept as it is.
    if (depthOfFieldEnabled() && _sceneOutdated) {
        updateDepthOfFieldQuality(_depthOfFieldHighQuality && !_preview);
    }

    if (_depthOfFieldResizeNeeded) {
        resizeDepthOfField();
        uploadDepthOfFieldParams();
    }

    // The passes up to the bloom are the slow ones: their output is kept
    // between two renders, to follow the sliders of the next ones.
    const bool sceneRendered = _sceneOutdated;

    if (_sceneOutdated) {
        cmdRenderScene(commandBuffer);
        _sceneOutdated = false;

        // Blurred with the new blur of the image.
        _depthOfFieldMasksOutdated = true;
    }

    GPU::Image* src = _scene.image;
    DescriptorSetCombinedImageSampler* srcDescriptor = _scene.descriptor;

    // The next passes go back and forth between the two other images.
    std::array<size_t, 2> freeImages = { 0, 1 };

    for (size_t& iImage : freeImages) {
        if (_imageProcessed[iImage] == src) {
            iImage = 2;
        }

        // The passes above may still be reading it otherwise.
        if (!sceneRendered) {
            _imageProcessed[iImage]->resetImageAccess();
        }
    }

    // Writes the next pass in the free image which does not hold the output of
    // the last one.
    size_t iFreeImage = 0;

    const auto nextTarget = [&]() -> GPU::Image& {
        iFreeImage = 1 - iFreeImage;
        return *_imageProcessed[freeImages[iFreeImage]];
    };

    // The output of the last pass is the input of the next one.
    const auto useTarget = [&]() {
        src = _imageProcessed[freeImages[iFreeImage]];
        srcDescriptor = _imageProcessedDescriptor[freeImages[iFreeImage]];
    };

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

    // Painted masks pass, when their strokes changed
    if (_brushMasks->outdated()) {
        const GPU::Image* previousImage = _brushMasks->image();

        _brushMasks->cmdRender(commandBuffer);

        if (_brushMasks->image() != previousImage) {
            _brushMasksDescriptor->update(_samplerProcessed, *_brushMasks->image());
        }

        _depthOfFieldMasksOutdated = true;
    }

    // Masks blurred by the depth of field, when they or the blur changed.
    // They are bound even when they are not used (see setDocument()).
    const int depthOfField = depthOfFieldEnabled() ? 1 : 0;

    if (_localMasksParams.depthOfField != depthOfField) {
        _localMasksParams.depthOfField = depthOfField;
        _mappedLocalMasksParams->depthOfField = depthOfField;
    }

    if (depthOfField && _depthOfFieldMasksOutdated) {
        if (_depthOfFieldMasksParams.count > 0) {
            if (_brushMasks->image()) {
                _brushMasks->image()->cmdBarrierTransition(
                    commandBuffer,
                    PipelineDepthOfFieldMasks::inputStageMask(),
                    PipelineDepthOfFieldMasks::inputAccessMask(),
                    PipelineDepthOfFieldMasks::inputLayout()
                );
            }

            _pipelineDepthOfField->cmdRenderMasks(
                commandBuffer,
                *_depthOfFieldParamsDescriptor,
                *_depthOfFieldMasksParamsDescriptor,
                *_brushMasksDescriptor,
                _depthOfFieldMasksParams.count,
                _preview,
                *_depthOfFieldResources
            );
        }

        _depthOfFieldMasksOutdated = false;
        _depthOfFieldMasksPreview = _preview;
    }

    // Standard adjustments pass, with the local masks
    {
        GPU::Image& dst = nextTarget();

        src->cmdBarrierTransition(
            commandBuffer,
            PipelineStandardAdjustments::inputStageMask(),
            PipelineStandardAdjustments::inputAccessMask(),
            PipelineStandardAdjustments::inputLayout()
        );

        // Bound even when they are not used. The input image takes the place
        // of the missing ones, see setDocument().
        std::vector<GPU::Image*> inputs = { _luminanceLayers, _inputImage, _brushMasks->image() };

        if (_inputZbuffer) {
            inputs.push_back(&masksZbuffer());
        }

        if (depthOfField) {
            for (size_t i = 0; i < DOF_BLURRED_MASKS_IMAGES; ++i) {
                inputs.push_back(&_depthOfFieldResources->blurredMasks(i));
            }
        }

        for (GPU::Image* input : inputs) {
            if (input) {
                input->cmdBarrierTransition(
                    commandBuffer,
                    PipelineStandardAdjustments::inputStageMask(),
                    PipelineStandardAdjustments::inputAccessMask(),
                    PipelineStandardAdjustments::inputLayout()
                );
            }
        }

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
            *_localMasksParamsDescriptor,
            masksZbufferDescriptor(),
            *_brushMasksDescriptor,
            dst.imageView()
        );

        useTarget();
    }

    // Color grading pass
    if (colorGradingEnabled()) {
        GPU::Image& dst = nextTarget();

        src->cmdBarrierTransition(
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
            *srcDescriptor,
            *_colorGradingParamsDescriptor,
            dst.imageView()
        );

        useTarget();
    }

    // Cutout pass. The painted masks are ready to be read since the standard
    // adjustments. The original ZBuffer is used even with a depth of field: a
    // subject is cut along its own edges, not along the blur around them.
    const bool cutoutEnabled = _cutout->enabled() && !_maskOverlayEnabled;

    if (cutoutEnabled) {
        GPU::Image& dst = nextTarget();

        if (_inputZbuffer) {
            _inputZbuffer->cmdBarrierTransition(
                commandBuffer,
                PipelineCutoutMask::inputStageMask(),
                PipelineCutoutMask::inputAccessMask(),
                PipelineCutoutMask::inputLayout()
            );
        }

        _cutout->cmdRenderCoverage(commandBuffer, *_masksZbufferDescriptor, *_brushMasksDescriptor);

        src->cmdBarrierTransition(
            commandBuffer,
            PipelineCutoutComposite::inputStageMask(),
            PipelineCutoutComposite::inputAccessMask(),
            PipelineCutoutComposite::inputLayout()
        );

        dst.cmdBarrierTransition(
            commandBuffer,
            PipelineCutoutComposite::targetStageMask(),
            PipelineCutoutComposite::targetAccessMask(),
            PipelineCutoutComposite::targetLayout()
        );

        _cutout->cmdComposite(commandBuffer, *srcDescriptor, dst.imageView());

        useTarget();
    }

    // HDR pass (transform to target HDR format)
    {
        src->cmdBarrierTransition(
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
            *srcDescriptor,
            *_finishingParamsDescriptor,
            targetHDR.targetView()
        );
    }

    // LDR tonemapping pass, and the one for the HDR display
    const auto cmdToSRGB = [&](const PipelineToSRGB& pipeline, GPU::Image& target) {
        src->cmdBarrierTransition(
            commandBuffer,
            PipelineToSRGB::inputStageMask(),
            PipelineToSRGB::inputAccessMask(),
            PipelineToSRGB::inputLayout()
        );

        target.cmdBarrierTransition(
            commandBuffer,
            PipelineToSRGB::targetStageMask(),
            PipelineToSRGB::targetAccessMask(),
            PipelineToSRGB::targetLayout()
        );

        pipeline.cmdRender(
            commandBuffer,
            *srcDescriptor,
            *_toneMappingParamsDescriptor,
            *_finishingParamsDescriptor,
            target.targetView()
        );
    };

    cmdToSRGB(*_pipelineToSRGB, targetLDR);

    if (targetDisplay) {
        cmdToSRGB(*_pipelineToExtendedSRGB, *targetDisplay);
    }

    // Outline and background of the cutout
    if (cutoutEnabled) {
        _cutout->cmdRenderUnderlay(commandBuffer, targetHDR, true);
        _cutout->cmdRenderUnderlay(commandBuffer, targetLDR, false);

        if (targetDisplay) {
            _cutout->cmdRenderUnderlay(commandBuffer, *targetDisplay, false);
        }
    }

    // Mask overlay pass, on the displayed images only. The inputs are the ones
    // of the standard adjustments.
    const auto cmdMaskOverlay = [&](const PipelineMaskOverlay& pipeline, GPU::Image& target) {
        target.cmdBarrierTransition(
            commandBuffer,
            PipelineMaskOverlay::targetStageMask(),
            PipelineMaskOverlay::targetAccessMask(),
            PipelineMaskOverlay::targetLayout()
        );

        pipeline.cmdRender(
            commandBuffer,
            *_localMasksParamsDescriptor,
            masksZbufferDescriptor(),
            *_brushMasksDescriptor,
            target.targetView()
        );
    };

    if (_maskOverlayEnabled) {
        cmdMaskOverlay(*_pipelineMaskOverlay, targetLDR);

        if (targetDisplay) {
            cmdMaskOverlay(*_pipelineMaskOverlayHDR, *targetDisplay);
        }
    }

    _needsRender = false;
}


void ImageProcessingRenderer::createImages(uint32_t width, uint32_t height)
{
    for (size_t i = 0; i < _imageProcessed.size(); ++i) {
        _imageProcessed[i] = new GPU::Image(
            _device,
            VK_IMAGE_USAGE_TRANSFER_SRC_BIT | Retouch::scratchUsage() | _imageProcessedDescriptor[i]->imageUsage() | PipelineStandardAdjustments::targetUsage(),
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
    invalidateSceneEffects();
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
