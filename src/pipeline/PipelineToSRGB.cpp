#include <pipeline/PipelineToSRGB.h>

#include <shader/to_extended_sRGB.frag.h>
#include <shader/to_sRGB.frag.h>
#include <shader/bindings/to_sRGB.h>

#include <cassert>


PipelineToSRGB::PipelineToSRGB(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    VkFormat outputFormat,
    const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags,
    Range range)
    : IPipelineQuad(
        (range == Range::HDR) ? "PipelineToExtendedSRGB" : "PipelineToSRGB",
        device,
        pipelineCache,
        { outputFormat },
        (range == Range::HDR) ? to_extended_sRGB_frag_size : to_sRGB_frag_size,
        (range == Range::HDR) ? to_extended_sRGB_frag : to_sRGB_frag,
        {
            DescriptorSetCombinedImageSampler:: layoutBindings(stageFlags[INPUT_RENDER]),
            DescriptorSetUniformBuffer::        layoutBindings(stageFlags[TONE_MAPPING_PARAMS]),
            DescriptorSetUniformBuffer::        layoutBindings(stageFlags[FINISHING_PARAMS])
        }
    )
{
    for (size_t i = 0; i < stageFlags.size(); ++i) {
        assert(stageFlags[i] & stageFlagsForParam(static_cast<Params>(i)));
    }
}


void PipelineToSRGB::cmdRender(
    VkCommandBuffer commandBuffer,
    const DescriptorSetCombinedImageSampler& input,
    const DescriptorSetUniformBuffer& toneMappingParams,
    const DescriptorSetUniformBuffer& finishingParams,
    VkImageView target) const
{
    input.bind(
        commandBuffer,
        VK_PIPELINE_BIND_POINT_GRAPHICS,
        pipelineLayout(),
        SET_IMAGE
    );

    toneMappingParams.bind(
        commandBuffer,
        VK_PIPELINE_BIND_POINT_GRAPHICS,
        pipelineLayout(),
        SET_PARAMS
    );

    finishingParams.bind(
        commandBuffer,
        VK_PIPELINE_BIND_POINT_GRAPHICS,
        pipelineLayout(),
        SET_FINISHING_PARAMS
    );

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
