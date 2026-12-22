#include <pipeline/cutout/PipelineCutoutUnderlay.h>

#include <shader/cutout/cutout_underlay.frag.h>


PipelineCutoutUnderlay::PipelineCutoutUnderlay(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    VkFormat outputFormat,
    const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags)
    : IPipelineQuad(
        "PipelineCutoutUnderlay",
        device,
        pipelineCache,
        { outputFormat },
        cutout_underlay_frag_size,
        cutout_underlay_frag,
        {
            DescriptorSetCombinedImageSampler::  layoutBindings(stageFlags[INPUT_COVERAGE]),
            DescriptorSetUniformBuffer::         layoutBindings(stageFlags[CUTOUT_PARAMS])
        },
        {
            { VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(CutoutUnderlayParams) }    // stageFlags, offset, size
        }
    )
{
    for (size_t i = 0; i < stageFlags.size(); ++i) {
        assert(stageFlags[i] & stageFlagsForParam(static_cast<Params>(i)));
    }
}


void PipelineCutoutUnderlay::cmdRender(
    VkCommandBuffer commandBuffer,
    const DescriptorSetCombinedImageSampler& coverage,
    const DescriptorSetUniformBuffer& cutoutParams,
    const CutoutUnderlayParams& params,
    VkImageView target) const
{
    for (const auto& [set, descriptorSet] : std::vector<std::pair<uint32_t, const IDescriptorSet*>>{
        { SET_COVERAGE, &coverage },
        { SET_PARAMS,   &cutoutParams }
    }) {
        descriptorSet->bind(
            commandBuffer,
            VK_PIPELINE_BIND_POINT_GRAPHICS,
            pipelineLayout(),
            set
        );
    }

    cmdBindPipeline(commandBuffer);

    vkCmdPushConstants(
        commandBuffer,
        pipelineLayout(),
        VK_SHADER_STAGE_FRAGMENT_BIT,
        0, sizeof(CutoutUnderlayParams),
        &params
    );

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


VkPipelineColorBlendAttachmentState PipelineCutoutUnderlay::colorBlendAttachmentState() const
{
    // The shader gives the weight of the target. Its alpha is kept: it already
    // is the opacity of all the layers.
    return {
        VK_TRUE,                                                            // blendEnable
        VK_BLEND_FACTOR_ONE,                                                // srcColorBlendFactor
        VK_BLEND_FACTOR_SRC_ALPHA,                                          // dstColorBlendFactor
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
