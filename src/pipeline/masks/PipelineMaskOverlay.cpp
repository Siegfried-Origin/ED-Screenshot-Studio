#include <pipeline/masks/PipelineMaskOverlay.h>

#include <shader/masks/mask_overlay.frag.h>
#include <shader/bindings/masks/mask_overlay.h>


PipelineMaskOverlay::PipelineMaskOverlay(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    VkFormat outputFormat,
    const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags)
    : IPipelineQuad(
        "PipelineMaskOverlay",
        device,
        pipelineCache,
        { outputFormat },
        mask_overlay_frag_size,
        mask_overlay_frag,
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


void PipelineMaskOverlay::cmdRender(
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

        VK_ATTACHMENT_LOAD_OP_LOAD,                             // loadOp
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


VkPipelineColorBlendAttachmentState PipelineMaskOverlay::colorBlendAttachmentState() const
{
    // The alpha of the target is kept.
    return {
        VK_TRUE,                                                            // blendEnable
        VK_BLEND_FACTOR_SRC_ALPHA,                                          // srcColorBlendFactor
        VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,                                // dstColorBlendFactor
        VK_BLEND_OP_ADD,                                                    // colorBlendOp
        VK_BLEND_FACTOR_ZERO,                                               // srcAlphaBlendFactor
        VK_BLEND_FACTOR_ONE,                                                // dstAlphaBlendFactor
        VK_BLEND_OP_ADD,                                                    // alphaBlendOp
        VK_COLOR_COMPONENT_R_BIT |
        VK_COLOR_COMPONENT_G_BIT |
        VK_COLOR_COMPONENT_B_BIT |
        VK_COLOR_COMPONENT_A_BIT                                            // colorWriteMask
    };
}
