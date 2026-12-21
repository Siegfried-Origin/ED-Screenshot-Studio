#include <pipeline/dof/PipelineDepthOfFieldScatter.h>

#include <shader/dof/dof_scatter.vert.h>
#include <shader/dof/dof_scatter.frag.h>
#include <shader/bindings/dof/dof_scatter.h>

#include <vkutils/util.h>

#include <cassert>
#include <vector>


PipelineDepthOfFieldScatter::PipelineDepthOfFieldScatter(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    VkFormat outputFormat,
    const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags)
    : IPipelineGraphics(
        "PipelineDepthOfFieldScatter",
        device,
        pipelineCache)
{
    for (size_t i = 0; i < stageFlags.size(); ++i) {
        assert(stageFlags[i] & stageFlagsForParam(static_cast<Params>(i)));
    }

    _outputFormat = outputFormat;

    // Shader stages
    const VkShaderModuleCreateInfo vertexShaderModuleCreateInfo = {
        VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr,   // sType, pNext
        0,                                                      // flags
        dof_scatter_vert_size,                                  // codeSize
        dof_scatter_vert                                        // pCode
    };

    const VkShaderModuleCreateInfo fragmentShaderModuleCreateInfo = {
        VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr,   // sType, pNext
        0,                                                      // flags
        dof_scatter_frag_size,                                  // codeSize
        dof_scatter_frag                                        // pCode
    };

    VK_THROW_IF_FAILED(vkCreateShaderModule(_device.device(), &vertexShaderModuleCreateInfo, nullptr, &_vertexShaderModule));
    VK_THROW_IF_FAILED(vkCreateShaderModule(_device.device(), &fragmentShaderModuleCreateInfo, nullptr, &_fragmentShaderModule));

    // Pipeline layout
    createPipelineLayout(
        {
            DescriptorSetCombinedImageSampler::layoutBindings(stageFlags[INPUT_HIGHLIGHTS]),
            DescriptorSetCombinedImageSampler::layoutBindings(stageFlags[INPUT_IMAGE]),
            DescriptorSetCombinedImageSampler::layoutBindings(stageFlags[INPUT_FOREGROUND]),
            DescriptorSetUniformBuffer::       layoutBindings(stageFlags[DOF_PARAMS])
        },
        {}  // Push constant
    );
}


PipelineDepthOfFieldScatter::~PipelineDepthOfFieldScatter()
{
    destroyPipeline();
    destroyPipelineLayout();

    vkDestroyShaderModule(_device.device(), _vertexShaderModule, nullptr);
    vkDestroyShaderModule(_device.device(), _fragmentShaderModule, nullptr);
}


