#pragma once

#include <renderpass/IRenderPass.h>

#include <descriptor/DescriptorSetCombinedImageSampler.h>
#include <descriptor/DescriptorSetUniformBuffer.h>

#include <pipeline/cutout/PipelineCutoutComposite.h>
#include <pipeline/cutout/PipelineCutoutEdges.h>
#include <pipeline/cutout/PipelineCutoutMask.h>
#include <pipeline/cutout/PipelineCutoutOutline.h>
#include <pipeline/cutout/PipelineCutoutUnderlay.h>

#include <renderer/CutoutSettings.h>

#include <shader/bindings/common/structs.h>

#include <vkutils/Buffer.h>
#include <vkutils/DescriptorPool.h>
#include <vkutils/Device.h>
#include <vkutils/Image.h>
#include <vkutils/PipelineCache.h>

#include <array>
#include <vector>


// ----------------------------------------------------------------------------
// Cutout
// ------
// Isolates the part of the image chosen by local masks:
// - cmdRenderCoverage() combines the masks, adjusts the edges and computes the
//   outline;
// - cmdComposite() gives its opacity to the linear image, whose alpha then goes
//   through the tone mapping;
// - cmdRenderUnderlay() adds the outline and the background to a final image,
//   which keep the colors chosen by the user.
// The internal images are only created when the cutout is used.
// ----------------------------------------------------------------------------

class Cutout : public IRenderPass
{
public:
    // underlayFormats: formats of the targets of cmdRenderUnderlay().
    Cutout(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        VkFormat compositeFormat,
        const std::vector<VkFormat>& underlayFormats,
        VkShaderStageFlags masksParamsStageFlags,
        VkShaderStageFlags imageStageFlags
    );

    virtual ~Cutout();

    // Sets the size of the images. They must not be in use by a pending command
    // buffer.
    void resize(uint32_t width, uint32_t height);

    void setSettings(const CutoutSettings& settings);

    // Masks used by the cutout, in the order they are applied.
    void setMasks(const std::vector<LocalMaskParams>& masks);

    bool enabled() const { return _settings.enabled; }

    // zbuffer and brushMasks: inputs of the local masks, ready to be read by a
    // fragment shader.
    void cmdRenderCoverage(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& zbuffer,
        const DescriptorSetCombinedImageSampler& brushMasks
    );

    void cmdComposite(
        VkCommandBuffer commandBuffer,
        const DescriptorSetCombinedImageSampler& input,
        VkImageView target
    ) const;

    // linear: the target holds linear colors instead of sRGB encoded ones. Does
    // nothing when there is nothing to add.
    void cmdRenderUnderlay(
        VkCommandBuffer commandBuffer,
        GPU::Image& target,
        bool linear
    ) const;

private:
    // Renders to an internal image, read by the next pass.
    template<typename Render>
    void cmdRenderPass(VkCommandBuffer commandBuffer, size_t target, Render&& render);

    void createImages();
    void destroyImages();
    void uploadParams();

    PipelineCutoutMask*         _pipelineMask       = nullptr;
    PipelineCutoutEdges*        _pipelineEdges      = nullptr;
    PipelineCutoutOutline*      _pipelineOutline    = nullptr;
    PipelineCutoutComposite*    _pipelineComposite  = nullptr;

    // One for each target format
    std::vector<std::pair<VkFormat, PipelineCutoutUnderlay*>> _pipelinesUnderlay;

    GPU::DescriptorPool* _descriptorPool = nullptr;

    VkSampler _sampler = VK_NULL_HANDLE;

    // Coverage of the subject, and of its outline in the last pass. Both images
    // are the source and the target of the passes in turn.
    std::array<GPU::Image*, 2> _coverage = { nullptr };
    std::array<DescriptorSetCombinedImageSampler*, 2> _coverageDescriptors = { nullptr };

    GPU::Buffer* _paramsBuffer = nullptr;
    GPU::Buffer* _masksParamsBuffer = nullptr;
    DescriptorSetUniformBuffer* _paramsDescriptor = nullptr;
    DescriptorSetUniformBuffer* _masksParamsDescriptor = nullptr;

    CutoutSettings _settings;

    uint32_t _width = 0;
    uint32_t _height = 0;

    // Image with the final coverage
    static constexpr size_t RESULT = 1;

    static constexpr VkFormat FORMAT = VK_FORMAT_R16G16_SFLOAT;
    static constexpr VkShaderStageFlags STAGE_FLAGS = VK_SHADER_STAGE_FRAGMENT_BIT;
};
