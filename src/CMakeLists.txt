find_package(Vulkan REQUIRED)

# Shader compilation tool
function(compile_shader shader_source shader_output)
    set(src_input "${CMAKE_CURRENT_SOURCE_DIR}/${shader_source}")
    set(spirv "${shader_source}.spv")

    add_custom_command(
        OUTPUT ${spirv}
        COMMAND Vulkan::glslc ${src_input} --target-env=vulkan1.4 -o ${spirv}
        DEPENDS ${src_input}
        COMMENT "Compiling ${shader_source}"
        VERBATIM
    )

    add_custom_command(
        OUTPUT ${shader_output}
        COMMAND spirv-to-header ${spirv} ${shader_output}
        DEPENDS spirv-to-header ${spirv}
        COMMENT "Generating ${shader_output}"
        VERBATIM
    )
endfunction()

set(SHADERS
    shaders/quad.vert
)

foreach(SHADER ${SHADERS})
    compile_shader(${SHADER} "${SHADER}.h")
    list(APPEND GENERATED_SHADER_HEADERS "${SHADER}.h")
endforeach()

set(ED_SCREENSHOT_STUDIO_SRC
    main.cpp
    app/GUIBase.cpp
    app/GUI.cpp
    io/Image.cpp

    vkutils/Buffer.cpp
    vkutils/CommandPool.cpp
    vkutils/ComputeShader.cpp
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

target_include_directories(EDScreenshotStudio PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(EDScreenshotStudio PRIVATE ${CMAKE_BINARY_DIR})
target_compile_definitions(EDScreenshotStudio PRIVATE UNICODE _UNICODE)

target_link_libraries(EDScreenshotStudio PRIVATE SDL3::SDL3 Vulkan::Vulkan imgui)

install(TARGETS EDScreenshotStudio DESTINATION .)
