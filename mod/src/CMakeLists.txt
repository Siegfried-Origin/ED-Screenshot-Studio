# Image decoding and file writers: no Windows dependency, shared with the tests
add_library(EDScreenshotIO STATIC
    io/CameraMetadata.cpp
    io/ImageMetadata.cpp
    io/PixelDecode.cpp
    io/ImageRotate.cpp
    io/TiffWriter.cpp
    io/ExrWriter.cpp
)

target_include_directories(EDScreenshotIO PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(EDScreenshotIO PRIVATE tinyexr miniz)

if (MSVC)
    target_compile_options(EDScreenshotIO PRIVATE /W4 /permissive- /utf-8)
endif()

if (NOT WIN32)
    # The add-on itself only builds for Windows
    return()
endif()

# Compute shaders, compiled to headers included by the add-on
file(GLOB WINDOWS_KITS_BIN_DIRS LIST_DIRECTORIES true "$ENV{ProgramFiles\(x86\)}/Windows Kits/10/bin/10.*")
list(SORT WINDOWS_KITS_BIN_DIRS ORDER DESCENDING)
list(TRANSFORM WINDOWS_KITS_BIN_DIRS APPEND "/x64")

find_program(FXC fxc HINTS ${WINDOWS_KITS_BIN_DIRS} REQUIRED)

set(SHADER_HEADER_DIR ${CMAKE_CURRENT_BINARY_DIR}/shaders)
set(SHADER_HEADERS)

function(add_shader NAME VARIABLE)
    set(source ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${NAME}.hlsl)
    set(header ${SHADER_HEADER_DIR}/${NAME}.h)

    add_custom_command(
        OUTPUT ${header}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${SHADER_HEADER_DIR}
        COMMAND ${FXC} /nologo /O3 /T cs_5_0 /E main /Vn ${VARIABLE} /Fh ${header} ${source}
        DEPENDS ${source}
        COMMENT "Compiling ${NAME}.hlsl"
        VERBATIM)

    set(SHADER_HEADERS ${SHADER_HEADERS} ${header} PARENT_SCOPE)
endfunction()

add_shader(TileAccumulate g_tileAccumulate)
add_shader(TileResolve g_tileResolve)

add_library(EDScreenshot SHARED
    main.cpp
    Addon.cpp
    CameraTracker.cpp
    Config.cpp
    Overlay.cpp
    SceneTracker.cpp
    capture/CaptureManager.cpp
    capture/GpuReadback.cpp
    capture/HdCapture.cpp
    capture/ImageWriter.cpp
    util/FileUtil.cpp
    ${SHADER_HEADERS}
    ${CMAKE_CURRENT_BINARY_DIR}/Version.rc
)

if (EDSCREENSHOT_EXPERIMENTAL_CAMERA)
    target_sources(EDScreenshot PRIVATE Horizon.cpp RollPatcher.cpp)
    target_compile_definitions(EDScreenshot PRIVATE EDSCREENSHOT_EXPERIMENTAL_CAMERA)
endif()

configure_file(Version.rc.in ${CMAKE_CURRENT_BINARY_DIR}/Version.rc @ONLY)

target_include_directories(EDScreenshot PRIVATE ${SHADER_HEADER_DIR})

target_compile_definitions(EDScreenshot PRIVATE
    WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE
    EDSCREENSHOT_VERSION_STRING="${EDSCREENSHOT_VERSION_STRING}"
    EDSCREENSHOT_AUTHOR="${EDSCREENSHOT_AUTHOR}"
    EDSCREENSHOT_URL="${EDSCREENSHOT_URL}")
target_compile_options(EDScreenshot PRIVATE /W4 /permissive- /utf-8)
target_link_libraries(EDScreenshot PRIVATE EDScreenshotIO reshade_api d3d11)

# ReShade loads 64-bit add-ons with the .addon64 extension
set_target_properties(EDScreenshot PROPERTIES SUFFIX ".addon64")

install(TARGETS EDScreenshot RUNTIME DESTINATION .)
