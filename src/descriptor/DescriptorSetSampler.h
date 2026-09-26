#pragma once

#include <descriptor/IDescriptorSet.h>
#include <vkutils/DescriptorPool.h>


class DescriptorSetSampler : public IDescriptorSet
{
public:
    DescriptorSetSampler(
        const GPU::Device& device,
        const GPU::DescriptorPool& descriptorPool,
        VkShaderStageFlags stageFlags,
        uint32_t nObjects = 1
    );

    void update(VkSampler sampler, uint32_t dstArrayElement = 0);

    static std::vector<VkDescriptorSetLayoutBinding> layoutBindings(VkShaderStageFlags stageFlags, uint32_t nObjects = 1);
};