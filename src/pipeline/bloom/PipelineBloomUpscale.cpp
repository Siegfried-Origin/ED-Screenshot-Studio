#include <pipeline/bloom/PipelineBloomUpscale.h>

#include <shader/bloom/bloom_upscale.frag.h>
#include <shader/bindings/bloom/bloom.h>

#include <vkutils/util.h>

#include <cassert>
#include <cstring>
#include <vector>


namespace
{
    std::vector<uint8_t> specializationData(float filterRadius)
    {
        std::vector<uint8_t> data(sizeof(float));
        std::memcpy(data.data(), &filterRadius, sizeof(float));
        return data;
    }
}


PipelineBloomUpscale::PipelineBloomUpscale(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    VkFormat outputFormat,
    const std::array<VkShaderStageFlags, N_PARAMS>& stageFlags,
    float filterRadius)
    : IPipelineQuad(
        "PipelineBloomUpscale",
        device,
        pipelineCache,
        { outputFormat },
        bloom_upscale_frag_size,
        bloom_upscale_frag,
        {
            DescriptorSetCombinedImageSampler::layoutBindings(stageFlags[INPUT_IMAGE])
        },
        {}, // Push constant
        {   // Specialization Entries
            { BLOOM_CONSTANT_filterRadius, 0, sizeof(float) }
        },
        specializationData(filterRadius)
    )
{
    for (size_t i = 0; i < stageFlags.size(); ++i) {
        assert(stageFlags[i] & stageFlagsForParam(static_cast<Params>(i)));
    }
}


PipelineBloomUpscale::~PipelineBloomUpscale()
{
}


void PipelineBloomUpscale::cmdRender(
    VkCommandBuffer                             commandBuffer,
    const DescriptorSetCombinedImageSampler&    input,
    VkImageView                                 target,
    bool blend) const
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

        blend ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR, // loadOp
        VK_ATTACHMENT_STORE_OP_STORE,                            // storeOp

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


void PipelineBloomUpscale::createPipeline()
{
    _renderingExtent = { _width, _height };

    // Specialization if any
    const uint32_t nSpecializationEntries = (uint32_t)_specializationMapEntries.size();
    const uint32_t nSpecializationData    = (uint32_t)_specializationData.size();

    const VkSpecializationInfo specializationInfo = {
        nSpecializationEntries,
        (nSpecializationEntries > 0) ? _specializationMapEntries.data() : nullptr,
        nSpecializationData,
        (nSpecializationData > 0) ? _specializationData.data() : nullptr
    };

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
            (nSpecializationEntries > 0) ? &specializationInfo : nullptr    // pSpecializationInfo
        }
    };

    // Geometry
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

    const VkPipelineRasterizationStateCreateInfo rasterizationStateCreateInfo = {
        VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,         // sType
        nullptr,                                                            // pNext
        0,                                                                  // flags
        VK_FALSE,                                                           // depthClampEnable
        VK_FALSE,                                                           // rasterizedDiscardEnable
        VK_POLYGON_MODE_FILL,                                               // polygonMode
        VK_CULL_MODE_BACK_BIT,                                              // cullMode
        VK_FRONT_FACE_CLOCKWISE,                                            // frontFace
        VK_FALSE, 0.f, 0.f, 0.f,                                            // depthBias
        1.f                                                                 // lineWidth
    };

    // Rendering area
    const VkViewport viewport = {
        0.f, 0.f,                                                           // x, y
        (float)_renderingExtent.width,                                      // width
        (float)_renderingExtent.height,                                     // height
        0.f, 1.f                                                            // minDepth, maxDepth
    };

    const VkRect2D scissor = {
        {0, 0},                                                             // offset
        _renderingExtent                                                    // extent
    };

    const VkPipelineViewportStateCreateInfo viewportStateCreateInfo = {
        VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, nullptr,     // sType, pNext
        0,                                                                  // flags
        1, &viewport,                                                       // viewports
        1, &scissor                                                         // scissors
    };

    // Fragment processing
    std::vector<VkPipelineColorBlendAttachmentState> colorBlendAttachmentState(_outputFormats.size());

    for (size_t iAttachment = 0; iAttachment < _outputFormats.size(); iAttachment++) {
        colorBlendAttachmentState[iAttachment] = {
            VK_TRUE,                                                        // blendEnable
            VK_BLEND_FACTOR_ONE,                                            // srcColorBlendFactor
            VK_BLEND_FACTOR_ONE,                                            // dstColorBlendFactor
            VK_BLEND_OP_ADD,                                                // colorBlendOp
            VK_BLEND_FACTOR_ONE,                                            // srcAlphaBlendFactor
            VK_BLEND_FACTOR_ZERO,                                           // dstAlphaBlendFactor
            VK_BLEND_OP_ADD,                                                // alphaBlendOp
            VK_COLOR_COMPONENT_R_BIT |
            VK_COLOR_COMPONENT_G_BIT |
            VK_COLOR_COMPONENT_B_BIT |
            VK_COLOR_COMPONENT_A_BIT                                        // colorWriteMask
        };
    }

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

    const VkBool32 stencilTestEnable = (_stencilFormat != VK_FORMAT_UNDEFINED) ? VK_TRUE : VK_FALSE;

    const VkStencilOpState stencilOpState = {
        VK_STENCIL_OP_KEEP,     // failOp
        VK_STENCIL_OP_KEEP,     // passOp
        VK_STENCIL_OP_KEEP,     // depthFailOp
        VK_COMPARE_OP_EQUAL,    // compareOp
        0xFF,                   // compareMask
        0,                      // writeMask
        0                       // reference
    };

    // We need to enable depth test to write it
    const VkBool32 writeDepth = (_depthFormat != VK_FORMAT_UNDEFINED) ? VK_TRUE : VK_FALSE;

    const VkPipelineDepthStencilStateCreateInfo depthStencilStateCreateInfo = {
        VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO, nullptr,// sType, pNext
        0,                                                                  // flags
        writeDepth,                                                         // depthTestEnable
        writeDepth,                                                         // depthWriteEnable
        VK_COMPARE_OP_ALWAYS,                                               // depthCompareOp
        VK_FALSE,                                                           // depthBoundsTestEnable
        stencilTestEnable,                                                  // stencilTestEnable
        stencilOpState,                                                     // front
        {},                                                                 // back
        0.f,                                                                // minDepthBounds
        1.f,                                                                // maxDepthBounds
    };

    const VkPipelineColorBlendStateCreateInfo colorBlendStateCreateInfo = {
        VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, nullptr,  // sType, pNext
        0,                                                                  // flags
        VK_FALSE, VK_LOGIC_OP_AND,                                          // logicOp
        (uint32_t)colorBlendAttachmentState.size(),                         // attachmentsCount
        colorBlendAttachmentState.data(),                                   // attachments
        {0.f, 0.f, 0.f, 0.f}                                                // blendConstants
    };

    // Dynamic state
    struct VkPipelineRenderingCreateInfo pipelineRenderingCreateInfo = {
        VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, nullptr,          // sType, pNext
        0,                                                                  // viewMask
        (uint32_t)_outputFormats.size(),
        _outputFormats.data(),                                              // colorAttachmentCount, pColorAttachmentFormats
        _depthFormat,                                                       // depthAttachmentFormat
        _stencilFormat                                                      // stencilAttachmentFormat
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
