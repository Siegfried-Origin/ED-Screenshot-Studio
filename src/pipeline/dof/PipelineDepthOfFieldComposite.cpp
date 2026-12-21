#include <pipeline/dof/PipelineDepthOfFieldComposite.h>

#include <shader/dof/dof_composite.frag.h>
#include <shader/bindings/dof/dof_composite.h>

#include <cassert>


PipelineDepthOfFieldComposite::PipelineDepthOfFieldComposite(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    VkFormat outputFormat,
    const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags)
    : IPipelineQuad(
        "PipelineDepthOfFieldComposite",
        device,
        pipelineCache,
        { outputFormat },
        dof_composite_frag_size,
        dof_composite_frag,
        {
            DescriptorSetCombinedImageSampler::layoutBindings(stageFlags[INPUT_IMAGE]),
            DescriptorSetCombinedImageSampler::layoutBindings(stageFlags[INPUT_ZBUFFER]),
            DescriptorSetCombinedImageSampler::layoutBindings(stageFlags[INPUT_BACKGROUND]),
            DescriptorSetCombinedImageSampler::layoutBindings(stageFlags[INPUT_FOREGROUND]),
            DescriptorSetCombinedImageSampler::layoutBindings(stageFlags[INPUT_SCATTER]),
            DescriptorSetUniformBuffer::       layoutBindings(stageFlags[DOF_PARAMS])
        }
    )
{
    for (size_t i = 0; i < stageFlags.size(); ++i) {
        assert(stageFlags[i] & stageFlagsForParam(static_cast<Params>(i)));
    }
}


void PipelineDepthOfFieldComposite::cmdRender(
    VkCommandBuffer commandBuffer,
    const DescriptorSetCombinedImageSampler& input,
    const DescriptorSetCombinedImageSampler& zbuffer,
    const DescriptorSetCombinedImageSampler& background,
    const DescriptorSetCombinedImageSampler& foreground,
    const DescriptorSetCombinedImageSampler& scatter,
    const DescriptorSetUniformBuffer& dofParams,
    VkImageView target) const
{
    for (const auto& [set, descriptorSet] : std::vector<std::pair<uint32_t, const IDescriptorSet*>>{
        { SET_IMAGE,      &input },
        { SET_ZBUFFER,    &zbuffer },
        { SET_BACKGROUND, &background },
        { SET_FOREGROUND, &foreground },
        { SET_SCATTER,    &scatter },
        { SET_PARAMS,     &dofParams }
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
