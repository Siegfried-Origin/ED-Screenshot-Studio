find_package(Vulkan REQUIRED)
include(EmbedFile)

# The paths of the dependencies of the shaders are absolute.
if(POLICY CMP0116)
    cmake_policy(SET CMP0116 NEW)
endif()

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
            -MD -MF ${spirv}.d
            -o ${spirv}
        DEPENDS ${src_input}
        DEPFILE ${spirv}.d      # The files included by the shader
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
    shader/color_grading.frag
    shader/depth_fog.frag
    shader/hdr_output.frag
    shader/luminance_layers.frag
    shader/mix.frag
    shader/quad.vert
    shader/standard_adjustments.frag
    shader/to_hdr.frag
    shader/to_extended_sRGB.frag
    shader/to_sRGB.frag

    shader/bloom/bloom_downscale.frag
    shader/bloom/bloom_upscale.frag

    shader/dof/dof_prepare.frag
    shader/dof/dof_tiles.frag
    shader/dof/dof_background.frag
    shader/dof/dof_gather.frag
    shader/dof/dof_masks.frag
    shader/dof/dof_composite.frag

    shader/histogram/histogram.comp

    shader/cutout/cutout_mask.frag
    shader/cutout/cutout_edges.frag
    shader/cutout/cutout_outline.frag
    shader/cutout/cutout_composite.frag
    shader/cutout/cutout_underlay.frag

    shader/lens/glare_prepare.frag
    shader/lens/glare_streak.comp
    shader/lens/lens_composite.frag
    shader/masks/brush_strokes.vert
    shader/masks/brush_strokes.frag
    shader/masks/mask_overlay.frag

    shader/retouch/retouch.comp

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
    app/AppIcon.cpp
    app/AuthorPortrait.cpp
    app/BatchExporter.cpp
    app/BorderlessWindow.cpp
    app/BuiltInPresets.cpp
    app/CaptureLibrary.cpp
    app/CompositionGrid.cpp
    app/DisplayLuminance.cpp
    app/EditHistory.cpp
    app/ExportSettings.cpp
    app/FileManager.cpp
    app/GUIBase.cpp
    app/GUI.cpp
    app/GUILibrary.cpp
    app/GUIUpdate.cpp
    app/HistogramView.cpp
    app/ImageSettings.cpp
    app/ImageViewer.cpp
    app/LanguageMenu.cpp
    app/LibraryPanel.cpp
    app/MaskTool.cpp
    app/OffscreenRenderer.cpp
    app/PanelSections.cpp
    app/Preferences.cpp
    app/PresetLibrary.cpp
    app/RecentFiles.cpp
    app/RenderSettings.cpp
    app/RetouchSource.cpp
    app/RetouchTool.cpp
    app/SessionRecovery.cpp
    app/ThumbnailCache.cpp
    app/ThumbnailRenderer.cpp
    app/ThumbnailStore.cpp
    app/ToneCurveEditor.cpp
    app/Translation.cpp
    app/TranslationFrench.cpp
    app/UpdateChecker.cpp
    app/Widgets.cpp
    app/WindowPlacement.cpp

    descriptor/IDescriptorSet.cpp
    descriptor/DescriptorSetCombinedImageSampler.cpp
    descriptor/DescriptorSetSampler.cpp
    descriptor/DescriptorSetStorageBuffer.cpp
    descriptor/DescriptorSetStorageImage.cpp
    descriptor/DescriptorSetUniformBuffer.cpp

    io/DateTime.cpp
    io/Document.cpp
    io/FileLock.cpp
    io/FileName.cpp
    io/GameJournal.cpp
    io/Http.cpp
    io/Image.cpp
    io/ImageExport.cpp
    io/Metadata.cpp
    io/TextFile.cpp

    pipeline/IPipeline.cpp
    pipeline/IPipelineCompute.cpp
    pipeline/IPipelineGraphics.cpp
    pipeline/IPipelineQuad.cpp
    pipeline/PipelineColorGrading.cpp
    pipeline/PipelineDepthFog.cpp
    pipeline/PipelineHDROutput.cpp
    pipeline/PipelineLuminanceLayers.cpp
    pipeline/PipelineMix.cpp
    pipeline/PipelineStandardAdjustments.cpp
    pipeline/PipelineToHDR.cpp
    pipeline/PipelineToSRGB.cpp

    pipeline/bloom/PipelineBloomDownscale.cpp
    pipeline/bloom/PipelineBloomUpscale.cpp

    pipeline/histogram/PipelineHistogram.cpp

    pipeline/dof/PipelineDepthOfFieldBackground.cpp
    pipeline/dof/PipelineDepthOfFieldComposite.cpp
    pipeline/dof/PipelineDepthOfFieldGather.cpp
    pipeline/dof/PipelineDepthOfFieldMasks.cpp
    pipeline/dof/PipelineDepthOfFieldPrepare.cpp
    pipeline/dof/PipelineDepthOfFieldTiles.cpp

    pipeline/lens/PipelineGlarePrepare.cpp
    pipeline/lens/PipelineGlareStreak.cpp
    pipeline/lens/PipelineLensComposite.cpp
    pipeline/cutout/PipelineCutoutMask.cpp
    pipeline/cutout/PipelineCutoutEdges.cpp
    pipeline/cutout/PipelineCutoutOutline.cpp
    pipeline/cutout/PipelineCutoutComposite.cpp
    pipeline/cutout/PipelineCutoutUnderlay.cpp

    pipeline/masks/PipelineBrushStrokes.cpp
    pipeline/masks/PipelineMaskOverlay.cpp

    pipeline/retouch/PipelineRetouch.cpp

    pipeline/smaa/PipelineSMAAEdgeDetection.cpp
    pipeline/smaa/PipelineSMAABlendingWeight.cpp
    pipeline/smaa/PipelineSMAANeighborhoodBlending.cpp

    renderer/ImageProcessingRenderer.cpp
    renderer/ToneCurve.cpp

    renderpass/IRenderPass.cpp
    renderpass/Bloom.cpp
    renderpass/BrushMasks.cpp
    renderpass/Cutout.cpp
    renderpass/Histogram.cpp
    renderpass/DepthOfField.cpp
    renderpass/Glare.cpp
    renderpass/HDROutput.cpp
    renderpass/Retouch.cpp
    renderpass/SMAA.cpp

    vkutils/Buffer.cpp
    vkutils/CommandPool.cpp
    vkutils/DescriptorPool.cpp
    vkutils/Device.cpp
    vkutils/Image.cpp
    vkutils/Instance.cpp
    vkutils/PipelineCache.cpp
    vkutils/Swapchain.cpp
    vkutils/util.cpp

    ${GENERATED_SHADER_HEADERS}
)

