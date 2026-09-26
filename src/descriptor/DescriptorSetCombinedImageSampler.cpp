#include <descriptor/DescriptorSetCombinedImageSampler.h>

#include <shader/bindings/common/set_combined_image_sampler.h>


DescriptorSetCombinedImageSampler::DescriptorSetCombinedImageSampler(
    const GPU::Device& device,
    const GPU::DescriptorPool& descriptorPool,
    VkShaderStageFlags stageFlags,
    const std::vector<VkSampler>& immutableSamplers = { VK_NULL_HANDLE })
    : IDescriptorSet(
        device,
        descriptorPool,
        layoutBindings(stageFlags, immutableSamplers),
        stageFlags)
{
}


DescriptorSetCombinedImageSampler::DescriptorSetCombinedImageSampler(
    const GPU::Device& device,
    const GPU::DescriptorPool& descriptorPool,
    VkShaderStageFlags stageFlags,
    uint32_t nObjects)
    : IDescriptorSet(
        device,
        descriptorPool,
        layoutBindings(stageFlags, nObjects),
        stageFlags)
{
}


void DescriptorSetCombinedImageSampler::update(VkSampler sampler, VkImageView imageView, uint32_t dstArrayElement)
{
    const VkDescriptorImageInfo imageInfo = {
        sampler,                                    // sampler
        imageView,                                  // imageView
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL    // imageLayout
    };

    const VkWriteDescriptorSet descriptorWrite = {
        VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,     // sType
        nullptr,                                    // pNext
        _descriptorSet,                             // dstSet
        BINDING_COMBINED_IMAGE_SAMPLER,             // dstBinding
        dstArrayElement,                            // dstArrayElement
        1,                                          // descriptorCount
        VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,  // descriptorType
        &imageInfo,                                 // pImageInfo
        nullptr,                                    // pBufferInfo
        nullptr                                     // pTexelBufferView
    };

    vkUpdateDescriptorSets(_device.device(), 1, &descriptorWrite, 0, nullptr);
}


void DescriptorSetCombinedImageSampler::update(VkSampler sampler, const GPU::Image& image, uint32_t dstArrayElement)
{
    update(sampler, image.imageView(), dstArrayElement);
}


void DescriptorSetCombinedImageSampler::update(VkImageView imageView, uint32_t dstArrayElement)
{
    update(VK_NULL_HANDLE, imageView, dstArrayElement);
}


void DescriptorSetCombinedImageSampler::update(const GPU::Image& image, uint32_t dstArrayElement)
{
    update(VK_NULL_HANDLE, image.imageView(), dstArrayElement);
}


std::vector<VkDescriptorSetLayoutBinding> DescriptorSetCombinedImageSampler::layoutBindings(VkShaderStageFlags stageFlags, const std::vector<VkSampler>& immutableSamplers)
{
    return {
        {
            BINDING_COMBINED_IMAGE_SAMPLER,                     // binding
            VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,          // descriptorType
            static_cast<uint32_t>(immutableSamplers.size()),    // descriptorCount
            stageFlags,                                         // stageFlags
            immutableSamplers.data()                            // pImmutableSamplers
        }
    };
}


std::vector<VkDescriptorSetLayoutBinding> DescriptorSetCombinedImageSampler::layoutBindings(VkShaderStageFlags stageFlags, uint32_t nObjects)
{
    return {
        {
            BINDING_COMBINED_IMAGE_SAMPLER,                     // binding
            VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,          // descriptorType
            nObjects,                                           // descriptorCount
            stageFlags,                                         // stageFlags
            nullptr                                             // pImmutableSamplers
        }
    };
}