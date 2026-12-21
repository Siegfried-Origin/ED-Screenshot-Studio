#include <pipeline/IPipelineCompute.h>

#include <vkutils/util.h>

#include <SDL3/SDL_log.h>
#include <cinttypes>


IPipelineCompute::IPipelineCompute(
    const std::string& debugName,
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    size_t codeSize, const uint32_t* pCode,
    const std::vector<std::vector<VkDescriptorSetLayoutBinding>>& descriptorSetLayoutBindings,
    const std::vector<VkPushConstantRange>& pushConstantRange,
    const std::vector<VkSpecializationMapEntry>& specializationMapEntries,
    const std::vector<uint8_t>& specializationData)
    : IPipeline(device, pipelineCache)
    , _debugName(debugName)
{
    const VkShaderModuleCreateInfo shaderModuleCreateInfo = {
        VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr,   // sType, pNext
        0,                                                      // flags
        codeSize,                                               // codeSize
        pCode                                                   // pCode
    };

    VK_THROW_IF_FAILED(vkCreateShaderModule(_device.device(), &shaderModuleCreateInfo, nullptr, &_shaderModule));

    createPipelineLayout(descriptorSetLayoutBindings, pushConstantRange);

    // Unlike the graphics pipelines, a compute pipeline does not depend on
    // the size of the processed image: it is created once and for all.
    createPipeline(specializationMapEntries, specializationData);
}


IPipelineCompute::~IPipelineCompute()
{
    destroyPipeline();
    destroyPipelineLayout();

    vkDestroyShaderModule(_device.device(), _shaderModule, nullptr);
}


void IPipelineCompute::cmdBindPipeline(VkCommandBuffer commandBuffer) const
{
    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, _pipeline);
}


void IPipelineCompute::createPipeline(
    const std::vector<VkSpecializationMapEntry>& specializationMapEntries,
    const std::vector<uint8_t>& specializationData)
{
    const uint32_t nSpecializationEntries = (uint32_t)specializationMapEntries.size();
    const uint32_t nSpecializationData = (uint32_t)specializationData.size();

    const VkSpecializationInfo specializationInfo = {
        nSpecializationEntries,
        (nSpecializationEntries > 0) ? specializationMapEntries.data() : nullptr,
        nSpecializationData,
        (nSpecializationData > 0) ? specializationData.data() : nullptr
    };

    // Cache miss / hit feedback (optional)
    VkPipelineCreationFeedback cacheFeedback = {};

    const VkPipelineCreationFeedbackCreateInfo feedbackExt = {
        VK_STRUCTURE_TYPE_PIPELINE_CREATION_FEEDBACK_CREATE_INFO,   // sType
        nullptr,                                                    // pNext
        &cacheFeedback,                                             // pPipelineCreationFeedback
        0, nullptr                                                  // pipelineStageCreationFeedbackCount, pPipelineStageCreationFeedbacks
    };

    const VkComputePipelineCreateInfo computePipelineCreateInfo = {
        VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,             // sType
        &feedbackExt,                                               // pNext
        0,                                                          // flags
        {                                                           // stage
            VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,    // sType, pNext, flags
            VK_SHADER_STAGE_COMPUTE_BIT,                            // stage
            _shaderModule,                                          // module
            "main",                                                 // pName
            &specializationInfo                                     // pSpecializationInfo
        },
        pipelineLayout(),                                           // layout
        VK_NULL_HANDLE,                                             // basePipelineHandle
        0                                                           // basePipelineIndex
    };

    VK_THROW_IF_FAILED(vkCreateComputePipelines(
        _device.device(),                   // device
        _pipelineCache.pipelineCache(),     // pipelineCache
        1, &computePipelineCreateInfo,      // createInfoCount, pCreateInfos
        nullptr,                            // pAllocator
        &_pipeline                          // pPipelines
    ));

    const bool cacheHit = (cacheFeedback.flags & VK_PIPELINE_CREATION_FEEDBACK_APPLICATION_PIPELINE_CACHE_HIT_BIT) != 0;

    SDL_LogVerbose(
        SDL_LOG_CATEGORY_APPLICATION,
        "[Pipeline] %s creation time: %" PRIu64 " ns, cache hit: %s",
        _debugName.c_str(),
        cacheFeedback.duration,
        cacheHit ? "true" : "false"
    );

    setObjectName(_device.device(), _pipeline, _debugName);
}


void IPipelineCompute::destroyPipeline()
{
    if (_pipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(_device.device(), _pipeline, nullptr);
        _pipeline = VK_NULL_HANDLE;
    }
}
