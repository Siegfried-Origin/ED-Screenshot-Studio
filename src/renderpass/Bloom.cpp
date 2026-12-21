#include <renderpass/Bloom.h>

#include <vkutils/util.h>

#include <cassert>
#include <cmath>


Bloom::Bloom(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    VkFormat outputFormat,
    const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags,
    uint32_t bloomSteps,
    bool karisAverage)
    : IRenderPass(device, pipelineCache)
    , _nMaxSteps(bloomSteps)
    , _format(outputFormat)
    , _downscalePipelines(bloomSteps, nullptr)
    , _upscalePipelines(bloomSteps, nullptr)
{
    const std::array<VkShaderStageFlags, PipelineBloomDownscale::N_PARAMS> internalStageFlags = {
        PipelineBloomDownscale::stageFlagsForParam(PipelineBloomDownscale::INPUT_IMAGE) |
        PipelineBloomUpscale::stageFlagsForParam(PipelineBloomUpscale::INPUT_IMAGE)
    };

    for (size_t iStep = 0; iStep < _nMaxSteps; iStep++) {
        _downscalePipelines[iStep] = new PipelineBloomDownscale(
            _device,
            _pipelineCache,
            outputFormat,
            (iStep == 0) ? stageFlags : internalStageFlags,
            karisAverage && iStep == 0    // Enable Karies average on first step
        );

        _upscalePipelines[iStep] = new PipelineBloomUpscale(
            _device,
            _pipelineCache,
            outputFormat,
            { Bloom::stageFlagsForParam(Bloom::INPUT_IMAGE) }
        );
    }
}


Bloom::~Bloom()
{
    for (PipelineBloomUpscale* pipeline : _upscalePipelines) {
        delete pipeline;
    }

    for (PipelineBloomDownscale* pipeline : _downscalePipelines) {
        delete pipeline;
    }
}


void Bloom::resize(uint32_t width, uint32_t height)
{
    _nSteps = std::min(_nMaxSteps, (uint32_t)std::min(std::log2(width), std::log2(height)));

    for (size_t iStep = 0; iStep < _nSteps; iStep++) {
        _downscalePipelines[iStep]->resize(width >> (iStep + 1), height >> (iStep + 1));
        _upscalePipelines[iStep]->resize(width >> iStep, height >> iStep);
    }
}


