#pragma once

#include <vkutils/Device.h>

namespace GPU
{
    class DescriptorPool
    {
    public:
        DescriptorPool(
            Device* pDevice,
            const std::vector<std::vector<VkDescriptorSetLayoutBinding>>& bindings
        );

        ~DescriptorPool();

        VkDescriptorPool handle() const { return _descriptorPool; }

    private:
        Device* _rDevice = nullptr;

        VkDescriptorPool _descriptorPool = VK_NULL_HANDLE;
    };
}