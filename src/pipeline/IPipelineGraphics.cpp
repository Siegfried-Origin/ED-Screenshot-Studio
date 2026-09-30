#include <pipeline/IPipelineGraphics.h>

#include <vkutils/util.h>

#include <SDL3/SDL_log.h>
#include <cinttypes>


IPipelineGraphics::IPipelineGraphics(
    const std::string& debugName,
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache)
    : IPipeline(device, pipelineCache)
    , _debugName(debugName)
{
}


IPipelineGraphics::~IPipelineGraphics()
{
    destroyPipeline();
}


void IPipelineGraphics::resize(
    uint32_t width, uint32_t height,
    VkFormat outputFormat)
{
    _width = width;
    _height = height;
    _outputFormat = outputFormat;

    destroyPipeline();
    createPipeline();
}


void IPipelineGraphics::resize(uint32_t width, uint32_t height)
{
    resize(width, height, _outputFormat);
}


void IPipelineGraphics::cmdBindPipeline(VkCommandBuffer commandBuffer) const
{
    vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, _pipeline);
}


void IPipelineGraphics::createPipeline(
    const void*                                     pNext,
    uint32_t                                        stageCount,
    const VkPipelineShaderStageCreateInfo*          pStages,
    const VkPipelineVertexInputStateCreateInfo*     pVertexInputState,
    const VkPipelineInputAssemblyStateCreateInfo*   pInputAssemblyState,
    const VkPipelineTessellationStateCreateInfo*    pTessellationState,
    const VkPipelineViewportStateCreateInfo*        pViewportState,
    const VkPipelineRasterizationStateCreateInfo*   pRasterizationState,
    const VkPipelineMultisampleStateCreateInfo*     pMultisampleState,
    const VkPipelineDepthStencilStateCreateInfo*    pDepthStencilState,
    const VkPipelineColorBlendStateCreateInfo*      pColorBlendState,
    const VkPipelineDynamicStateCreateInfo*         pDynamicState,
    VkRenderPass                                    renderPass,
    uint32_t                                        subpass)
{
    // Cache miss / hit feedback (optional)
    VkPipelineCreationFeedback cacheFeedback = {};

    const VkPipelineCreationFeedbackCreateInfo feedbackExt = {
        VK_STRUCTURE_TYPE_PIPELINE_CREATION_FEEDBACK_CREATE_INFO,   // sType
        pNext,                                                      // pNext
        &cacheFeedback,                                             // pPipelineCreationFeedback
        0, nullptr                                                  // pipelineStageCreationFeedbackCount, pPipelineStageCreationFeedbacks
    };

    const VkGraphicsPipelineCreateInfo graphicsPipelineCreateInfo = {
        VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,            // sType
        &feedbackExt,                                               // pNext
        0,                                                          // flags
        stageCount,                                                 // stageCount
        pStages,                                                    // pStages
        pVertexInputState,                                          // pVertexInputState
        pInputAssemblyState,                                        // pInputAssemblyState
        pTessellationState,                                         // pTessellationState
        pViewportState,                                             // pViewportState
        pRasterizationState,                                        // pRasterizationState
        pMultisampleState,                                          // pMultisampleState
        pDepthStencilState,                                         // pDepthStencilState
        pColorBlendState,                                           // pColorBlendState
        pDynamicState,                                              // pDynamicState
        pipelineLayout(),                                           // layout
        renderPass,                                                 // renderPass
        subpass,                                                    // subpass
        VK_NULL_HANDLE,                                             // basePipelineHandle
        0                                                           // basePipelineIndex
    };

    VK_THROW_IF_FAILED(vkCreateGraphicsPipelines(
        _device.device(),                   // device
        _pipelineCache.pipelineCache(),     // pipelineCache
        1, &graphicsPipelineCreateInfo,     // createInfoCount, pCreateInfos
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


void IPipelineGraphics::destroyPipeline() {
    if (_pipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(_device.device(), _pipeline, nullptr);
        _pipeline = VK_NULL_HANDLE;
    }
}