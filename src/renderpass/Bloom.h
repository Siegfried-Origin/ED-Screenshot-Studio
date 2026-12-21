#pragma once

#include <renderpass/IRenderPass.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>

#include <pipeline/bloom/PipelineBloomDownscale.h>
#include <pipeline/bloom/PipelineBloomUpscale.h>

#include <vkutils/DescriptorPool.h>
#include <vkutils/Device.h>
#include <vkutils/Image.h>
#include <vkutils/PipelineCache.h>

#include <array>
#include <cstdint>
#include <vector>


// ----------------------------------------------------------------------------
// Internal resources for Bloom effect
// -----------------------------------
// Used within a frame in flight when performing the bloom effect
// containing the downscaled / upscaled variants
// ----------------------------------------------------------------------------

class BloomResources
{
public:
    BloomResources(
        const GPU::Device& device,
        const GPU::DescriptorPool& descriptorPool,
        VkFormat outputFormat,
        uint32_t bloomSteps = 5
    );

    virtual ~BloomResources();

    virtual void resize(uint32_t width, uint32_t height);

    VkImage downscaledImage() const;
    VkImageView downscaledImageView(uint32_t step) const;
    
    const DescriptorSetCombinedImageSampler& downscaledSource(uint32_t step) const;
    VkImageView downscaledTarget(uint32_t step) const;

    const DescriptorSetCombinedImageSampler& upscaledSource(uint32_t step) const;
    VkImageView upscaledTarget(uint32_t step) const;

    static std::vector<std::vector<VkDescriptorSetLayoutBinding>> layoutBindings(uint32_t nSteps);

    VkImageLayout layout() const { return _imageLayout; }
    void setLayout(VkImageLayout layout) { _imageLayout = layout; }

private:
    void createImage(uint32_t width, uint32_t height);
    void destroyImage();

    const GPU::Device& _device;

    VkFormat _format;
    uint32_t _nSteps;

    VkSampler _sampler = VK_NULL_HANDLE;

    VkImage _imageDownscaled = VK_NULL_HANDLE;
    VkDeviceMemory _imageDownscaledMemory = VK_NULL_HANDLE;
    std::vector<VkImageView> _downscaledImageViews;

    VkImageLayout _imageLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    std::vector<DescriptorSetCombinedImageSampler*> _descriptorSets;
};


// ----------------------------------------------------------------------------
// Bloom effect
// ------------
// Fast iterative Gaussian filtering on the image using series of downscales
// and upscales.
// See: https://www.iryoku.com/next-generation-post-processing-in-call-of-duty-advanced-warfare/
// ----------------------------------------------------------------------------

class Bloom: public IRenderPass
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        N_PARAMS
    };

    Bloom(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat outputFormat,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags,
        uint32_t bloomSteps = 5,
        bool karisAverage = true    // Limits the isolated bright pixels
    );

    virtual ~Bloom();

    virtual void resize(uint32_t width, uint32_t height);

    // The sampler used for the input image must be bilinear.
    // The internal resources must have the same number of steps
    // than the `bloomSteps` parameter specified in the effect.
    virtual void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        BloomResources& internalResources,
        VkImageView target
    ) const;

    static constexpr VkPipelineStageFlags inputStageMask()
    {
        return PipelineBloomDownscale::inputStageMask();
    }

    static constexpr VkAccessFlags inputAccessMask()
    {
        return PipelineBloomDownscale::inputAccessMask();
    }

    static constexpr VkImageLayout inputLayout()
    {
        return PipelineBloomDownscale::inputLayout();
    }

    static constexpr VkPipelineStageFlags targetStageMask()
    {
        return PipelineBloomUpscale::targetStageMask();
    }
    
    static constexpr VkAccessFlags targetAccessMask()
    {
        return PipelineBloomUpscale::targetAccessMask();
    }
    
    static constexpr VkImageLayout targetLayout()
    {
        return PipelineBloomUpscale::targetLayout();
    }

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_IMAGE: return PipelineBloomDownscale::stageFlagsForParam(PipelineBloomDownscale::INPUT_IMAGE);
            default: return 0;
        }
    }

    static constexpr VkImageUsageFlags targetUsage()
    {
        return PipelineBloomUpscale::targetUsage();
    }

private:
    uint32_t _nMaxSteps = 0;
    uint32_t _nSteps = 0;
    VkFormat _format;

    std::vector<PipelineBloomDownscale*> _downscalePipelines;
    std::vector<PipelineBloomUpscale*> _upscalePipelines;
};