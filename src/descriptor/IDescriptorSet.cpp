#include <descriptor/IDescriptorSet.h>

#include <vkutils/util.h>


IDescriptorSet::IDescriptorSet(
    const GPU::Device& device,
    const GPU::DescriptorPool& descriptorPool,
    const std::vector<VkDescriptorSetLayoutBinding>& bindings,
    VkShaderStageFlags stageFlags)
    : _device(device)
    , _stageFlags(stageFlags)
{
    const VkDescriptorSetLayoutCreateInfo descriptorSetLayoutCreateInfo = {
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr,   // sType, pNext
        0,                                                              // flags
        static_cast<uint32_t>(bindings.size()),                         // bindingCount
        bindings.data()                                                 // pBindings
    };

    VK_THROW_IF_FAILED(vkCreateDescriptorSetLayout(
        _device.device(),
        &descriptorSetLayoutCreateInfo,
        nullptr,
        &_descriptorSetLayout)
    );

    const VkDescriptorSetAllocateInfo descriptorSetAllocateInfo = {
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr,        // sType, pNext
        descriptorPool.handle(),                                      // descriptorPool
        1,                                                              // descriptorSetCount
        &_descriptorSetLayout                                           // pSetLayouts
    };

    VK_THROW_IF_FAILED(vkAllocateDescriptorSets(
        _device.device(),
        &descriptorSetAllocateInfo,
        &_descriptorSet)
    );
}


IDescriptorSet::~IDescriptorSet()
{
    vkDestroyDescriptorSetLayout(_device.device(), _descriptorSetLayout, nullptr);
}


void IDescriptorSet::bind(
    VkCommandBuffer commandBuffer,
    VkPipelineBindPoint pipelineBindPoint,
    VkPipelineLayout pipelineLayout,
    uint32_t setIndex) const
{
    vkCmdBindDescriptorSets(
        commandBuffer,
        pipelineBindPoint,
        pipelineLayout,
        setIndex,
        1, &_descriptorSet,
        0, nullptr
    );
}