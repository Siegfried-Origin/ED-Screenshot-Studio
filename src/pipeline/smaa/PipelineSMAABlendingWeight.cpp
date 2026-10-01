#include <pipeline/smaa/PipelineSMAABlendingWeight.h>

#include <shader/smaa/smaa_blending_weight.frag.h>
#include <shader/bindings/smaa/smaa_blending_weight.h>

#include <cassert>
#include <utility>
#include <vector>


PipelineSMAABlendingWeight::PipelineSMAABlendingWeight(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags)
    : IPipelineQuad(
        "PipelineSMAABlendingWeight",
        device,
        pipelineCache,
        { outputFormat() },
        smaa_blending_weight_frag_size,
        smaa_blending_weight_frag,
        {
            DescriptorSetCombinedImageSampler::layoutBindings(stageFlags[INPUT_EDGES]),
            DescriptorSetCombinedImageSampler::layoutBindings(stageFlags[INPUT_AREA]),
            DescriptorSetCombinedImageSampler::layoutBindings(stageFlags[INPUT_SEARCH]),
            DescriptorSetUniformBuffer::       layoutBindings(stageFlags[SMAA_PARAMS]),
        }
        )
{
    for (size_t i = 0; i < stageFlags.size(); ++i) {
        assert(stageFlags[i] & stageFlagsForParam(static_cast<Params>(i)));
    }
}


void PipelineSMAABlendingWeight::cmdRender(
    VkCommandBuffer commandBuffer,
    const DescriptorSetCombinedImageSampler& edges,
    const DescriptorSetCombinedImageSampler& area,
    const DescriptorSetCombinedImageSampler& search,
    const DescriptorSetUniformBuffer& params,
    VkImageView target) const
{
    for (const auto& [set, descriptorSet] : std::vector<std::pair<uint32_t, const IDescriptorSet*>>{
        { SET_EDGES,    &edges },
        { SET_AREA,     &area },
        { SET_SEARCH,   &search },
        { SET_PARAMS,   &params }
        }) {
        descriptorSet->bind(
            commandBuffer,
            VK_PIPELINE_BIND_POINT_GRAPHICS,
            pipelineLayout(),
            set
        );
    }

    cmdBindPipeline(commandBuffer);

    const VkRenderingAttachmentInfo colorAttachmentInfo = {
        VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, nullptr,   // sType, pNext
        target,                                                 // imageView
        targetLayout(),                                         // imageLayout

        VK_RESOLVE_MODE_NONE,                                   // resolveMode
        VK_NULL_HANDLE,                                         // resolveImageView
        VK_IMAGE_LAYOUT_UNDEFINED,                              // resolveImageLayout

        VK_ATTACHMENT_LOAD_OP_CLEAR,                            // loadOp
        VK_ATTACHMENT_STORE_OP_STORE,                           // storeOp

        {0.f, 0.f, 0.f, 0.f}
    };

    const VkRenderingInfo renderingInfo = {
        VK_STRUCTURE_TYPE_RENDERING_INFO, nullptr, 0,           // sType, pNext, flags
        {                                                       // renderArea
            {0, 0},                                             // offset
            _renderingExtent,                                   // extent
        },
        1, 0,                                                   // layerCount, viewMask
        1, &colorAttachmentInfo,                                // colorAttachmentCount, pColorAttachments
        nullptr,                                                // pDepthAttachment
        nullptr                                                 // pStencilAttachment
    };

    vkCmdBeginRendering(commandBuffer, &renderingInfo);
    vkCmdDraw(commandBuffer, 3, 1, 0, 0);
    vkCmdEndRendering(commandBuffer);
}
