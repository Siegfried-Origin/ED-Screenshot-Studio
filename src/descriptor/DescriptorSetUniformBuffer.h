#pragma once

#include <descriptor/IDescriptorSet.h>

#include <vkutils/DescriptorPool.h>
#include <vkutils/Buffer.h>


class DescriptorSetUniformBuffer : public IDescriptorSet
{
public:
    DescriptorSetUniformBuffer(
        const GPU::Device& device,
        const GPU::DescriptorPool& descriptorPool,
        VkShaderStageFlags stageFlags,
        uint32_t nObjects = 1
    );

    void update(VkBuffer buffer, uint32_t dstArrayElement = 0);
    void update(const GPU::Buffer& buffer, uint32_t dstArrayElement = 0);

    static std::vector<VkDescriptorSetLayoutBinding> layoutBindings(VkShaderStageFlags stageFlags, uint32_t nObjects = 1);

    VkBuffer buffer(uint32_t dstArrayElement = 0) const { return _rBuffer[dstArrayElement]; }

    static VkBufferUsageFlags bufferUsage() { return VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT; }

private:
    std::vector<VkBuffer> _rBuffer;
};