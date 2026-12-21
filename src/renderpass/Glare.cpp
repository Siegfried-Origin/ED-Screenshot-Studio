#include <renderpass/Glare.h>

#include <vkutils/util.h>

#include <algorithm>
#include <cmath>


namespace {

constexpr float PI = 3.14159265358979f;

// The processing resolution is the largest power of 2 fraction of the full
// resolution whose largest side does not exceed this size.
constexpr uint32_t GLARE_MAX_PROCESSING_SIZE = 2048;

// Passes of a streak: it covers GLARE_STREAK_SAMPLES ^ STREAK_PASSES pixels.
constexpr int STREAK_PASSES = 4;

// Longest streak: distance over which the light is divided by e, as a fraction
// of the largest side of the image. The light left at the end of the passes
// cannot be seen.
constexpr float STREAK_MAX_LENGTH_RATIO = 0.015f;

// Length of the diffraction of the red, green and blue lights, proportional to
// their wavelength.
constexpr std::array<float, 3> WAVELENGTH_SCALES = { 1.15f, 1.0f, 0.85f };

} // namespace


Glare::Glare(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    VkFormat format,
    const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags)
    : IRenderPass(device, pipelineCache)
{
    const VkShaderStageFlags internalFlags = internalStageFlags();

    _pipelinePrepare = new PipelineGlarePrepare(
        _device,
        _pipelineCache,
        format,
        { stageFlags[INPUT_IMAGE], stageFlags[LENS_PARAMS] }
    );

    _pipelineStreak = new PipelineGlareStreak(
        _device,
        _pipelineCache,
        { internalFlags, internalFlags }
    );

    // The brightest pixels are the ones which make the halation: do not limit
    // them.
    _halationBloom = new Bloom(
        _device,
        _pipelineCache,
        format,
        { internalFlags },
        HALATION_STEPS,
        false
    );
}


Glare::~Glare()
{
    delete _pipelinePrepare;
    delete _pipelineStreak;
    delete _halationBloom;
}


void Glare::resize(uint32_t width, uint32_t height)
{
    const uint32_t factor = downscale(width, height);

    const uint32_t processingWidth  = (width  + factor - 1) / factor;
    const uint32_t processingHeight = (height + factor - 1) / factor;

    _pipelinePrepare->resize(processingWidth, processingHeight);
    _halationBloom  ->resize(processingWidth, processingHeight);
}


uint32_t Glare::downscale(uint32_t width, uint32_t height)
{
    const uint32_t size = std::max(width, height);

    uint32_t factor = 1;

    while (size / factor > GLARE_MAX_PROCESSING_SIZE) {
        factor *= 2;
    }

    return factor;
}


void Glare::cmdRender(
    VkCommandBuffer commandBuffer,
    const DescriptorSetCombinedImageSampler& input,
    const DescriptorSetUniformBuffer& lensParams,
    GlareResources& internalResources,
    const Spikes* spikes,
    bool halation) const
{
    // Light sources
    GPU::Image& sources = internalResources.sources();

    sources.cmdBarrierTransition(
        commandBuffer,
        PipelineGlarePrepare::targetStageMask(),
        PipelineGlarePrepare::targetAccessMask(),
        PipelineGlarePrepare::targetLayout()
    );

    _pipelinePrepare->cmdRender(commandBuffer, input, lensParams, sources.targetView());

    sources.cmdGenerateMipmaps(commandBuffer);

    sources.cmdBarrierTransition(
        commandBuffer,
        PipelineGlareStreak::inputStageMask() | Bloom::inputStageMask(),
        VK_ACCESS_SHADER_READ_BIT,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
    );

    if (spikes) {
        cmdRenderSpikes(commandBuffer, internalResources, *spikes);
    }

    if (halation) {
        GPU::Image& target = internalResources.halation();

        target.cmdBarrierTransition(
            commandBuffer,
            Bloom::targetStageMask(),
            Bloom::targetAccessMask(),
            Bloom::targetLayout()
        );

        _halationBloom->cmdRender(
            commandBuffer,
            internalResources.bloomSource(),
            internalResources.bloom(),
            target.imageView()
        );
    }
}


