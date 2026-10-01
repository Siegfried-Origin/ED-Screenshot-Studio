#include <renderpass/SMAA.h>

#include <vkutils/util.h>

#include <Textures/AreaTex.h>
#include <Textures/SearchTex.h>

#include <cstring>


SMAA::SMAA(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    VkFormat outputFormat,
    const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags)
    : IRenderPass(device, pipelineCache)
{
    {
        std::array<VkShaderStageFlags, PipelineSMAAEdgeDetection::N_PARAMS> edgeDetectionStageFlags;
        edgeDetectionStageFlags[PipelineSMAAEdgeDetection::INPUT_IMAGE] = stageFlags[INPUT_IMAGE];
        edgeDetectionStageFlags[PipelineSMAAEdgeDetection::INPUT_DEPTH] = stageFlags[INPUT_DEPTH];
        edgeDetectionStageFlags[PipelineSMAAEdgeDetection::SMAA_PARAMS] = stageFlags[SMAA_PARAMS];

        _edgeDetectionPipeline = new PipelineSMAAEdgeDetection(_device, _pipelineCache, edgeDetectionStageFlags);
    }

    {
        std::array<VkShaderStageFlags, PipelineSMAABlendingWeight::N_PARAMS> blendingWeightStageFlags;
        blendingWeightStageFlags[PipelineSMAABlendingWeight::INPUT_EDGES]  = SMAAResources::EDGES_STAGE_FLAGS;
        blendingWeightStageFlags[PipelineSMAABlendingWeight::INPUT_AREA]   = SMAAResources::AREA_STAGE_FLAGS;
        blendingWeightStageFlags[PipelineSMAABlendingWeight::INPUT_SEARCH] = SMAAResources::SEARCH_STAGE_FLAGS;
        blendingWeightStageFlags[PipelineSMAABlendingWeight::SMAA_PARAMS]  = stageFlags[SMAA_PARAMS];

        _blendingWeightPipeline = new PipelineSMAABlendingWeight(_device, _pipelineCache, blendingWeightStageFlags);
    }

    {
        std::array<VkShaderStageFlags, PipelineSMAANeighborhoodBlending::N_PARAMS> neighborhoodBlendingStageFlags;
        neighborhoodBlendingStageFlags[PipelineSMAANeighborhoodBlending::INPUT_IMAGE] = stageFlags[INPUT_IMAGE];
        neighborhoodBlendingStageFlags[PipelineSMAANeighborhoodBlending::INPUT_BLEND] = SMAAResources::BLEND_STAGE_FLAGS;

        _neighborhoodBlendingPipeline = new PipelineSMAANeighborhoodBlending(_device, _pipelineCache, outputFormat, neighborhoodBlendingStageFlags);
    }
}


SMAA::~SMAA()
{
    delete _edgeDetectionPipeline;
    delete _blendingWeightPipeline;
    delete _neighborhoodBlendingPipeline;
}


void SMAA::resize(uint32_t width, uint32_t height)
{
    _edgeDetectionPipeline          ->resize(width, height);
    _blendingWeightPipeline         ->resize(width, height);
    _neighborhoodBlendingPipeline   ->resize(width, height);
}


