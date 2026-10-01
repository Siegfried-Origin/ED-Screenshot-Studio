find_package(Vulkan REQUIRED)

# Shader compilation tool
function(compile_shader shader_source shader_output)
    set(src_input "${CMAKE_CURRENT_SOURCE_DIR}/${shader_source}")
    set(spirv "${CMAKE_CURRENT_BINARY_DIR}/${shader_source}.spv")
    set(output_full "${CMAKE_CURRENT_BINARY_DIR}/${shader_output}")

    get_filename_component(spirv_dir "${spirv}" DIRECTORY)
    get_filename_component(output_dir "${output_full}" DIRECTORY)

    add_custom_command(
        OUTPUT ${spirv}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${spirv_dir}
        COMMAND
            Vulkan::glslc ${src_input}
            --target-env=vulkan1.4
            -I${CMAKE_CURRENT_SOURCE_DIR}/shader
            -I${CMAKE_SOURCE_DIR}/3rdparty/smaa
            -o ${spirv}
        DEPENDS ${src_input}
        COMMENT "Compiling ${shader_source}"
        VERBATIM
    )

    add_custom_command(
        OUTPUT ${output_full}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${output_dir}
        COMMAND spirv-to-header ${spirv} ${output_full}
        DEPENDS spirv-to-header ${spirv}
        COMMENT "Generating ${shader_output}"
        VERBATIM
    )
endfunction()

set(SHADERS
    shader/exposure.frag
    shader/mix.frag
    shader/quad.vert
    shader/standard_adjustments.frag
    shader/to_HDR.frag
    shader/to_sRGB.frag

    shader/bloom/bloom_downscale.frag
    shader/bloom/bloom_upscale.frag

    shader/smaa/smaa_edge_detection.frag
    shader/smaa/smaa_blending_weight.frag
    shader/smaa/smaa_neighborhood_blending.frag
)

foreach(SHADER ${SHADERS})
    compile_shader(${SHADER} "${SHADER}.h")
    list(APPEND GENERATED_SHADER_HEADERS "${CMAKE_CURRENT_BINARY_DIR}/${SHADER}.h")
endforeach()

set(ED_SCREENSHOT_STUDIO_SRC
    main.cpp
    app/GUIBase.cpp
    app/GUI.cpp

    descriptor/IDescriptorSet.cpp
    descriptor/DescriptorSetCombinedImageSampler.cpp
    descriptor/DescriptorSetSampler.cpp
    descriptor/DescriptorSetStorageBuffer.cpp
    descriptor/DescriptorSetStorageImage.cpp
    descriptor/DescriptorSetUniformBuffer.cpp

    io/Document.cpp
    io/Image.cpp

    pipeline/IPipeline.cpp
    pipeline/IPipelineGraphics.cpp
    pipeline/IPipelineQuad.cpp
    pipeline/PipelineExposure.cpp
    pipeline/PipelineMix.cpp
    pipeline/PipelineStandardAdjustments.cpp
    pipeline/PipelineToHDR.cpp
    pipeline/PipelineToSRGB.cpp

    pipeline/bloom/PipelineBloomDownscale.cpp
    pipeline/bloom/PipelineBloomUpscale.cpp

    pipeline/smaa/PipelineSMAAEdgeDetection.cpp
    pipeline/smaa/PipelineSMAABlendingWeight.cpp
    pipeline/smaa/PipelineSMAANeighborhoodBlending.cpp

    renderer/ImageProcessingRenderer.cpp

    renderpass/IRenderPass.cpp
    renderpass/Bloom.cpp
    renderpass/SMAA.cpp

    vkutils/Buffer.cpp
    vkutils/CommandPool.cpp
    vkutils/ComputeShader.cpp
    vkutils/DescriptorPool.cpp
    vkutils/Device.cpp
    vkutils/Image.cpp
    vkutils/Instance.cpp
    vkutils/PipelineCache.cpp
    vkutils/Swapchain.cpp
    vkutils/util.cpp

    ${GENERATED_SHADER_HEADERS}
)

if (WIN32)
    add_executable(EDScreenshotStudio WIN32 ${ED_SCREENSHOT_STUDIO_SRC})
else()
    add_executable(EDScreenshotStudio ${ED_SCREENSHOT_STUDIO_SRC})
endif()

target_include_directories(EDScreenshotStudio PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/shader)
target_include_directories(EDScreenshotStudio PRIVATE ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR})
target_compile_definitions(EDScreenshotStudio PRIVATE UNICODE _UNICODE)

target_link_libraries(EDScreenshotStudio PRIVATE SDL3::SDL3 Vulkan::Vulkan imgui zlib tiff tinyexr)
target_include_directories(EDScreenshotStudio PRIVATE ${CMAKE_SOURCE_DIR}/3rdparty/tinyexr)
target_include_directories(EDScreenshotStudio PRIVATE ${CMAKE_SOURCE_DIR}/3rdparty/stb)
target_include_directories(EDScreenshotStudio PRIVATE ${CMAKE_SOURCE_DIR}/3rdparty/smaa)

install(TARGETS EDScreenshotStudio DESTINATION .)