void Glare::cmdRenderSpikes(
    VkCommandBuffer commandBuffer,
    GlareResources& internalResources,
    const Spikes& spikes) const
{
    const uint32_t width  = internalResources.spikes().width();
    const uint32_t height = internalResources.spikes().height();

    // The spikes are along the normals of the edges, in both directions. With
    // an even number of blades, the ones of opposite edges overlap.
    const bool overlap = (spikes.bladeCount % 2) == 0;
    const int spikeCount = overlap ? spikes.bladeCount : 2 * spikes.bladeCount;
    const float firstAngle = spikes.bladeRotation + PI / (float)spikes.bladeCount;

    const float length = std::max(spikes.length * STREAK_MAX_LENGTH_RATIO * (float)std::max(width, height), 1.0f);

    GlareStreakParams params = {};

    for (int c = 0; c < 3; ++c) {
        params.decayIntensity[c] = std::exp(-1.0f / (length * WAVELENGTH_SCALES[c]));
    }

    for (int iSpike = 0; iSpike < spikeCount; ++iSpike) {
        const float angle = firstAngle + 2.0f * PI * (float)iSpike / (float)spikeCount;

        params.direction = vec2(std::cos(angle), std::sin(angle));
        params.spacing = 1.0f;

        const DescriptorSetCombinedImageSampler* src = &internalResources.sourcesSource();

        for (int iPass = 0; iPass < STREAK_PASSES; ++iPass) {
            const bool lastPass = iPass == STREAK_PASSES - 1;
            const size_t iStreak = iPass % 2;

            GPU::Image& target = lastPass ? internalResources.spikes() : internalResources.streak(iStreak);

            params.firstPass = (iPass == 0) ? 1 : 0;
            params.accumulate = (lastPass && iSpike > 0) ? 1 : 0;
            params.decayIntensity.a = lastPass ? (overlap ? 1.0f : 0.5f) * (1.0f - spikes.bladeCurvature) : 1.0f;

            target.cmdBarrierTransition(
                commandBuffer,
                PipelineGlareStreak::targetStageMask(),
                PipelineGlareStreak::targetAccessMask(),
                PipelineGlareStreak::targetLayout()
            );

            _pipelineStreak->cmdDispatch(
                commandBuffer,
                *src,
                lastPass ? internalResources.spikesTarget() : internalResources.streakTarget(iStreak),
                params,
                width, height
            );

            if (!lastPass) {
                target.cmdBarrierTransition(
                    commandBuffer,
                    PipelineGlareStreak::inputStageMask(),
                    PipelineGlareStreak::inputAccessMask(),
                    PipelineGlareStreak::inputLayout()
                );

                src = &internalResources.streakSource(iStreak);
            }

            params.spacing *= (float)GLARE_STREAK_SAMPLES;
        }
    }
}


// ----------------------------------------------------------------------------
// Internal resources for the glare effects
// ----------------------------------------------------------------------------

GlareResources::GlareResources(
    const GPU::Device& device,
    const GPU::DescriptorPool& descriptorPool,
    VkFormat format)
    : _device(device)
    , _format(format)
{
    // Bilinear: the streaks are sampled between pixels and the composite
    // upscales the results.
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
        VK_LOD_CLAMP_NONE,                                  // maxLod
        VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK,            // borderColor
        VK_FALSE                                            // unnormalizedCoordinates
    };

    VK_THROW_IF_FAILED(vkCreateSampler(_device.device(), &samplerCreateInfo, nullptr, &_sampler));

    for (DescriptorSetCombinedImageSampler** descriptor : {
        &_sourcesDescriptor,
        &_bloomDescriptor,
        &_spikesDescriptor,
        &_halationDescriptor,
        &_streaksDescriptors[0],
        &_streaksDescriptors[1] }) {
        *descriptor = new DescriptorSetCombinedImageSampler(_device, descriptorPool, Glare::internalStageFlags());
    }

    for (DescriptorSetStorageImage** descriptor : { &_spikesTarget, &_streaksTargets[0], &_streaksTargets[1] }) {
        *descriptor = new DescriptorSetStorageImage(_device, descriptorPool, Glare::internalStageFlags());
    }

    _bloom = new BloomResources(_device, descriptorPool, _format, Glare::HALATION_STEPS);
}


