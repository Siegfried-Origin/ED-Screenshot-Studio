#pragma once

#include <pipeline/IPipeline.h>

#include <string>


class IPipelineGraphics : public IPipeline
{
public:
    IPipelineGraphics(
        const std::string& debugName,
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache
    );

    virtual ~IPipelineGraphics();

    virtual void resize(
        uint32_t width, uint32_t height,
        VkFormat outputFormat
    );

    virtual void resize(uint32_t width, uint32_t height);

    VkPipeline pipeline() const { return _pipeline; }

    void cmdBindPipeline(VkCommandBuffer commandBuffer) const;

protected:
    virtual void createPipeline() = 0;
    virtual void createPipeline(
        const void* pNext,
        uint32_t                                        stageCount,
        const VkPipelineShaderStageCreateInfo* pStages,
        const VkPipelineVertexInputStateCreateInfo* pVertexInputState,
        const VkPipelineInputAssemblyStateCreateInfo* pInputAssemblyState,
        const VkPipelineTessellationStateCreateInfo* pTessellationState,
        const VkPipelineViewportStateCreateInfo* pViewportState,
        const VkPipelineRasterizationStateCreateInfo* pRasterizationState,
        const VkPipelineMultisampleStateCreateInfo* pMultisampleState,
        const VkPipelineDepthStencilStateCreateInfo* pDepthStencilState,
        const VkPipelineColorBlendStateCreateInfo* pColorBlendState,
        const VkPipelineDynamicStateCreateInfo* pDynamicState,
        VkRenderPass                                    renderPass,
        uint32_t                                        subpass
    );

    virtual void destroyPipeline();

    uint32_t _width = 0;
    uint32_t _height = 0;
    VkFormat _outputFormat = VK_FORMAT_UNDEFINED;

private:
    const std::string _debugName;
    VkPipeline _pipeline = VK_NULL_HANDLE;
};