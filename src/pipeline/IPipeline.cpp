#include <pipeline/IPipeline.h>

#include <vkutils/util.h>


IPipeline::IPipeline(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache)
    : _device(device)
    , _pipelineCache(pipelineCache)
{
}


IPipeline::~IPipeline()
{
    destroyPipelineLayout();
}


void IPipeline::createPipelineLayout(
    const std::vector<std::vector<VkDescriptorSetLayoutBinding>>& descriptorSetLayoutBindings,
    const std::vector<VkPushConstantRange>& pushConstantRange)
{
    _descriptorSetLayouts.resize(descriptorSetLayoutBindings.size());

    for (size_t iSet = 0; iSet < descriptorSetLayoutBindings.size(); iSet++) {
        const VkDescriptorSetLayoutCreateInfo descriptorSetLayoutCreateInfo = {
            VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr,   // sType, pNext
            0,                                                              // flags
            static_cast<uint32_t>(descriptorSetLayoutBindings[iSet].size()),// bindingCount
            descriptorSetLayoutBindings[iSet].data()                        // pBindings
        };

        VK_THROW_IF_FAILED(vkCreateDescriptorSetLayout(
            _device.device(),
            &descriptorSetLayoutCreateInfo,
            nullptr,
            &_descriptorSetLayouts[iSet])
        );
    }

    const uint32_t pushConstantRangeCount = static_cast<uint32_t>(pushConstantRange.size());

    const VkPipelineLayoutCreateInfo pipelineLayoutCreateInfo = {
        VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr,     // sType, pNext
        0,                                                          // flags
        static_cast<uint32_t>(_descriptorSetLayouts.size()),        // setLayoutCount
        _descriptorSetLayouts.data(),                               // pSetLayouts
        static_cast<uint32_t>(pushConstantRange.size()),            // pushConstantRangeCount
        pushConstantRange.data()                                    // pPushConstantRanges
    };

    VK_THROW_IF_FAILED(vkCreatePipelineLayout(
        _device.device(),
        &pipelineLayoutCreateInfo,
        nullptr,
        &_pipelineLayout)
    );
}


void IPipeline::destroyPipelineLayout()
{
    if (_pipelineLayout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(_device.device(), _pipelineLayout, nullptr);
        _pipelineLayout = VK_NULL_HANDLE;
    }

    for (VkDescriptorSetLayout& descriptorSetLayout : _descriptorSetLayouts) {
        vkDestroyDescriptorSetLayout(_device.device(), descriptorSetLayout, nullptr);
    }

    _descriptorSetLayouts.clear();
}