# Images shown by the application
embed_file(resources/author.jpg resources/author.jpg.h AUTHOR_JPG)
embed_file(resources/icon.png resources/icon.png.h ICON_PNG)

if (WIN32)
    # Icon of the executable (also used by SDL as the window icon)
    list(APPEND ED_SCREENSHOT_STUDIO_SRC resources/app.rc)

    add_executable(EDScreenshotStudio WIN32 ${ED_SCREENSHOT_STUDIO_SRC})
else()
    add_executable(EDScreenshotStudio ${ED_SCREENSHOT_STUDIO_SRC})
endif()

target_include_directories(EDScreenshotStudio PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/shader)
target_include_directories(EDScreenshotStudio PRIVATE ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_BINARY_DIR})
target_compile_definitions(EDScreenshotStudio PRIVATE UNICODE _UNICODE)

if (MSVC)
    # The translations are UTF-8 strings (app/TranslationFrench.cpp)
    target_compile_options(EDScreenshotStudio PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8>)
endif()

target_link_libraries(EDScreenshotStudio PRIVATE SDL3::SDL3 Vulkan::Vulkan imgui zlib tiff tinyexr)

if (WIN32)
    # SetWindowSubclass (app/BorderlessWindow.cpp)
    target_link_libraries(EDScreenshotStudio PRIVATE comctl32)

    # CreateDXGIFactory1 (app/DisplayLuminance.cpp)
    target_link_libraries(EDScreenshotStudio PRIVATE dxgi)

    # WinHttpOpen (io/Http.cpp)
    target_link_libraries(EDScreenshotStudio PRIVATE winhttp)
else()
    # Only the headers: the library is loaded when it is needed (io/Http.cpp).
    find_package(CURL REQUIRED)
    target_include_directories(EDScreenshotStudio PRIVATE ${CURL_INCLUDE_DIRS})
    target_link_libraries(EDScreenshotStudio PRIVATE ${CMAKE_DL_LIBS})
endif()

target_include_directories(EDScreenshotStudio PRIVATE ${CMAKE_SOURCE_DIR}/3rdparty/tinyexr)
target_include_directories(EDScreenshotStudio PRIVATE ${CMAKE_SOURCE_DIR}/3rdparty/stb)
target_include_directories(EDScreenshotStudio PRIVATE ${CMAKE_SOURCE_DIR}/3rdparty/smaa)

# Files of the installer: cmake --install <build> --component Application
if (WIN32)
    set(DOCUMENTATION_DIR .)

    install(TARGETS EDScreenshotStudio zlib RUNTIME DESTINATION . COMPONENT Application)
else()
    # Content of the AppImage, see installer/linux/build-appimage.sh
    set(DOCUMENTATION_DIR share/doc/ed-screenshot-studio)

    set_target_properties(EDScreenshotStudio PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")

    install(TARGETS EDScreenshotStudio RUNTIME DESTINATION bin COMPONENT Application)
    install(TARGETS zlib LIBRARY DESTINATION lib COMPONENT Application NAMELINK_SKIP)

    # Named after the identifier of the application, which links its window to
    # its icon.
    install(
        FILES ${CMAKE_SOURCE_DIR}/installer/linux/${APP_IDENTIFIER_STR}.desktop
        DESTINATION share/applications
        COMPONENT Application
    )
    install(
        FILES resources/icon.png
        DESTINATION share/icons/hicolor/256x256/apps
        RENAME ${APP_IDENTIFIER_STR}.png
        COMPONENT Application
    )
endif()

install(FILES ${CMAKE_SOURCE_DIR}/LICENSE DESTINATION ${DOCUMENTATION_DIR} RENAME LICENSE.txt COMPONENT Application)
install(FILES ${CMAKE_SOURCE_DIR}/THIRD-PARTY-NOTICES.txt DESTINATION ${DOCUMENTATION_DIR} COMPONENT Application)
