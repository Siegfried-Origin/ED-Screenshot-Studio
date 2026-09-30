#include <pipeline/bloom/PipelineBloomDownscale.h>

#include <shader/bloom/bloom_downscale.frag.h>
#include <shader/bindings/bloom/bloom.h>

#include <cassert>


PipelineBloomDownscale::PipelineBloomDownscale(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    VkFormat outputFormat,
    const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags,
    bool enableKarisAverage)
    : IPipelineQuad(
        "PipelineBloomDownscale",
        device,
        pipelineCache,
        { outputFormat },
        bloom_downscale_frag_size,
        bloom_downscale_frag,
        {
            DescriptorSetCombinedImageSampler::layoutBindings(stageFlags[INPUT_IMAGE])
        },
        {}, // Push constant
        {   // Specialization Entries
            { BLOOM_CONSTANT_enableKarisAverage, 0, sizeof(VkBool32) }
        },
        {   // Specialization Data (VkBool32, little-endian)
            static_cast<uint8_t>(enableKarisAverage ? 1 : 0), 0, 0, 0
        }
    )
{
    for (size_t i = 0; i < stageFlags.size(); ++i) {
        assert(stageFlags[i] & stageFlagsForParam(static_cast<Params>(i)));
    }
}


PipelineBloomDownscale::~PipelineBloomDownscale()
{
}


void PipelineBloomDownscale::cmdRender(
    VkCommandBuffer                             commandBuffer,
    const DescriptorSetCombinedImageSampler&    input,
    VkImageView                                 target) const
{
    input.bind(
        commandBuffer,
        VK_PIPELINE_BIND_POINT_GRAPHICS,
        pipelineLayout(),
        SET_IMAGE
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