void SMAA::cmdRender(
    VkCommandBuffer commandBuffer,
    const DescriptorSetCombinedImageSampler& input,
    const DescriptorSetCombinedImageSampler& depth,
    const DescriptorSetUniformBuffer& params,
    SMAAResources& internalResources,
    VkImageView target) const
{
    GPU::Image& edges = internalResources.edgesImage();
    GPU::Image& blend = internalResources.blendImage();

    // ------------------------------------------------------------------------
    // 1. Edge detection
    // ------------------------------------------------------------------------
    edges.cmdBarrierTransition(
        commandBuffer,
        PipelineSMAAEdgeDetection::targetStageMask(),
        PipelineSMAAEdgeDetection::targetAccessMask(),
        PipelineSMAAEdgeDetection::targetLayout()
    );

    _edgeDetectionPipeline->cmdRender(
        commandBuffer,
        input,
        depth,
        params,
        edges.imageView()
    );

    // ------------------------------------------------------------------------
    // 2. Blending weight calculation
    // ------------------------------------------------------------------------
    edges.cmdBarrierTransition(
        commandBuffer,
        PipelineSMAABlendingWeight::inputStageMask(),
        PipelineSMAABlendingWeight::inputAccessMask(),
        PipelineSMAABlendingWeight::inputLayout()
    );

    blend.cmdBarrierTransition(
        commandBuffer,
        PipelineSMAABlendingWeight::targetStageMask(),
        PipelineSMAABlendingWeight::targetAccessMask(),
        PipelineSMAABlendingWeight::targetLayout()
    );

    _blendingWeightPipeline->cmdRender(
        commandBuffer,
        internalResources.edgesSource(),
        internalResources.areaSource(),
        internalResources.searchSource(),
        params,
        blend.imageView()
    );

    // ------------------------------------------------------------------------
    // 3. Neighborhood blending
    // ------------------------------------------------------------------------
    blend.cmdBarrierTransition(
        commandBuffer,
        PipelineSMAANeighborhoodBlending::inputStageMask(),
        PipelineSMAANeighborhoodBlending::inputAccessMask(),
        PipelineSMAANeighborhoodBlending::inputLayout()
    );

    _neighborhoodBlendingPipeline->cmdRender(
        commandBuffer,
        input,
        internalResources.blendSource(),
        target
    );
}


// ----------------------------------------------------------------------------
// Internal resources for SMAA effect
// ----------------------------------------------------------------------------

