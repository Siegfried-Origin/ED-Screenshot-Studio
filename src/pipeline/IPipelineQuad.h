#pragma once

#include <pipeline/IPipelineGraphics.h>

#include <vkutils/Device.h>
#include <vkutils/PipelineCache.h>


class IPipelineQuad : public IPipelineGraphics
{
public:
    IPipelineQuad(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        uint32_t width, uint32_t height,
        const std::vector<VkFormat>& outputFormats,
        size_t codeSizeFrag, const uint32_t* pCodeFrag,
        const std::vector<std::vector<VkDescriptorSetLayoutBinding>>& descriptorSetLayoutBindings = {},
        const std::vector<VkPushConstantRange>& pushConstantRange = {},
        const std::vector<VkSpecializationMapEntry>& specializationMapEntries = {},
        const std::vector<uint8_t>& specializationData = {},
        VkFormat depthFormat = VK_FORMAT_UNDEFINED,
        VkFormat stencilFormat = VK_FORMAT_UNDEFINED,
        uint32_t stencilReference = 0x0
    );

    virtual ~IPipelineQuad();

    virtual void resize(uint32_t width, uint32_t height);
    virtual void resize(uint32_t width, uint32_t height, VkFormat outputFormat);
    virtual void resize(uint32_t width, uint32_t height, const std::vector<VkFormat>& outputFormats);

protected:
    virtual void createPipelineLayout(
        size_t codeSizeFrag, const uint32_t* pCodeFrag,
        const std::vector<std::vector<VkDescriptorSetLayoutBinding>>& descriptorSetLayoutBindings,
        const std::vector<VkPushConstantRange>& pushConstantRange
    );

    virtual void destroyPipelineLayout();

    virtual void createPipeline();
    virtual void destroyPipeline();

protected:
    VkExtent2D _renderingExtent;

    VkShaderModule _vertexShaderModule = VK_NULL_HANDLE;
    VkShaderModule _fragmentShaderModule = VK_NULL_HANDLE;

    VkFormat _depthFormat = VK_FORMAT_UNDEFINED;
    VkFormat _stencilFormat = VK_FORMAT_UNDEFINED;
    uint32_t _stencilReference;

    std::vector<VkFormat> _outputFormats;

    std::vector<VkSpecializationMapEntry> _specializationMapEntries;
    std::vector<uint8_t> _specializationData;
};