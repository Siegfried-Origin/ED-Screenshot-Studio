#include <renderpass/Cutout.h>

#include <vkutils/util.h>

#include <algorithm>
#include <cstring>
#include <stdexcept>


Cutout::Cutout(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    VkFormat compositeFormat,
    const std::vector<VkFormat>& underlayFormats,
    VkShaderStageFlags masksParamsStageFlags,
    VkShaderStageFlags imageStageFlags)
    : IRenderPass(device, pipelineCache)
{
    _pipelineMask       = new PipelineCutoutMask     (device, pipelineCache, FORMAT, { masksParamsStageFlags, imageStageFlags, imageStageFlags });
    _pipelineEdges      = new PipelineCutoutEdges    (device, pipelineCache, FORMAT, { STAGE_FLAGS, STAGE_FLAGS });
    _pipelineOutline    = new PipelineCutoutOutline  (device, pipelineCache, FORMAT, { STAGE_FLAGS, STAGE_FLAGS });
    _pipelineComposite  = new PipelineCutoutComposite(device, pipelineCache, compositeFormat, { imageStageFlags, STAGE_FLAGS, STAGE_FLAGS });

    for (VkFormat format : underlayFormats) {
        _pipelinesUnderlay.push_back({
            format,
            new PipelineCutoutUnderlay(device, pipelineCache, format, { STAGE_FLAGS, STAGE_FLAGS })
        });
    }

    const VkSamplerCreateInfo samplerCreateInfo = {
        VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, nullptr,     // sType, pNext
        0,                                                  // flags
        VK_FILTER_LINEAR,                                   // magFilter
        VK_FILTER_LINEAR,                                   // minFilter
        VK_SAMPLER_MIPMAP_MODE_NEAREST,                     // mipmapMode
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,              // addressModeU
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,              // addressModeV
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,              // addressModeW
        0.0f,                                               // mipLodBias
        VK_FALSE,                                           // anisotropyEnable
        1.0f,                                               // maxAnisotropy
        VK_FALSE,                                           // compareEnable
        VK_COMPARE_OP_ALWAYS,                               // compareOp
        0.0f,                                               // minLod
        0.0f,                                               // maxLod
        VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK,            // borderColor
        VK_FALSE                                            // unnormalizedCoordinates
    };

    VK_THROW_IF_FAILED(vkCreateSampler(device.device(), &samplerCreateInfo, nullptr, &_sampler));

    _descriptorPool = new GPU::DescriptorPool(device, {
        DescriptorSetCombinedImageSampler::layoutBindings(STAGE_FLAGS),     // Coverage (x2)
        DescriptorSetCombinedImageSampler::layoutBindings(STAGE_FLAGS),
        DescriptorSetUniformBuffer::layoutBindings(STAGE_FLAGS),
        DescriptorSetUniformBuffer::layoutBindings(masksParamsStageFlags)
    });

    for (DescriptorSetCombinedImageSampler*& descriptor : _coverageDescriptors) {
        descriptor = new DescriptorSetCombinedImageSampler(device, *_descriptorPool, STAGE_FLAGS);
    }

    _paramsDescriptor      = new DescriptorSetUniformBuffer(device, *_descriptorPool, STAGE_FLAGS);
    _masksParamsDescriptor = new DescriptorSetUniformBuffer(device, *_descriptorPool, masksParamsStageFlags);

    const auto createBuffer = [&](VkDeviceSize size, DescriptorSetUniformBuffer& descriptor) {
        GPU::Buffer* buffer = new GPU::Buffer(
            device,
            size,
            DescriptorSetUniformBuffer::bufferUsage(),
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
        );

        descriptor.update(*buffer);
        buffer->bind();

        return buffer;
    };

    _paramsBuffer      = createBuffer(sizeof(CutoutParams),     *_paramsDescriptor);
    _masksParamsBuffer = createBuffer(sizeof(LocalMasksParams), *_masksParamsDescriptor);

    uploadParams();
    setMasks({});
}


Cutout::~Cutout()
{
    destroyImages();

    for (DescriptorSetCombinedImageSampler* descriptor : _coverageDescriptors) {
        delete descriptor;
    }

    delete _paramsDescriptor;
    delete _masksParamsDescriptor;
    delete _descriptorPool;

    delete _paramsBuffer;
    delete _masksParamsBuffer;

    vkDestroySampler(_device.device(), _sampler, nullptr);

    delete _pipelineMask;
    delete _pipelineEdges;
    delete _pipelineOutline;
    delete _pipelineComposite;

    for (const auto& [format, pipeline] : _pipelinesUnderlay) {
        delete pipeline;
    }
}


void Cutout::resize(uint32_t width, uint32_t height)
{
    _width  = width;
    _height = height;

    destroyImages();

    _pipelineMask     ->resize(width, height);
    _pipelineEdges    ->resize(width, height);
    _pipelineOutline  ->resize(width, height);
    _pipelineComposite->resize(width, height);

    for (const auto& [format, pipeline] : _pipelinesUnderlay) {
        pipeline->resize(width, height);
    }

    // The outline is relative to the size of the image.
    uploadParams();
}