SMAAResources::SMAAResources(
    const GPU::Device& device,
    const GPU::DescriptorPool& descriptorPool)
    : _device(device)
{
    // Bilinear sampler: edges, blending weights and area textures
    // rely on bilinear filtering to fetch multiple values at once
    const VkSamplerCreateInfo samplerLinearCreateInfo = {
        VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, nullptr, 0,  // sType, pNext, flags
        VK_FILTER_LINEAR, VK_FILTER_LINEAR,                 // magFilter, minFilter
        VK_SAMPLER_MIPMAP_MODE_NEAREST,                     // mipmapMode
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,              // addressModeU
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,              // addressModeV
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,              // addressModeW
        0.f,                                                // mipLodBias
        VK_FALSE,                                           // anisotropyEnable
        0.f,                                                // maxAnisotropy
        VK_FALSE,                                           // compareEnable
        VK_COMPARE_OP_ALWAYS,                               // compareOp
        0.f,                                                // minLod
        0.f,                                                // maxLod
        VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK,            // borderColor
        VK_FALSE                                            // unnormalizedCoordinates
    };

    VK_THROW_IF_FAILED(vkCreateSampler(_device.device(), &samplerLinearCreateInfo, nullptr, &_samplerLinear));

    // Point sampler: search texture
    VkSamplerCreateInfo samplerPointCreateInfo = samplerLinearCreateInfo;
    samplerPointCreateInfo.magFilter = VK_FILTER_NEAREST;
    samplerPointCreateInfo.minFilter = VK_FILTER_NEAREST;

    VK_THROW_IF_FAILED(vkCreateSampler(_device.device(), &samplerPointCreateInfo, nullptr, &_samplerPoint));

    // Descriptor sets
    _edgesDescriptor     = new DescriptorSetCombinedImageSampler(_device, descriptorPool, EDGES_STAGE_FLAGS);
    _blendDescriptor     = new DescriptorSetCombinedImageSampler(_device, descriptorPool, BLEND_STAGE_FLAGS);
    _areaTexDescriptor   = new DescriptorSetCombinedImageSampler(_device, descriptorPool, AREA_STAGE_FLAGS);
    _searchTexDescriptor = new DescriptorSetCombinedImageSampler(_device, descriptorPool, SEARCH_STAGE_FLAGS);

    // Lookup textures
    _areaTex = new GPU::Image(
        _device,
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | DescriptorSetCombinedImageSampler::imageUsage(),
        VK_FORMAT_R8G8_UNORM,
        AREATEX_WIDTH, AREATEX_HEIGHT
    );

    _searchTex = new GPU::Image(
        _device,
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | DescriptorSetCombinedImageSampler::imageUsage(),
        VK_FORMAT_R8_UNORM,
        SEARCHTEX_WIDTH, SEARCHTEX_HEIGHT
    );

    _areaTexDescriptor  ->update(_samplerLinear, *_areaTex);
    _searchTexDescriptor->update(_samplerPoint,  *_searchTex);

    // Staging buffers for the lookup textures
    _areaTexStaging = new GPU::Buffer(
        _device,
        sizeof(areaTexBytes),
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    _areaTexStaging->bind();
    std::memcpy(_areaTexStaging->mappedMemory(), areaTexBytes, sizeof(areaTexBytes));
    _areaTexStaging->unbind();

    _searchTexStaging = new GPU::Buffer(
        _device,
        sizeof(searchTexBytes),
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    _searchTexStaging->bind();
    std::memcpy(_searchTexStaging->mappedMemory(), searchTexBytes, sizeof(searchTexBytes));
    _searchTexStaging->unbind();
}


SMAAResources::~SMAAResources()
{
    destroyImages();

    delete _areaTex;
    delete _searchTex;

    delete _areaTexStaging;
    delete _searchTexStaging;

    delete _edgesDescriptor;
    delete _blendDescriptor;
    delete _areaTexDescriptor;
    delete _searchTexDescriptor;

    vkDestroySampler(_device.device(), _samplerLinear, nullptr);
    vkDestroySampler(_device.device(), _samplerPoint, nullptr);
}


void SMAAResources::resize(uint32_t width, uint32_t height)
{
    destroyImages();
    createImages(width, height);
}


void SMAAResources::cmdUploadLookupTextures(VkCommandBuffer commandBuffer)
{
    if (_lookupTexturesUploaded) {
        return;
    }

    cmdUploadLookupTexture(commandBuffer, *_areaTexStaging, *_areaTex);
    cmdUploadLookupTexture(commandBuffer, *_searchTexStaging, *_searchTex);

    _lookupTexturesUploaded = true;
}


std::vector<std::vector<VkDescriptorSetLayoutBinding>> SMAAResources::layoutBindings()
{
    return {
        DescriptorSetCombinedImageSampler::layoutBindings(EDGES_STAGE_FLAGS),
        DescriptorSetCombinedImageSampler::layoutBindings(BLEND_STAGE_FLAGS),
        DescriptorSetCombinedImageSampler::layoutBindings(AREA_STAGE_FLAGS),
        DescriptorSetCombinedImageSampler::layoutBindings(SEARCH_STAGE_FLAGS)
    };
}


void SMAAResources::createImages(uint32_t width, uint32_t height)
{
    _edgesImage = new GPU::Image(
        _device,
        PipelineSMAAEdgeDetection::targetUsage() | _edgesDescriptor->imageUsage(),
        PipelineSMAAEdgeDetection::outputFormat(),
        width, height
    );

    _blendImage = new GPU::Image(
        _device,
        PipelineSMAABlendingWeight::targetUsage() | _blendDescriptor->imageUsage(),
        PipelineSMAABlendingWeight::outputFormat(),
        width, height
    );

    _edgesDescriptor->update(_samplerLinear, *_edgesImage);
    _blendDescriptor->update(_samplerLinear, *_blendImage);
}


void SMAAResources::destroyImages()
{
    delete _edgesImage;
    _edgesImage = nullptr;

    delete _blendImage;
    _blendImage = nullptr;
}


void SMAAResources::cmdUploadLookupTexture(
    VkCommandBuffer commandBuffer,
    const GPU::Buffer& staging,
    GPU::Image& texture)
{
    texture.cmdBarrierTransition(
        commandBuffer,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
    );

    const VkBufferImageCopy copyRegion = {
        0,                                              // bufferOffset
        0,                                              // bufferRowLength (tightly packed)
        0,                                              // bufferImageHeight (tightly packed)
        { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },         // imageSubresource
        { 0, 0, 0 },                                    // imageOffset
        { texture.width(), texture.height(), 1 }        // imageExtent
    };

    vkCmdCopyBufferToImage(
        commandBuffer,
        staging.buffer(),
        texture.image(),
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        1,
        &copyRegion
    );

    texture.cmdBarrierTransition(
        commandBuffer,
        PipelineSMAABlendingWeight::inputStageMask(),
        PipelineSMAABlendingWeight::inputAccessMask(),
        PipelineSMAABlendingWeight::inputLayout()
    );
}
