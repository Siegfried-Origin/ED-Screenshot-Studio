#include <pipeline/PipelineHDROutput.h>

#include <shader/hdr_output.frag.h>

#include <cassert>


PipelineHDROutput::PipelineHDROutput(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    VkFormat outputFormat,
    const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags)
    : IPipelineQuad(
        "PipelineHDROutput",
        device,
        pipelineCache,
        { outputFormat },
        hdr_output_frag_size,
        hdr_output_frag,
        {
            DescriptorSetCombinedImageSampler::layoutBindings(stageFlags[INPUT_IMAGE])
        },
        {
            { VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(HDROutputParams) }    // stageFlags, offset, size
        }
    )
{
    for (size_t i = 0; i < stageFlags.size(); ++i) {
        assert(stageFlags[i] & stageFlagsForParam(static_cast<Params>(i)));
    }
}


void PipelineHDROutput::cmdRender(
    VkCommandBuffer commandBuffer,
    const DescriptorSetCombinedImageSampler& input,
    const HDROutputParams& params,
    VkImageView target) const
{
    input.bind(
        commandBuffer,
        VK_PIPELINE_BIND_POINT_GRAPHICS,
        pipelineLayout(),
        SET_IMAGE
    );

    cmdBindPipeline(commandBuffer);

    vkCmdPushConstants(
        commandBuffer,
        pipelineLayout(),
        VK_SHADER_STAGE_FRAGMENT_BIT,
        0, sizeof(HDROutputParams),
        &params
    );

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