void Bloom::cmdRender(
    VkCommandBuffer commandBuffer,
    const DescriptorSetCombinedImageSampler& input,
    BloomResources& internalResources,
    VkImageView target) const
{
    // Track barrier states
    VkImageMemoryBarrier barrierDownscaledImageAllMips = {
        VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr,
        VK_ACCESS_NONE,                                 // srcAccessMask
        VK_ACCESS_NONE,                                 // dstAccesMask
        internalResources.layout(),                     // oldLayout
        internalResources.layout(),                     // newLayout
        VK_QUEUE_FAMILY_IGNORED,                        // srcQueueFamilyIndex
        VK_QUEUE_FAMILY_IGNORED,                        // dstQueueFamilyIndex
        internalResources.downscaledImage(),            // image
        {                                               // imageSubresourceRange
            VK_IMAGE_ASPECT_COLOR_BIT,                  // aspect
            0,                                          // mipLevel
            _nSteps,                                    // levelCount
            0,                                          // baseArrayLayer
            1,                                          // layerCount
        }
    };

    // ------------------------------------------------------------------------
    // Downscales
    // ------------------------------------------------------------------------

    // Barrier in
    // Undef -> Attachment for all MIPs
    barrierDownscaledImageAllMips.dstAccessMask = _downscalePipelines[0]->targetAccessMask();
    barrierDownscaledImageAllMips.newLayout     = _downscalePipelines[0]->targetLayout();

    vkCmdPipelineBarrier(
        commandBuffer,                                  // commandBuffer
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,              // srcStageMask
        _downscalePipelines[0]->targetStageMask(),      // dstStageMask
        0,                                              // dependencyFlags
        0, nullptr,                                     // pMemoryBarriers
        0, nullptr,                                     // pBufferMemoryBarriers
        1, &barrierDownscaledImageAllMips               // pImageMemoryBarriers
    );

    for (int iStep = 0; iStep < _nSteps; iStep++) {
        // Set the source image
        const DescriptorSetCombinedImageSampler& src =
            (iStep == 0)
            ? input
            : internalResources.downscaledSource(iStep);

        _downscalePipelines[iStep]->cmdRender(
            commandBuffer,
            src,
            internalResources.downscaledTarget(iStep)
        );

        // Prepare layout for next step
        // Attachment -> read
        VkImageMemoryBarrier barrierDownscaledImageOneMip = barrierDownscaledImageAllMips;
        imageBarrierDstToSrcFields(barrierDownscaledImageOneMip);

        barrierDownscaledImageOneMip.subresourceRange.baseMipLevel = iStep;
        barrierDownscaledImageOneMip.subresourceRange.levelCount   = 1;

        barrierDownscaledImageOneMip.dstAccessMask  = _downscalePipelines[0]->inputAccessMask();
        barrierDownscaledImageOneMip.newLayout      = _downscalePipelines[0]->inputLayout();

        vkCmdPipelineBarrier(
            commandBuffer,                                  // commandBuffer
            _downscalePipelines[0]->targetStageMask(),      // srcStageMask
            _downscalePipelines[0]->inputStageMask(),       // dstStageMask
            0,                                              // dependencyFlags
            0, nullptr,                                     // pMemoryBarriers
            0, nullptr,                                     // pBufferMemoryBarriers
            1, &barrierDownscaledImageOneMip                // pImageMemoryBarriers
        );
    }

    // ------------------------------------------------------------------------
    // Upscales & Add
    // ------------------------------------------------------------------------

    // Barrier in
    // Read -> attachement except for the lower MIP: it is already in READ
    barrierDownscaledImageAllMips.subresourceRange.baseMipLevel = 0;
    barrierDownscaledImageAllMips.subresourceRange.levelCount   = _nSteps - 1;

    barrierDownscaledImageAllMips.srcAccessMask = _downscalePipelines[0]->inputAccessMask();
    barrierDownscaledImageAllMips.oldLayout     = _downscalePipelines[0]->inputLayout();

    barrierDownscaledImageAllMips.dstAccessMask = _upscalePipelines[0]->targetAccessMask();
    barrierDownscaledImageAllMips.newLayout     = _upscalePipelines[0]->targetLayout();

    // With a single step, the only MIP is the lower one: nothing to transition
    if (_nSteps > 1) {
        vkCmdPipelineBarrier(
            commandBuffer,                                  // commandBuffer
            _downscalePipelines[0]->inputStageMask(),       // srcStageMask
            _upscalePipelines[0]->targetStageMask(),        // dstStageMask
            0,                                              // dependencyFlags
            0, nullptr,                                     // pMemoryBarriers
            0, nullptr,                                     // pBufferMemoryBarriers
            1, &barrierDownscaledImageAllMips               // pImageMemoryBarriers
        );
    }

    for (int iStep = _nSteps - 1; iStep >= 0; iStep--) {
        const VkImageView dst =
            (iStep > 0)
            ? internalResources.upscaledTarget(iStep)
            : target;

        _upscalePipelines[iStep]->cmdRender(
            commandBuffer,
            internalResources.upscaledSource(iStep),
            dst,
            (iStep != 0) // blend with previous mip level if not the last step
        );

        if (iStep > 0) {
            // Barrier out
            VkImageMemoryBarrier barrierDownscaledImageOneMip = barrierDownscaledImageAllMips;
            barrierDownscaledImageOneMip.subresourceRange.baseMipLevel = iStep - 1;
            barrierDownscaledImageOneMip.subresourceRange.levelCount = 1;
            imageBarrierDstToSrcFields(barrierDownscaledImageOneMip);

            barrierDownscaledImageOneMip.dstAccessMask  = _upscalePipelines[0]->inputAccessMask();
            barrierDownscaledImageOneMip.newLayout      = _upscalePipelines[0]->inputLayout();

            vkCmdPipelineBarrier(
                commandBuffer,                                  // commandBuffer
                _upscalePipelines[0]->targetStageMask(),        // srcStageMask
                _upscalePipelines[0]->inputStageMask(),         // dstStageMask
                0,                                              // dependencyFlags
                0, nullptr,                                     // pMemoryBarriers
                0, nullptr,                                     // pBufferMemoryBarriers
                1, &barrierDownscaledImageOneMip                // pImageMemoryBarriers
            );
        }
    }

    internalResources.setLayout(_upscalePipelines[0]->inputLayout());
}


// ----------------------------------------------------------------------------
// Internal resources for Bloom effect
// ----------------------------------------------------------------------------

