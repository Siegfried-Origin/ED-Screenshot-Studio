#pragma once

#include <pipeline/IPipelineGraphics.h>

#include <vkutils/Device.h>
#include <vkutils/PipelineCache.h>


class IPipelineQuad : public IPipelineGraphics
{
public:
    IPipelineQuad(
        const std::string& debugName,
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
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

    static constexpr VkPipelineStageFlags inputStageMask()
    {
        return VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    }

    static constexpr VkAccessFlags inputAccessMask()
    {
        return VK_ACCESS_SHADER_READ_BIT;
    }

    static constexpr VkImageLayout inputLayout()
    {
        return VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }

    static constexpr VkPipelineStageFlags targetStageMask()
    {
        return VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    }

    static constexpr VkAccessFlags targetAccessMask()
    {
        return VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    }

    static constexpr VkImageLayout targetLayout()
    {
        return VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    }

    static constexpr VkImageUsageFlagBits targetUsage()
    {
        return VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    }

protected:
    virtual void createPipelineLayout(
        size_t codeSizeFrag, const uint32_t* pCodeFrag,
        const std::vector<std::vector<VkDescriptorSetLayoutBinding>>& descriptorSetLayoutBindings,
        const std::vector<VkPushConstantRange>& pushConstantRange
    );

    virtual void destroyPipelineLayout();

    // Blending of the output with the target: none by default.
    virtual VkPipelineColorBlendAttachmentState colorBlendAttachmentState() const;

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