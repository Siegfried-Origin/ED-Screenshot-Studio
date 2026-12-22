#include <pipeline/dof/PipelineDepthOfFieldBackground.h>

#include <shader/dof/dof_background.frag.h>
#include <shader/bindings/dof/dof_background.h>

#include <cassert>


PipelineDepthOfFieldBackground::PipelineDepthOfFieldBackground(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    VkFormat outputFormat,
    VkFormat depthFormat,
    const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags)
    : IPipelineQuad(
        "PipelineDepthOfFieldBackground",
        device,
        pipelineCache,
        { outputFormat, depthFormat },
        dof_background_frag_size,
        dof_background_frag,
        {
            DescriptorSetCombinedImageSampler::layoutBindings(stageFlags[INPUT_IMAGE]),
            DescriptorSetCombinedImageSampler::layoutBindings(stageFlags[INPUT_DEPTH]),
            DescriptorSetUniformBuffer::       layoutBindings(stageFlags[DOF_PARAMS])
        }
    )
{
    for (size_t i = 0; i < stageFlags.size(); ++i) {
        assert(stageFlags[i] & stageFlagsForParam(static_cast<Params>(i)));
    }
}


void PipelineDepthOfFieldBackground::cmdRender(
    VkCommandBuffer commandBuffer,
    const DescriptorSetCombinedImageSampler& input,
    const DescriptorSetCombinedImageSampler& depth,
    const DescriptorSetUniformBuffer& dofParams,
    VkImageView targetColor,
    VkImageView targetDepth) const
{
    for (const auto& [set, descriptorSet] : std::vector<std::pair<uint32_t, const IDescriptorSet*>>{
        { SET_IMAGE,   &input },
        { SET_DEPTH,   &depth },
        { SET_PARAMS,  &dofParams }
    }) {
        descriptorSet->bind(
            commandBuffer,
            VK_PIPELINE_BIND_POINT_GRAPHICS,
            pipelineLayout(),
            set
        );
    }

    cmdBindPipeline(commandBuffer);

    std::array<VkRenderingAttachmentInfo, 2> colorAttachmentInfos;

    for (size_t i = 0; i < colorAttachmentInfos.size(); i++) {
        colorAttachmentInfos[i] = {
            VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO, nullptr,   // sType, pNext
            (i == 0) ? targetColor : targetDepth,                   // imageView
            targetLayout(),                                         // imageLayout

            VK_RESOLVE_MODE_NONE,                                   // resolveMode
            VK_NULL_HANDLE,                                         // resolveImageView
            VK_IMAGE_LAYOUT_UNDEFINED,                              // resolveImageLayout

            VK_ATTACHMENT_LOAD_OP_DONT_CARE,                        // loadOp
            VK_ATTACHMENT_STORE_OP_STORE,                           // storeOp

            {0.f, 0.f, 0.f, 0.f}
        };
    }

    const VkRenderingInfo renderingInfo = {
        VK_STRUCTURE_TYPE_RENDERING_INFO, nullptr, 0,           // sType, pNext, flags
        {                                                       // renderArea
            {0, 0},                                             // offset
            _renderingExtent,                                   // extent
        },
        1, 0,                                                   // layerCount, viewMask
        (uint32_t)colorAttachmentInfos.size(),                  // colorAttachmentCount
        colorAttachmentInfos.data(),                            // pColorAttachments
        nullptr,                                                // pDepthAttachment
        nullptr                                                 // pStencilAttachment
    };

    vkCmdBeginRendering(commandBuffer, &renderingInfo);
    vkCmdDraw(commandBuffer, 3, 1, 0, 0);
    vkCmdEndRendering(commandBuffer);
}