BloomResources::BloomResources(
    const GPU::Device& device,
    const GPU::DescriptorPool& descriptorPool,
    VkFormat outputFormat,
    uint32_t bloomSteps)
    : _device(device)
    , _format(outputFormat)
    , _nSteps(bloomSteps)
{
    const VkSamplerCreateInfo samplerCreateInfo = {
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

    VK_THROW_IF_FAILED(vkCreateSampler(_device.device(), &samplerCreateInfo, nullptr, &_sampler));

    // Create a descriptor set for each downscaled image
    _descriptorSets.resize(_nSteps);

    for (size_t i = 0; i < _descriptorSets.size(); i++) {
        _descriptorSets[i] = new DescriptorSetCombinedImageSampler(
            _device,
            descriptorPool,
            PipelineBloomDownscale::stageFlagsForParam(PipelineBloomDownscale::INPUT_IMAGE) |
            PipelineBloomUpscale::stageFlagsForParam(PipelineBloomUpscale::INPUT_IMAGE)
        );
    }
}


BloomResources::~BloomResources()
{
    destroyImage();

    vkDestroySampler(_device.device(), _sampler, nullptr);

    for (DescriptorSetCombinedImageSampler* desc : _descriptorSets) {
        delete desc;
    }
}


void BloomResources::resize(uint32_t width, uint32_t height)
{
    destroyImage();
    createImage(width, height);
}


std::vector<std::vector<VkDescriptorSetLayoutBinding>> BloomResources::layoutBindings(uint32_t nSteps)
{
    return std::vector<std::vector<VkDescriptorSetLayoutBinding>>(
        nSteps,
        DescriptorSetCombinedImageSampler::layoutBindings(VK_SHADER_STAGE_FRAGMENT_BIT, 1)
    );
}


VkImage BloomResources::downscaledImage() const
{
    return _imageDownscaled;
}


VkImageView BloomResources::downscaledImageView(uint32_t step) const
{
    return _downscaledImageViews[step];
}


const DescriptorSetCombinedImageSampler& BloomResources::downscaledSource(uint32_t step) const
{
    assert(step > 0);
    return *_descriptorSets[step - 1];
}


VkImageView BloomResources::downscaledTarget(uint32_t step) const
{
    return _downscaledImageViews[step];
}


const DescriptorSetCombinedImageSampler& BloomResources::upscaledSource(uint32_t step) const
{
    return *_descriptorSets[step];
}


VkImageView BloomResources::upscaledTarget(uint32_t step) const
{
    assert(step > 0);
    return _downscaledImageViews[step - 1];
}


void BloomResources::createImage(uint32_t width, uint32_t height)
{
    const uint32_t nMips = std::min(_nSteps, (uint32_t)std::min(std::log2(width), std::log2(height)));

    const VkExtent3D extent = { width >> 1, height >> 1, 1 };

    const VkImageCreateInfo imageCreateInfo = {
        VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, nullptr,                       // sType, pNext
        0u,                                                                 // flags
        VK_IMAGE_TYPE_2D,                                                   // imageType
        _format,                                                            // format
        extent,                                                             // extent
        nMips, 1,                                                           // mipLevels, arrayLayers
        VK_SAMPLE_COUNT_1_BIT,                                              // samples
        VK_IMAGE_TILING_OPTIMAL,                                            // tiling
        PipelineBloomDownscale::targetUsage() | PipelineBloomUpscale::targetUsage() | _descriptorSets[0]->imageUsage(),   // usage
        VK_SHARING_MODE_EXCLUSIVE,                                          // sharingMode
        0, nullptr,                                                         // queueFamilyIndices
        VK_IMAGE_LAYOUT_UNDEFINED
    };

    VK_THROW_IF_FAILED(vkCreateImage(_device.device(), &imageCreateInfo, nullptr, &_imageDownscaled));

    VkMemoryRequirements memoryRequirements;
    vkGetImageMemoryRequirements(_device.device(), _imageDownscaled, &memoryRequirements);

    const VkMemoryAllocateInfo memoryAllocateInfo = {
        VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, 0,
        memoryRequirements.size,
        chooseMemoryTypeFromFlags(_device.physicalDevice(), memoryRequirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)
    };

    VK_THROW_IF_FAILED(vkAllocateMemory(_device.device(), &memoryAllocateInfo, nullptr, &_imageDownscaledMemory));
    VK_THROW_IF_FAILED(vkBindImageMemory(_device.device(), _imageDownscaled, _imageDownscaledMemory, 0));

    _downscaledImageViews.resize(nMips);

    for (uint32_t iMip = 0; iMip < nMips; iMip++) {
        const VkImageViewCreateInfo imageViewCreateInfo = {
            VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, nullptr, 0,           // sType, pNext, flags
            _imageDownscaled,                                               // image
            VK_IMAGE_VIEW_TYPE_2D,                                          // viewType
            _format,                                                        // format
            // Components
            {
                VK_COMPONENT_SWIZZLE_IDENTITY,
                VK_COMPONENT_SWIZZLE_IDENTITY,
                VK_COMPONENT_SWIZZLE_IDENTITY,
                VK_COMPONENT_SWIZZLE_IDENTITY,
            },
            // subresourceRange
            {
                VK_IMAGE_ASPECT_COLOR_BIT,  // aspectMask
                iMip, 1,                    // baseMipLevel, levelCount
                0, 1                        // baseArrayLayer, layerCount
            }
        };

        VK_THROW_IF_FAILED(vkCreateImageView(_device.device(), &imageViewCreateInfo, nullptr, &_downscaledImageViews[iMip]));

        _descriptorSets[iMip]->update(
            _sampler,
            _downscaledImageViews[iMip]
        );
    }

    _imageLayout = VK_IMAGE_LAYOUT_UNDEFINED;
}


void BloomResources::destroyImage()
{
    for (VkImageView imageView : _downscaledImageViews) {
        vkDestroyImageView(_device.device(), imageView, nullptr);
    }

    _downscaledImageViews.clear();

    vkFreeMemory(_device.device(), _imageDownscaledMemory, nullptr);
    vkDestroyImage(_device.device(), _imageDownscaled, nullptr);
}


