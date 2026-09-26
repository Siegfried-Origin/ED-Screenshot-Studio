#include <descriptor/DescriptorSetSampler.h>

#include <shader/bindings/common/set_sampler.h>


DescriptorSetSampler::DescriptorSetSampler(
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


void DescriptorSetSampler::update(VkSampler sampler, uint32_t dstArrayElement)
{
    const VkDescriptorImageInfo imageInfo = {
        sampler,                                    // sampler
        VK_NULL_HANDLE,                             // imageView
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL    // imageLayout
    };

    const VkWriteDescriptorSet descriptorWrite = {
        VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,     // sType
        nullptr,                                    // pNext
        _descriptorSet,                             // dstSet
        BINDING_SAMPLER,                            // dstBinding
        dstArrayElement,                            // dstArrayElement
        1,                                          // descriptorCount
        VK_DESCRIPTOR_TYPE_SAMPLER,                 // descriptorType
        &imageInfo,                                 // pImageInfo
        nullptr,                                    // pBufferInfo
        nullptr                                     // pTexelBufferView
    };

    vkUpdateDescriptorSets(_device.device(), 1, &descriptorWrite, 0, nullptr);
}


std::vector<VkDescriptorSetLayoutBinding> DescriptorSetSampler::layoutBindings(VkShaderStageFlags stageFlags, uint32_t nObjects)
{
    return {
        {
            BINDING_SAMPLER,                            // binding
            VK_DESCRIPTOR_TYPE_SAMPLER,                 // descriptorType
            nObjects,                                   // descriptorCount
            stageFlags,                                 // stageFlags
            nullptr                                     // pImmutableSamplers
        }
    };
}