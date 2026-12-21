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
    std::vector<std::vector<VkDescriptorSetLayoutBinding>> descriptorSetLayoutBindings = {
        DescriptorSetCombinedImageSampler::layoutBindings(IMAGE_PROCESSED_STAGE_FLAGS), // Input image
        DescriptorSetCombinedImageSampler::layoutBindings(IMAGE_PROCESSED_STAGE_FLAGS), // Input zbuffer
        DescriptorSetCombinedImageSampler::layoutBindings(IMAGE_PROCESSED_STAGE_FLAGS), // Ping image
        DescriptorSetCombinedImageSampler::layoutBindings(IMAGE_PROCESSED_STAGE_FLAGS), // Pong image
        DescriptorSetCombinedImageSampler::layoutBindings(IMAGE_PROCESSED_STAGE_FLAGS), // Extra image for bloom effect
        DescriptorSetUniformBuffer::layoutBindings(EXPOSURE_PARAMS_STAGE_FLAGS),
        DescriptorSetUniformBuffer::layoutBindings(STANDARD_ADJUSTMENTS_PARAMS_STAGE_FLAGS),
        DescriptorSetUniformBuffer::layoutBindings(TONE_MAPPING_PARAMS_STAGE_FLAGS),
        DescriptorSetUniformBuffer::layoutBindings(MIX_PARAMS_STAGE_FLAGS),
        DescriptorSetUniformBuffer::layoutBindings(DEPTH_OF_FIELD_PARAMS_STAGE_FLAGS)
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

    _descriptorPool = new GPU::DescriptorPool(device, descriptorSetLayoutBindings);

    // Create descriptor sets
    _imageInputDescriptor   = new DescriptorSetCombinedImageSampler(device, *_descriptorPool, IMAGE_PROCESSED_STAGE_FLAGS);
    _imageZbufferDescriptor = new DescriptorSetCombinedImageSampler(device, *_descriptorPool, IMAGE_PROCESSED_STAGE_FLAGS);

    for (size_t i = 0; i < _imageProcessed.size(); ++i) {
        _imageProcessedDescriptor[i] = new DescriptorSetCombinedImageSampler(device, *_descriptorPool, IMAGE_PROCESSED_STAGE_FLAGS);
    }

    _exposureParamsDescriptor               = new DescriptorSetUniformBuffer(device, *_descriptorPool, EXPOSURE_PARAMS_STAGE_FLAGS);
    _standardAdjustmentsParamsDescriptor    = new DescriptorSetUniformBuffer(device, *_descriptorPool, STANDARD_ADJUSTMENTS_PARAMS_STAGE_FLAGS);
    _toneMappingParamsDescriptor            = new DescriptorSetUniformBuffer(device, *_descriptorPool, TONE_MAPPING_PARAMS_STAGE_FLAGS);
    _mixParamsDescriptor                    = new DescriptorSetUniformBuffer(device, *_descriptorPool, MIX_PARAMS_STAGE_FLAGS);
    _depthOfFieldParamsDescriptor           = new DescriptorSetUniformBuffer(device, *_descriptorPool, DEPTH_OF_FIELD_PARAMS_STAGE_FLAGS);

    // Create pipelines
    {
        std::array<VkShaderStageFlags, PipelineExposure::N_PARAMS> exposureStageFlags;
        exposureStageFlags[PipelineExposure::INPUT_RENDER] = IMAGE_PROCESSED_STAGE_FLAGS;
        exposureStageFlags[PipelineExposure::EXPOSURE_PARAMS] = EXPOSURE_PARAMS_STAGE_FLAGS;

        _pipelineExposure = new PipelineExposure(device, pipelineCache, COMPOSITING_FORMAT, exposureStageFlags);
    }

    {
        std::array<VkShaderStageFlags, PipelineMix::N_PARAMS> mixStageFlags;
        mixStageFlags[PipelineMix::INPUT_A] = IMAGE_PROCESSED_STAGE_FLAGS;
        mixStageFlags[PipelineMix::INPUT_B] = IMAGE_PROCESSED_STAGE_FLAGS;
        mixStageFlags[PipelineMix::MIX_PARAMS] = MIX_PARAMS_STAGE_FLAGS;

        _pipelineMix = new PipelineMix(device, pipelineCache, COMPOSITING_FORMAT, mixStageFlags);
    }

    {
        std::array<VkShaderStageFlags, PipelineStandardAdjustments::N_PARAMS> standardAdjustmentsStageFlags;
        standardAdjustmentsStageFlags[PipelineStandardAdjustments::INPUT_RENDER] = IMAGE_PROCESSED_STAGE_FLAGS;
        standardAdjustmentsStageFlags[PipelineStandardAdjustments::STANDARD_ADJUSTMENTS_PARAMS] = STANDARD_ADJUSTMENTS_PARAMS_STAGE_FLAGS;

        _pipelineStandardAdjustments = new PipelineStandardAdjustments(device, pipelineCache, COMPOSITING_FORMAT, standardAdjustmentsStageFlags);
    }

    {
        std::array<VkShaderStageFlags, PipelineToHDR::N_PARAMS> toHDRStageFlags;
        toHDRStageFlags[PipelineToHDR::INPUT_RENDER] = IMAGE_PROCESSED_STAGE_FLAGS;

        _pipelineToHDR = new PipelineToHDR(device, pipelineCache, formatHDR, toHDRStageFlags);
    }

    {
        std::array<VkShaderStageFlags, PipelineToSRGB::N_PARAMS> toSRGBStageFlags;
        toSRGBStageFlags[PipelineToSRGB::INPUT_RENDER] = IMAGE_PROCESSED_STAGE_FLAGS;
        toSRGBStageFlags[PipelineToSRGB::TONE_MAPPING_PARAMS] = TONE_MAPPING_PARAMS_STAGE_FLAGS;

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

    // Create exposure parameters buffer
    _exposureParamsBuffer = new GPU::Buffer(
        device,
        sizeof(ExposureParams),
        _exposureParamsDescriptor->bufferUsage(),
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    _exposureParamsDescriptor->update(*_exposureParamsBuffer);

    _exposureParamsBuffer->bind();
    _mappedExposureParams = (ExposureParams*)(_exposureParamsBuffer->mappedMemory());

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

    delete _exposureParamsDescriptor;
    delete _standardAdjustmentsParamsDescriptor;
    delete _toneMappingParamsDescriptor;
    delete _mixParamsDescriptor;
    delete _depthOfFieldParamsDescriptor;

    for (size_t i = 0; i < _imageProcessed.size(); ++i) {
        delete _imageProcessedDescriptor[i];
    }
    
    delete _imageInputDescriptor;
    delete _imageZbufferDescriptor;
    delete _descriptorPool;

    vkDestroySampler(_device.device(), _samplerProcessed, nullptr);

    delete _pipelineExposure;
    delete _pipelineStandardAdjustments;
    delete _pipelineToHDR;
    delete _pipelineToSRGB;
    delete _pipelineMix;

    delete _pipelineBloom;
    delete _pipelineDepthOfField;

    delete _exposureParamsBuffer;
    delete _standardAdjustmentsParamsBuffer;
    delete _toneMappingParamsBuffer;
    delete _mixParamsBuffer;
    delete _depthOfFieldParamsBuffer;

    delete _bloomResources;
    delete _depthOfFieldResources;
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

    _pipelineExposure           ->resize(document.width(), document.height());
    _pipelineStandardAdjustments->resize(document.width(), document.height());
    _pipelineToHDR              ->resize(document.width(), document.height());
    _pipelineToSRGB             ->resize(document.width(), document.height());
    _pipelineMix                ->resize(document.width(), document.height());

    _pipelineBloom              ->resize(document.width(), document.height());
    _bloomResources             ->resize(document.width(), document.height());

    _pipelineDepthOfField       ->resize(document.width(), document.height());
    _depthOfFieldResources      ->resize(document.width(), document.height());

    _hasZBuffer = document.hasZBuffer();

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
    _exposureParams.exposure = exposure;
    uploadExposureParams();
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
    return _hasZBuffer && _depthOfFieldParams.blurRadius > 0.0f;
}


bool ImageProcessingRenderer::bloomEnabled() const
{
    return _mixParams.mixFactor > 0.0f;
}


void ImageProcessingRenderer::uploadExposureParams()
{
    std::memcpy(_mappedExposureParams, &_exposureParams, sizeof(ExposureParams));
    _needsRender = true;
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
    _needsRender = true;
}


void ImageProcessingRenderer::uploadDepthOfFieldParams()
{
    std::memcpy(_mappedDepthOfFieldParams, &_depthOfFieldParams, sizeof(DepthOfFieldParams));
    _needsRender = true;
}


void ImageProcessingRenderer::setDefaultParameters()
{
    // Set default exposure parameters
    setExposure     (0.0f);

    // Set default standard adjustments parameters
    setTemperature  (0.0f);
    setTint         (0.0f);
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

    setBloomMix     (0.0f);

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

    // Exposure pass
    {
        GPU::Image& dst = *_imageProcessed[1 - iPingPong];

        iPingPong = 1 - iPingPong;

        src->cmdBarrierTransition(
            commandBuffer,
            PipelineExposure::inputStageMask(),
            PipelineExposure::inputAccessMask(),
            PipelineExposure::inputLayout()
        );

        dst.cmdBarrierTransition(
            commandBuffer,
            PipelineExposure::targetStageMask(),
            PipelineExposure::targetAccessMask(),
            PipelineExposure::targetLayout()
        );

        _pipelineExposure->cmdRender(
            commandBuffer,
            *srcDescriptor,
            *_exposureParamsDescriptor,
            dst.imageView()
        );
    }

    // Standard adjustments pass
    {
        DescriptorSetCombinedImageSampler& srcDescriptor = *_imageProcessedDescriptor[iPingPong];
        GPU::Image& src = *_imageProcessed[iPingPong];
        GPU::Image& dst = *_imageProcessed[1 - iPingPong];

        iPingPong = 1 - iPingPong;

        src.cmdBarrierTransition(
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
            srcDescriptor,
            *_standardAdjustmentsParamsDescriptor,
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
            targetHDR.imageView()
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
            targetLDR.imageView()
        );
    }

    _needsRender = false;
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
        VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | _imageZbufferDescriptor->imageUsage() | PipelineExposure::targetUsage(),
        VK_FORMAT_R32_SFLOAT,
        width, height
    );

    for (size_t i = 0; i < _imageProcessed.size(); ++i) {
        _imageProcessed[i] = new GPU::Image(
            _device,
            VK_IMAGE_USAGE_TRANSFER_SRC_BIT | _imageProcessedDescriptor[i]->imageUsage() | PipelineExposure::targetUsage(),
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
