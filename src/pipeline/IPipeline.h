#pragma once

#include <vkutils/Device.h>
#include <vkutils/PipelineCache.h>


class IPipeline
{
public:
    IPipeline(
        GPU::Device* pDevice,
        GPU::PipelineCache* pPipelineCache = nullptr
    );

    virtual ~IPipeline();

    const GPU::Device* device() const { return _rDevice; }
    VkPipelineLayout pipelineLayout() const { return _pipelineLayout; }
    const std::vector<VkDescriptorSetLayout>& descriptorSetLayouts() const { return _descriptorSetLayouts; }
    uint32_t descriptorSetLayoutCount() const { return static_cast<uint32_t>(_descriptorSetLayouts.size()); }

protected:
    virtual void createPipelineLayout(
        const std::vector<std::vector<VkDescriptorSetLayoutBinding>>& descriptorSetLayoutBindings,
        const std::vector<VkPushConstantRange>& pushConstantRange
    );

    virtual void destroyPipelineLayout();

    GPU::Device* _rDevice = nullptr;
    GPU::PipelineCache* _rPipelineCache = nullptr;

private:
    VkPipelineLayout _pipelineLayout = VK_NULL_HANDLE;
    std::vector<VkDescriptorSetLayout> _descriptorSetLayouts;
};