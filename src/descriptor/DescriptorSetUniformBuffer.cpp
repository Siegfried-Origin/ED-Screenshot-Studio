#include <descriptor/DescriptorSetUniformBuffer.h>
#include <shader/bindings/common/set_uniform_buffer.h>

#include <stdexcept>


DescriptorSetUniformBuffer::DescriptorSetUniformBuffer(
    const GPU::Device& device,
    const GPU::DescriptorPool& descriptorPool,
    VkShaderStageFlags stageFlags,
    uint32_t nObjects)
    : IDescriptorSet(
        device,
        descriptorPool,
        layoutBindings(stageFlags, nObjects),
        stageFlags)
    , _rBuffer(nObjects)
{
}


void DescriptorSetUniformBuffer::update(VkBuffer buffer, uint32_t dstArrayElement)
{
    _rBuffer[dstArrayElement] = buffer;

    const VkDescriptorBufferInfo bufferInfo = {
        buffer,                                     // buffer
        0,                                          // offset
        VK_WHOLE_SIZE                               // range
    };

    const VkWriteDescriptorSet descriptorWrite = {
        VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,     // sType
        nullptr,                                    // pNext
        _descriptorSet,                             // dstSet
        BINDING_UNIFORM,                            // dstBinding
        dstArrayElement,                            // dstArrayElement
        1,                                          // descriptorCount
        VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,          // descriptorType
        nullptr,                                    // pImageInfo
        &bufferInfo,                                // pBufferInfo
        nullptr                                     // pTexelBufferView
    };

    vkUpdateDescriptorSets(_device.device(), 1, &descriptorWrite, 0, nullptr);
}


void DescriptorSetUniformBuffer::update(GPU::Buffer* buffer, uint32_t dstArrayElement)
{
    if (buffer == nullptr) {
        throw std::runtime_error("Buffer is null!");
    }

    update(buffer->buffer(), dstArrayElement);
}


std::vector<VkDescriptorSetLayoutBinding> DescriptorSetUniformBuffer::layoutBindings(VkShaderStageFlags stageFlags, uint32_t nObjects)
{
    return {
        {
            BINDING_UNIFORM,                            // binding
            VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,          // descriptorType
            nObjects,                                   // descriptorCount
            stageFlags,                                 // stageFlags
            nullptr                                     // pImmutableSamplers
        }
    };
}