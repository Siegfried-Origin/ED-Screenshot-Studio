#include <pipeline/cutout/PipelineCutoutMask.h>

#include <shader/cutout/cutout_mask.frag.h>
#include <shader/bindings/cutout/cutout_mask.h>


PipelineCutoutMask::PipelineCutoutMask(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    VkFormat outputFormat,
    const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags)
    : IPipelineQuad(
        "PipelineCutoutMask",
        device,
        pipelineCache,
        { outputFormat },
        cutout_mask_frag_size,
        cutout_mask_frag,
        {
            DescriptorSetUniformBuffer::         layoutBindings(stageFlags[LOCAL_MASKS_PARAMS]),
            DescriptorSetCombinedImageSampler::  layoutBindings(stageFlags[LOCAL_MASKS_ZBUFFER], LOCAL_MASKS_ZBUFFER_IMAGES),
            DescriptorSetCombinedImageSampler::  layoutBindings(stageFlags[LOCAL_MASKS_BRUSH])
        }
    )
{
    for (size_t i = 0; i < stageFlags.size(); ++i) {
        assert(stageFlags[i] & stageFlagsForParam(static_cast<Params>(i)));
    }
}


void PipelineCutoutMask::cmdRender(
    VkCommandBuffer commandBuffer,
    const DescriptorSetUniformBuffer& localMasksParams,
    const DescriptorSetCombinedImageSampler& localMasksZbuffer,
    const DescriptorSetCombinedImageSampler& localMasksBrush,
    VkImageView target) const
{
    for (const auto& [set, descriptorSet] : std::vector<std::pair<uint32_t, const IDescriptorSet*>>{
        { SET_MASKS,         &localMasksParams },
        { SET_MASKS_ZBUFFER, &localMasksZbuffer },
        { SET_MASKS_BRUSH,   &localMasksBrush }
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

        VK_ATTACHMENT_LOAD_OP_DONT_CARE,                        // loadOp
        VK_ATTACHMENT_STORE_OP_STORE,                           // storeOp

        {0.f, 0.f, 0.f, 1.f}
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
