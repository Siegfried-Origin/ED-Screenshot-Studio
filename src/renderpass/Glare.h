#pragma once

#include <renderpass/Bloom.h>
#include <renderpass/IRenderPass.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetStorageImage.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <pipeline/lens/PipelineGlarePrepare.h>
#include <pipeline/lens/PipelineGlareStreak.h>
#include <pipeline/lens/PipelineLensComposite.h>

#include <vkutils/DescriptorPool.h>
#include <vkutils/Device.h>
#include <vkutils/Image.h>
#include <vkutils/PipelineCache.h>

#include <array>
#include <cstdint>
#include <vector>


// ----------------------------------------------------------------------------
// Internal resources and results of the glare effects
// ---------------------------------------------------
// Images at the processing resolution: light sources (with mip levels),
// intermediate streaks, diffraction spikes and halation.
// ----------------------------------------------------------------------------

class GlareResources
{
public:
    GlareResources(
        const GPU::Device& device,
        const GPU::DescriptorPool& descriptorPool,
        VkFormat format
    );

    virtual ~GlareResources();

    // Full resolution size of the image to process.
    virtual void resize(uint32_t width, uint32_t height);

    GPU::Image& sources()   const { return *_sources; }
    GPU::Image& spikes()    const { return *_spikes; }
    GPU::Image& halation()  const { return *_halation; }

    // Intermediate streaks, index in [0, 1].
    GPU::Image& streak(size_t index) const { return *_streaks[index]; }

    BloomResources& bloom() const { return *_bloom; }

    // Light sources, with all their mip levels or the first one only.
    const DescriptorSetCombinedImageSampler& sourcesSource()    const { return *_sourcesDescriptor; }
    const DescriptorSetCombinedImageSampler& bloomSource()      const { return *_bloomDescriptor; }

    const DescriptorSetCombinedImageSampler& streakSource(size_t index) const { return *_streaksDescriptors[index]; }
    const DescriptorSetCombinedImageSampler& spikesSource()     const { return *_spikesDescriptor; }
    const DescriptorSetCombinedImageSampler& halationSource()   const { return *_halationDescriptor; }

    const DescriptorSetStorageImage& streakTarget(size_t index) const { return *_streaksTargets[index]; }
    const DescriptorSetStorageImage& spikesTarget()             const { return *_spikesTarget; }

    static std::vector<std::vector<VkDescriptorSetLayoutBinding>> layoutBindings();

private:
    void createImages(uint32_t width, uint32_t height);
    void destroyImages();

    const GPU::Device& _device;

    VkFormat _format;

    VkSampler _sampler = VK_NULL_HANDLE;

    GPU::Image* _sources    = nullptr;
    GPU::Image* _spikes     = nullptr;
    GPU::Image* _halation   = nullptr;
    std::array<GPU::Image*, 2> _streaks = { nullptr };

    BloomResources* _bloom  = nullptr;

    DescriptorSetCombinedImageSampler* _sourcesDescriptor   = nullptr;
    DescriptorSetCombinedImageSampler* _bloomDescriptor     = nullptr;
    DescriptorSetCombinedImageSampler* _spikesDescriptor    = nullptr;
    DescriptorSetCombinedImageSampler* _halationDescriptor  = nullptr;
    std::array<DescriptorSetCombinedImageSampler*, 2> _streaksDescriptors = { nullptr };

    DescriptorSetStorageImage* _spikesTarget = nullptr;
    std::array<DescriptorSetStorageImage*, 2> _streaksTargets = { nullptr };
};


// ----------------------------------------------------------------------------
// Glare effects
// -------------
// Light spread by the lens and the film around the light sources, at a reduced
// resolution:
// - diffraction spikes: each straight edge of the aperture diffracts the light
//   in both directions of its normal. An aperture with an even number of
//   blades gives as many spikes, whose opposite edges overlap, an odd number
//   gives twice as many, fainter spikes. Curved blades weaken them, a circular
//   aperture has none. The length grows with the wavelength;
// - halation: light going through the film, reflected by its back.
// The results are composited by PipelineLensComposite.
// ----------------------------------------------------------------------------

class Glare : public IRenderPass
{
public:
    enum Params
    {
        INPUT_IMAGE = 0,
        LENS_PARAMS,
        N_PARAMS
    };

    // Diffraction spikes, from the shape of the aperture (see
    // DepthOfFieldParams).
    struct Spikes
    {
        int bladeCount          = 0;
        float bladeRotation     = 0.0f;     // Radians
        float bladeCurvature    = 0.0f;     // In [0, 1]
        float length            = 0.5f;     // In [0, 1]
    };

    Glare(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat format,
        const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags
    );

    virtual ~Glare();

    virtual void resize(uint32_t width, uint32_t height);

    // Renders the spikes and the halation images of the resources. A null
    // spikes skips them. The internal resources must have been resized to the
    // same size.
    virtual void cmdRender(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        const DescriptorSetUniformBuffer& lensParams,
        GlareResources& internalResources,
        const Spikes* spikes,
        bool halation
    ) const;

    // Ratio between the full and the processing resolutions (power of 2). The
    // processing resolution is limited: the effects keep the same relative
    // size, and their cost does not grow with the image.
    static uint32_t downscale(uint32_t width, uint32_t height);

    static constexpr VkPipelineStageFlags inputStageMask()  { return PipelineGlarePrepare::inputStageMask(); }
    static constexpr VkAccessFlags inputAccessMask()        { return PipelineGlarePrepare::inputAccessMask(); }
    static constexpr VkImageLayout inputLayout()            { return PipelineGlarePrepare::inputLayout(); }

    static constexpr VkShaderStageFlags stageFlagsForParam(Params param)
    {
        switch (param) {
            case INPUT_IMAGE:   return PipelineGlarePrepare::stageFlagsForParam(PipelineGlarePrepare::INPUT_IMAGE);
            case LENS_PARAMS:   return PipelineGlarePrepare::stageFlagsForParam(PipelineGlarePrepare::LENS_PARAMS);
            default:            return 0;
        }
    }

    // Stage flags of the internal images descriptors.
    static constexpr VkShaderStageFlags internalStageFlags()
    {
        return PipelineGlareStreak::stageFlagsForParam(PipelineGlareStreak::INPUT_IMAGE)
            | PipelineGlareStreak::stageFlagsForParam(PipelineGlareStreak::TARGET)
            | Bloom::stageFlagsForParam(Bloom::INPUT_IMAGE)
            | PipelineLensComposite::stageFlagsForParam(PipelineLensComposite::INPUT_SPIKES)
            | PipelineLensComposite::stageFlagsForParam(PipelineLensComposite::INPUT_HALATION);
    }

    static constexpr uint32_t HALATION_STEPS = 5;

private:
    void cmdRenderSpikes(
        VkCommandBuffer commandBuffer,
        GlareResources& internalResources,
        const Spikes& spikes
    ) const;

    PipelineGlarePrepare*   _pipelinePrepare    = nullptr;
    PipelineGlareStreak*    _pipelineStreak     = nullptr;
    Bloom*                  _halationBloom      = nullptr;
};
