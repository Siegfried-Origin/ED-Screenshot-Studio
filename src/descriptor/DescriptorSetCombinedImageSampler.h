#pragma once

#include <descriptor/IDescriptorSet.h>
#include <vkutils/DescriptorPool.h>
#include <vkutils/Image.h>


class DescriptorSetCombinedImageSampler : public IDescriptorSet
{
public:
    DescriptorSetCombinedImageSampler(
        const GPU::Device& device,
        const GPU::DescriptorPool& descriptorPool,
        VkShaderStageFlags stageFlags,
        const std::vector<VkSampler>& immutableSamplers
    );

    DescriptorSetCombinedImageSampler(
        const GPU::Device& device,
        const GPU::DescriptorPool& descriptorPool,
        VkShaderStageFlags stageFlags,
        uint32_t nObjects = 1
    );

    void update(VkSampler sampler, VkImageView imageView, uint32_t dstArrayElement = 0);
    void update(VkSampler sampler, const GPU::Image& image, uint32_t dstArrayElement = 0);

    void update(VkImageView imageView, uint32_t dstArrayElement = 0);
    void update(const GPU::Image& image, uint32_t dstArrayElement = 0);

    static std::vector<VkDescriptorSetLayoutBinding> layoutBindings(VkShaderStageFlags stageFlags, const std::vector<VkSampler>& immutableSamplers);
    static std::vector<VkDescriptorSetLayoutBinding> layoutBindings(VkShaderStageFlags stageFlags, uint32_t nObjects = 1);

    static VkImageUsageFlags imageUsage() { return VK_IMAGE_USAGE_SAMPLED_BIT; }
};