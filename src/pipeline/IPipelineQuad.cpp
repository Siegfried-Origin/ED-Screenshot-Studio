#include <pipeline/IPipelineQuad.h>

#include <shader/quad.vert.h>

#include <vkutils/util.h>


IPipelineQuad::IPipelineQuad(
    GPU::Device* pDevice,
    GPU::PipelineCache* pPipelineCache,
    uint32_t width, uint32_t height,
    const std::vector<VkFormat>& outputFormats,
    size_t codeSizeFrag, const uint32_t* pCodeFrag,
    const std::vector<std::vector<VkDescriptorSetLayoutBinding>>& descriptorSetLayoutBindings,
    const std::vector<VkPushConstantRange>& pushConstantRange,
    const std::vector<VkSpecializationMapEntry>& specializationMapEntries,
    const std::vector<uint8_t>& specializationData,
    VkFormat depthFormat,
    VkFormat stencilFormat,
    uint32_t stencilReference)
    : IPipelineGraphics(
        pDevice,
        pPipelineCache)
    , _outputFormats(outputFormats)
    , _specializationMapEntries(specializationMapEntries)
    , _specializationData(specializationData)
    , _depthFormat(depthFormat)
    , _stencilFormat(stencilFormat)
    , _stencilReference(stencilReference)
{
    createPipelineLayout(codeSizeFrag, pCodeFrag, descriptorSetLayoutBindings, pushConstantRange);
    resize(width, height, outputFormats);
}


IPipelineQuad::~IPipelineQuad()
{
    destroyPipeline();
    destroyPipelineLayout();
}


void IPipelineQuad::resize(uint32_t width, uint32_t height)
{
    resize(width, height, _outputFormats);
}


void IPipelineQuad::resize(uint32_t width, uint32_t height, VkFormat outputFormat)
{
    resize(width, height, std::vector<VkFormat>{ outputFormat });
}


void IPipelineQuad::resize(uint32_t width, uint32_t height, const std::vector<VkFormat>& outputFormats)
{
    _width = width;
    _height = height;
    _outputFormats = outputFormats;

    destroyPipeline();
    createPipeline();
}


void IPipelineQuad::createPipelineLayout(
    size_t codeSizeFrag, const uint32_t* pCodeFrag,
    const std::vector<std::vector<VkDescriptorSetLayoutBinding>>& descriptorSetLayoutBindings,
    const std::vector<VkPushConstantRange>& pushConstantRange)
{
    // Shader stages
    const VkShaderModuleCreateInfo vertexShaderModuleCreateInfo = {
        VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr,   // sType, pNext
        0,                                                      // flags
        quad_vert_size,                                         // codeSize
        quad_vert                                               // pCode
    };

    const VkShaderModuleCreateInfo fragmentShaderModuleCreateInfo = {
        VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr,   // sType, pNext
        0,                                                      // flags
        codeSizeFrag,                                           // codeSize
        pCodeFrag                                               // pCode
    };

    VK_THROW_IF_FAILED(vkCreateShaderModule(_rDevice->device(), &vertexShaderModuleCreateInfo, nullptr, &_vertexShaderModule));
    VK_THROW_IF_FAILED(vkCreateShaderModule(_rDevice->device(), &fragmentShaderModuleCreateInfo, nullptr, &_fragmentShaderModule));

    // Pipeline layout
    IPipelineGraphics::createPipelineLayout(
        descriptorSetLayoutBindings,                // descriptorSetLayoutBindings
        pushConstantRange
    );
}


void IPipelineQuad::destroyPipelineLayout()
{
    IPipelineGraphics::destroyPipelineLayout();

    // Shader modules
    vkDestroyShaderModule(_rDevice->device(), _vertexShaderModule, nullptr);
    vkDestroyShaderModule(_rDevice->device(), _fragmentShaderModule, nullptr);
}


void IPipelineQuad::createPipeline()
{
    _renderingExtent = { _width, _height };

    // Specialization if any
    const uint32_t nSpecializationEntries = (uint32_t)_specializationMapEntries.size();
    const uint32_t nSpecializationData = (uint32_t)_specializationData.size();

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
            &specializationInfo                                             // pSpecializationInfo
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
            VK_FALSE,                                                       // blendEnable
            VK_BLEND_FACTOR_SRC_COLOR,                                      // srcColorBlendFactor
            VK_BLEND_FACTOR_DST_COLOR,                                      // dstColorBlendFactor
            VK_BLEND_OP_ADD,                                                // colorBlendOp
            VK_BLEND_FACTOR_SRC_ALPHA,                                      // srcAlphaBlendFactor
            VK_BLEND_FACTOR_DST_ALPHA,                                      // dstAlphaBlendFactor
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
        _stencilReference       // reference
    };

    // We need to enable depth test to write it
    const VkBool32 writeDepth = (_depthFormat != VK_FORMAT_UNDEFINED) ? VK_TRUE : VK_FALSE;

    const VkPipelineDepthStencilStateCreateInfo depthStencilStateCreateInfo = {
        VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO, nullptr,// sType, pNext
        0,                                                                  // flags
        writeDepth,                                                         // depthTestEnable
        writeDepth,                                                         // depthWriteEnable
        (writeDepth) ? VK_COMPARE_OP_ALWAYS : VK_COMPARE_OP_NEVER,          // depthCompareOp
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


void IPipelineQuad::destroyPipeline()
{
    IPipelineGraphics::destroyPipeline();
}