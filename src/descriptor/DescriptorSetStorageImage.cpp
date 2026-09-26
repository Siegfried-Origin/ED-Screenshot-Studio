#include <descriptor/DescriptorSetStorageImage.h>

#include <shader/bindings/common/set_storage_image.h>


DescriptorSetStorageImage::DescriptorSetStorageImage(
    const GPU::Device& device,
    const GPU::DescriptorPool& descriptorPool,
    VkShaderStageFlags stageFlags,
    uint32_t nObjects)
    : IDescriptorSet(
        device,
        descriptorPool,
        layoutBindings(stageFlags, nObjects),
        stageFlags)
    , _images(nObjects, VK_NULL_HANDLE)
{
}


void DescriptorSetStorageImage::update(VkImageView imageView, uint32_t dstArrayElement)
{
    const VkDescriptorImageInfo imageInfo = {
        VK_NULL_HANDLE,                             // sampler
        imageView,                                  // imageView
        VK_IMAGE_LAYOUT_GENERAL                     // imageLayout
    };

    const VkWriteDescriptorSet descriptorWrite = {
        VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,     // sType
        nullptr,                                    // pNext
        _descriptorSet,                             // dstSet
        BINDING_STORAGE_IMAGE,                      // dstBinding
        dstArrayElement,                            // dstArrayElement
        1,                                          // descriptorCount
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,           // descriptorType
        &imageInfo,                                 // pImageInfo
        nullptr,                                    // pBufferInfo
        nullptr                                     // pTexelBufferView
    };

    vkUpdateDescriptorSets(_device.device(), 1, &descriptorWrite, 0, nullptr);
}


void DescriptorSetStorageImage::update(const GPU::Image& image, uint32_t dstArrayElement)
{
    update(image.imageView(), dstArrayElement);
}


std::vector<VkDescriptorSetLayoutBinding> DescriptorSetStorageImage::layoutBindings(VkShaderStageFlags stageFlags, uint32_t nObjects)
{
    return {
        {
            BINDING_STORAGE_IMAGE,                      // binding
            VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,           // descriptorType
            nObjects,                                   // descriptorCount
            stageFlags,                                 // stageFlags
            nullptr                                     // pImmutableSamplers
        }
    };
}