void Cutout::setSettings(const CutoutSettings& settings)
{
    _settings = settings;
    uploadParams();
}


void Cutout::setMasks(const std::vector<LocalMaskParams>& masks)
{
    LocalMasksParams params = {};
    params.count = (int)std::min(masks.size(), (size_t)LOCAL_MASKS_MAX);

    std::copy_n(masks.begin(), params.count, params.masks);
    std::memcpy(_masksParamsBuffer->mappedMemory(), &params, sizeof(LocalMasksParams));
}


void Cutout::cmdRenderCoverage(
    VkCommandBuffer commandBuffer,
    const DescriptorSetCombinedImageSampler& zbuffer,
    const DescriptorSetCombinedImageSampler& brushMasks)
{
    if (!_coverage[0]) {
        createImages();
    }

    cmdRenderPass(commandBuffer, 0, [&](VkImageView target) {
        _pipelineMask->cmdRender(commandBuffer, *_masksParamsDescriptor, zbuffer, brushMasks, target);
    });

    cmdRenderPass(commandBuffer, 1, [&](VkImageView target) {
        _pipelineEdges->cmdRender(commandBuffer, *_coverageDescriptors[0], *_paramsDescriptor, target);
    });

    if (_settings.outlineWidth > 0.0f) {
        cmdRenderPass(commandBuffer, 0, [&](VkImageView target) {
            _pipelineOutline->cmdRender(commandBuffer, *_coverageDescriptors[1], *_paramsDescriptor, { 0 }, target);
        });

        cmdRenderPass(commandBuffer, 1, [&](VkImageView target) {
            _pipelineOutline->cmdRender(commandBuffer, *_coverageDescriptors[0], *_paramsDescriptor, { 1 }, target);
        });
    }
}


void Cutout::cmdComposite(
    VkCommandBuffer commandBuffer,
    const DescriptorSetCombinedImageSampler& input,
    VkImageView target) const
{
    _pipelineComposite->cmdRender(commandBuffer, input, *_coverageDescriptors[RESULT], *_paramsDescriptor, target);
}


void Cutout::cmdRenderUnderlay(
    VkCommandBuffer commandBuffer,
    GPU::Image& target,
    bool linear) const
{
    if (_settings.outlineWidth <= 0.0f && !_settings.background) {
        return;
    }

    const auto pipeline = std::find_if(_pipelinesUnderlay.begin(), _pipelinesUnderlay.end(), [&](const auto& candidate) {
        return candidate.first == target.format();
    });

    if (pipeline == _pipelinesUnderlay.end()) {
        throw std::runtime_error("Unsupported target format for the cutout");
    }

    target.cmdBarrierTransition(
        commandBuffer,
        PipelineCutoutUnderlay::targetStageMask(),
        PipelineCutoutUnderlay::targetAccessMask(),
        PipelineCutoutUnderlay::targetLayout()
    );

    pipeline->second->cmdRender(
        commandBuffer,
        *_coverageDescriptors[RESULT],
        *_paramsDescriptor,
        { linear ? 1 : 0 },
        target.targetView()
    );
}


template<typename Render>
void Cutout::cmdRenderPass(VkCommandBuffer commandBuffer, size_t target, Render&& render)
{
    GPU::Image& image = *_coverage[target];

    image.cmdBarrierTransition(
        commandBuffer,
        IPipelineQuad::targetStageMask(),
        IPipelineQuad::targetAccessMask(),
        IPipelineQuad::targetLayout()
    );

    render(image.targetView());

    image.cmdBarrierTransition(
        commandBuffer,
        IPipelineQuad::inputStageMask(),
        IPipelineQuad::inputAccessMask(),
        IPipelineQuad::inputLayout()
    );
}


void Cutout::createImages()
{
    for (size_t i = 0; i < _coverage.size(); ++i) {
        _coverage[i] = new GPU::Image(
            "Cutout coverage",
            _device,
            DescriptorSetCombinedImageSampler::imageUsage() | IPipelineQuad::targetUsage(),
            FORMAT,
            _width, _height
        );

        _coverageDescriptors[i]->update(_sampler, *_coverage[i]);
    }
}


void Cutout::destroyImages()
{
    for (GPU::Image*& image : _coverage) {
        delete image;
        image = nullptr;
    }
}


void Cutout::uploadParams()
{
    CutoutParams params = {};

    params.outlineColor         = glm::vec4(_settings.outlineColor, 1.0f);
    params.backgroundColor      = glm::vec4(_settings.backgroundColor, 1.0f);
    params.edgeShift            = _settings.edgeShift;
    params.edgeFeather          = _settings.edgeFeather;
    params.outlineWidth         = _settings.outlineWidth * (float)_height;
    params.restOpacity          = _settings.restOpacity;
    params.backgroundOpacity    = _settings.background ? 1.0f : 0.0f;

    std::memcpy(_paramsBuffer->mappedMemory(), &params, sizeof(CutoutParams));
}
