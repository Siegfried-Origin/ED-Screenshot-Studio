#pragma once

#include <vkutils/DescriptorPool.h>
#include <vkutils/Device.h>

#include <vector>


class IDescriptorSet
{
public:
    IDescriptorSet(
        const GPU::Device& device,
        const GPU::DescriptorPool& descriptorPool,
        const std::vector<VkDescriptorSetLayoutBinding>& bindings,
        VkShaderStageFlags stageFlags
    );

    ~IDescriptorSet();

    void bind(
        VkCommandBuffer commandBuffer,
        VkPipelineBindPoint pipelineBindPoint,
        VkPipelineLayout pipelineLayout,
        uint32_t setIndex) const;

    VkDescriptorSetLayout layout() const { return _descriptorSetLayout; }
    VkDescriptorSet handle() const { return _descriptorSet; }
    VkShaderStageFlags stageFlags() const { return _stageFlags; }

protected:
    const GPU::Device& _device;

    VkDescriptorSetLayout _descriptorSetLayout = VK_NULL_HANDLE;
    VkDescriptorSet _descriptorSet = VK_NULL_HANDLE;

    VkShaderStageFlags _stageFlags = 0;
};