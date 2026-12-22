#include <pipeline/dof/PipelineDepthOfFieldGather.h>

#include <shader/dof/dof_gather.frag.h>
#include <shader/bindings/dof/dof_gather.h>

#include <cassert>


PipelineDepthOfFieldGather::PipelineDepthOfFieldGather(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    VkFormat outputFormat,
    const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags)
    : IPipelineQuad(
        "PipelineDepthOfFieldGather",
        device,
        pipelineCache,
        { outputFormat, outputFormat },
        dof_gather_frag_size,
        dof_gather_frag,
        {
            DescriptorSetCombinedImageSampler::layoutBindings(stageFlags[INPUT_IMAGE]),
            DescriptorSetCombinedImageSampler::layoutBindings(stageFlags[INPUT_DEPTH]),
            DescriptorSetCombinedImageSampler::layoutBindings(stageFlags[INPUT_TILES]),
            DescriptorSetUniformBuffer::       layoutBindings(stageFlags[DOF_PARAMS]),
            DescriptorSetCombinedImageSampler::layoutBindings(stageFlags[INPUT_BACKGROUND]),
            DescriptorSetCombinedImageSampler::layoutBindings(stageFlags[INPUT_BACKGROUND_DEPTH])
        }
    )
{
    for (size_t i = 0; i < stageFlags.size(); ++i) {
        assert(stageFlags[i] & stageFlagsForParam(static_cast<Params>(i)));
    }
}


void PipelineDepthOfFieldGather::cmdRender(
    VkCommandBuffer commandBuffer,
    const DescriptorSetCombinedImageSampler& input,
    const DescriptorSetCombinedImageSampler& depth,
    const DescriptorSetCombinedImageSampler& tiles,
    const DescriptorSetUniformBuffer& dofParams,
    const DescriptorSetCombinedImageSampler& background,
    const DescriptorSetCombinedImageSampler& backgroundDepth,
    VkImageView targetColor,
    VkImageView targetMasks) const
{
    for (const auto& [set, descriptorSet] : std::vector<std::pair<uint32_t, const IDescriptorSet*>>{
        { SET_IMAGE,  &input },
        { SET_DEPTH,  &depth },
        { SET_TILES,  &tiles },
        { SET_PARAMS, &dofParams },
        { SET_BACKGROUND,       &background },
        { SET_BACKGROUND_DEPTH, &backgroundDepth }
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
            (i == 0) ? targetColor : targetMasks,                   // imageView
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
