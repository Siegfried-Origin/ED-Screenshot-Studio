#pragma once

#include <descriptor/IDescriptorSet.h>
#include <vkutils/DescriptorPool.h>
#include <vkutils/Image.h>


class DescriptorSetStorageImage : public IDescriptorSet
{
public:
    DescriptorSetStorageImage(
        const GPU::Device& device,
        const GPU::DescriptorPool& descriptorPool,
        VkShaderStageFlags stageFlags,
        uint32_t nObjects = 1
    );

    void update(VkImageView imageView, uint32_t dstArrayElement = 0);
    void update(const GPU::Image& image, uint32_t dstArrayElement = 0);

    static std::vector<VkDescriptorSetLayoutBinding> layoutBindings(VkShaderStageFlags stageFlags, uint32_t nObjects = 1);

    VkImage image(uint32_t dstArrayElement = 0) const { return _images[dstArrayElement]; }

    VkImageUsageFlags imageUsage() const { return VK_IMAGE_USAGE_STORAGE_BIT; }

private:
    std::vector<VkImage> _images;
};