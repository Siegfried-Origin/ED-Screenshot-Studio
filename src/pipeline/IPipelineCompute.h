#pragma once

#include <pipeline/IPipeline.h>

#include <string>
#include <vector>


class IPipelineCompute : public IPipeline
{
public:
    IPipelineCompute(
        const std::string& debugName,
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        size_t codeSize, const uint32_t* pCode,
        const std::vector<std::vector<VkDescriptorSetLayoutBinding>>& descriptorSetLayoutBindings = {},
        const std::vector<VkPushConstantRange>& pushConstantRange = {},
        const std::vector<VkSpecializationMapEntry>& specializationMapEntries = {},
        const std::vector<uint8_t>& specializationData = {}
    );

    virtual ~IPipelineCompute();

    VkPipeline pipeline() const { return _pipeline; }

    void cmdBindPipeline(VkCommandBuffer commandBuffer) const;

    static constexpr VkPipelineStageFlags inputStageMask()
    {
        return VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    }

    static constexpr VkAccessFlags inputAccessMask()
    {
        return VK_ACCESS_SHADER_READ_BIT;
    }

    static constexpr VkImageLayout inputLayout()
    {
        return VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    }

protected:
    void createPipeline(
        const std::vector<VkSpecializationMapEntry>& specializationMapEntries,
        const std::vector<uint8_t>& specializationData
    );

    void destroyPipeline();

private:
    const std::string _debugName;

    VkShaderModule _shaderModule = VK_NULL_HANDLE;
    VkPipeline _pipeline = VK_NULL_HANDLE;
};