void PipelineDepthOfFieldScatter::cmdRender(
    VkCommandBuffer commandBuffer,
    const DescriptorSetCombinedImageSampler& highlights,
    const DescriptorSetCombinedImageSampler& input,
    const DescriptorSetCombinedImageSampler& foreground,
    const DescriptorSetUniformBuffer& dofParams,
    VkImageView target) const
{
    for (const auto& [set, descriptorSet] : std::vector<std::pair<uint32_t, const IDescriptorSet*>>{
        { SET_HIGHLIGHTS, &highlights },
        { SET_IMAGE,      &input },
        { SET_FOREGROUND, &foreground },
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

        VK_ATTACHMENT_LOAD_OP_CLEAR,                            // loadOp
        VK_ATTACHMENT_STORE_OP_STORE,                           // storeOp

        {0.f, 0.f, 0.f, 0.f}
    };

    const VkRenderingInfo renderingInfo = {
        VK_STRUCTURE_TYPE_RENDERING_INFO, nullptr, 0,           // sType, pNext, flags
        {                                                       // renderArea
            {0, 0},                                             // offset
            { _width, _height },                                // extent
        },
        1, 0,                                                   // layerCount, viewMask
        1, &colorAttachmentInfo,                                // colorAttachmentCount, pColorAttachments
        nullptr,                                                // pDepthAttachment
        nullptr                                                 // pStencilAttachment
    };

    // One sprite (4 vertices strip) per pixel of the highlights image.
    vkCmdBeginRendering(commandBuffer, &renderingInfo);
    vkCmdDraw(commandBuffer, 4, _width * _height, 0, 0);
    vkCmdEndRendering(commandBuffer);
}


void PipelineDepthOfFieldScatter::createPipeline()
{
    // Shader stages
    const VkPipelineShaderStageCreateInfo pipelineShaderStageCreateInfo[] = {
        {
            VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr,   // sType, pNext
            0,                                                              // flags
            VK_SHADER_STAGE_VERTEX_BIT,                                     // stage
            _vertexShaderModule,                                            // module
            "main",                                                         // pName
            nullptr                                                         // pSpecializationInfo
        },
        {
            VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr,   // sType, pNext
            0,                                                              // flags
            VK_SHADER_STAGE_FRAGMENT_BIT,                                   // stage
            _fragmentShaderModule,                                          // module
            "main",                                                         // pName
            nullptr                                                         // pSpecializationInfo
        }
    };

    // Geometry: generated by the vertex shader
    const VkPipelineVertexInputStateCreateInfo vertexInputStateCreateInfo = {
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, nullptr, // sType, pNext
        0,                                                                  // flags
        0, nullptr,                                                         // vertexBindings
        0, nullptr                                                          // vertexAttributeDescription
    };

    const VkPipelineInputAssemblyStateCreateInfo inputAssemblyStateCreateInfo = {
        VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,        // sType
        nullptr,                                                            // pNext
        0,                                                                  // flags
        VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP,                               // topology
        VK_FALSE                                                            // primitiveRestartEnable
    };

    // The winding of the sprites does not matter.
    const VkPipelineRasterizationStateCreateInfo rasterizationStateCreateInfo = {
        VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,         // sType
        nullptr,                                                            // pNext
        0,                                                                  // flags
        VK_FALSE,                                                           // depthClampEnable
        VK_FALSE,                                                           // rasterizedDiscardEnable
        VK_POLYGON_MODE_FILL,                                               // polygonMode
        VK_CULL_MODE_NONE,                                                  // cullMode
        VK_FRONT_FACE_CLOCKWISE,                                            // frontFace
        VK_FALSE, 0.f, 0.f, 0.f,                                            // depthBias
        1.f                                                                 // lineWidth
    };

    // Rendering area
    const VkViewport viewport = {
        0.f, 0.f,                                                           // x, y
        (float)_width,                                                      // width
        (float)_height,                                                     // height
        0.f, 1.f                                                            // minDepth, maxDepth
    };

    const VkRect2D scissor = {
        {0, 0},                                                             // offset
        { _width, _height }                                                 // extent
    };

    const VkPipelineViewportStateCreateInfo viewportStateCreateInfo = {
        VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, nullptr,     // sType, pNext
        0,                                                                  // flags
        1, &viewport,                                                       // viewports
        1, &scissor                                                         // scissors
    };

    // Fragment processing: additive blending of the sprites
    const VkPipelineColorBlendAttachmentState colorBlendAttachmentState = {
        VK_TRUE,                                                            // blendEnable
        VK_BLEND_FACTOR_ONE,                                                // srcColorBlendFactor
        VK_BLEND_FACTOR_ONE,                                                // dstColorBlendFactor
        VK_BLEND_OP_ADD,                                                    // colorBlendOp
        VK_BLEND_FACTOR_ONE,                                                // srcAlphaBlendFactor
        VK_BLEND_FACTOR_ONE,                                                // dstAlphaBlendFactor
        VK_BLEND_OP_ADD,                                                    // alphaBlendOp
        VK_COLOR_COMPONENT_R_BIT |
        VK_COLOR_COMPONENT_G_BIT |
        VK_COLOR_COMPONENT_B_BIT |
        VK_COLOR_COMPONENT_A_BIT                                            // colorWriteMask
    };

    const VkPipelineMultisampleStateCreateInfo multisampleStateCreateInfo = {
        VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, nullptr,  // sType, pNext
        0,                                                                  // flags
        VK_SAMPLE_COUNT_1_BIT,                                              // rasterizationSamples
        VK_FALSE,                                                           // sampleShadingEnable
        0.f,                                                                // minSampleShading
        nullptr,                                                            // pSampleMask
        VK_FALSE,                                                           // alphaToCoverageEnable
        VK_FALSE                                                            // alphaToOneEnable
    };

    const VkPipelineDepthStencilStateCreateInfo depthStencilStateCreateInfo = {
        VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO, nullptr,// sType, pNext
        0,                                                                  // flags
        VK_FALSE,                                                           // depthTestEnable
        VK_FALSE,                                                           // depthWriteEnable
        VK_COMPARE_OP_NEVER,                                                // depthCompareOp
        VK_FALSE,                                                           // depthBoundsTestEnable
        VK_FALSE,                                                           // stencilTestEnable
        {},                                                                 // front
        {},                                                                 // back
        0.f,                                                                // minDepthBounds
        1.f,                                                                // maxDepthBounds
    };

    const VkPipelineColorBlendStateCreateInfo colorBlendStateCreateInfo = {
        VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, nullptr,  // sType, pNext
        0,                                                                  // flags
        VK_FALSE, VK_LOGIC_OP_AND,                                          // logicOp
        1, &colorBlendAttachmentState,                                      // attachments
        {0.f, 0.f, 0.f, 0.f}                                                // blendConstants
    };

    // Dynamic state
    struct VkPipelineRenderingCreateInfo pipelineRenderingCreateInfo = {
        VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, nullptr,          // sType, pNext
        0,                                                                  // viewMask
        1, &_outputFormat,                                                  // colorAttachmentCount, pColorAttachmentFormats
        VK_FORMAT_UNDEFINED,                                                // depthAttachmentFormat
        VK_FORMAT_UNDEFINED                                                 // stencilAttachmentFormat
    };

    // Note: renderPass is not specified since we are using dynamic rendering
    IPipelineGraphics::createPipeline(
        &pipelineRenderingCreateInfo,                                       // pNext
        C_ARRAY_SIZE(pipelineShaderStageCreateInfo),                        // stageCount
        pipelineShaderStageCreateInfo,                                      // pStages
        &vertexInputStateCreateInfo,                                        // pVertexInputState
        &inputAssemblyStateCreateInfo,                                      // pInputAssemblyState
        nullptr,                                                            // pTessellationState
        &viewportStateCreateInfo,                                           // pViewportState
        &rasterizationStateCreateInfo,                                      // pRasterizationState
        &multisampleStateCreateInfo,                                        // pMultisampleState
        &depthStencilStateCreateInfo,                                       // pDepthStencilState
        &colorBlendStateCreateInfo,                                         // pColorBlendState
        nullptr,                                                            // pDynamicState
        VK_NULL_HANDLE,                                                     // renderPass
        0                                                                   // subpass
    );
}