GlareResources::~GlareResources()
{
    destroyImages();

    vkDestroySampler(_device.device(), _sampler, nullptr);

    delete _bloom;

    delete _sourcesDescriptor;
    delete _bloomDescriptor;
    delete _spikesDescriptor;
    delete _halationDescriptor;
    delete _spikesTarget;

    for (size_t i = 0; i < _streaks.size(); ++i) {
        delete _streaksDescriptors[i];
        delete _streaksTargets[i];
    }
}


void GlareResources::resize(uint32_t width, uint32_t height)
{
    destroyImages();
    createImages(width, height);
}


std::vector<std::vector<VkDescriptorSetLayoutBinding>> GlareResources::layoutBindings()
{
    std::vector<std::vector<VkDescriptorSetLayoutBinding>> bindings = BloomResources::layoutBindings(Glare::HALATION_STEPS);

    bindings.insert(
        bindings.end(),
        6,  // Sources, sources for the bloom, spikes, halation, 2 streaks
        DescriptorSetCombinedImageSampler::layoutBindings(Glare::internalStageFlags())
    );

    bindings.insert(
        bindings.end(),
        3,  // Spikes, 2 streaks
        DescriptorSetStorageImage::layoutBindings(Glare::internalStageFlags())
    );

    return bindings;
}


void GlareResources::createImages(uint32_t width, uint32_t height)
{
    const uint32_t factor = Glare::downscale(width, height);

    const uint32_t processingWidth  = (width  + factor - 1) / factor;
    const uint32_t processingHeight = (height + factor - 1) / factor;

    const VkImageUsageFlags sampledUsage = DescriptorSetCombinedImageSampler::imageUsage();
    const VkImageUsageFlags streakUsage = sampledUsage | PipelineGlareStreak::targetUsage();

    _sources = new GPU::Image(
        "GlareSources",
        _device,
        sampledUsage | PipelineGlarePrepare::targetUsage() | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
        _format,
        processingWidth, processingHeight,
        std::min((uint32_t)GLARE_SOURCE_MIPS, maxMipsForResolution(processingWidth, processingHeight))
    );

    _streaks[0] = new GPU::Image("GlareStreak0", _device, streakUsage, _format, processingWidth, processingHeight);
    _streaks[1] = new GPU::Image("GlareStreak1", _device, streakUsage, _format, processingWidth, processingHeight);
    _spikes     = new GPU::Image("GlareSpikes",  _device, streakUsage, _format, processingWidth, processingHeight);

    _halation   = new GPU::Image(
        "GlareHalation",
        _device,
        sampledUsage | Bloom::targetUsage(),
        _format,
        processingWidth, processingHeight
    );

    _sourcesDescriptor  ->update(_sampler, *_sources);
    _bloomDescriptor    ->update(_sampler, _sources->targetView());
    _spikesDescriptor   ->update(_sampler, *_spikes);
    _halationDescriptor ->update(_sampler, *_halation);
    _spikesTarget       ->update(*_spikes);

    for (size_t i = 0; i < _streaks.size(); ++i) {
        _streaksDescriptors[i]->update(_sampler, *_streaks[i]);
        _streaksTargets[i]    ->update(*_streaks[i]);
    }

    _bloom->resize(processingWidth, processingHeight);
}


void GlareResources::destroyImages()
{
    for (GPU::Image** image : { &_sources, &_spikes, &_halation, &_streaks[0], &_streaks[1] }) {
        delete *image;
        *image = nullptr;
    }
}
