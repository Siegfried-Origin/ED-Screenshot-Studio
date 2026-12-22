# Third party dependencies, downloaded at configure time.
#
# SOURCE_SUBDIR points to a folder without CMakeLists.txt: the sources are
# downloaded but the projects are not added to the build, we only use their
# headers (ReShade, ImGui) or compile the files we need (miniz).

include(FetchContent)

# ReShade add-on API (headers only)
FetchContent_Declare(
    reshade
    GIT_REPOSITORY https://github.com/crosire/reshade.git
    GIT_TAG        v6.8.0
    GIT_SHALLOW    TRUE
    GIT_SUBMODULES ""
    SOURCE_SUBDIR  include
)

# OpenEXR writer (single header) and the miniz deflate library it ships with
FetchContent_Declare(
    tinyexr
    GIT_REPOSITORY https://github.com/syoyo/tinyexr.git
    GIT_TAG        v1.0.13
    GIT_SHALLOW    TRUE
    SOURCE_SUBDIR  deps/miniz
)

# Dear ImGui headers for the ReShade overlay (ReShade provides the
# implementation). The version must be the one ReShade was built with.
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.92.5-docking
    GIT_SHALLOW    TRUE
    SOURCE_SUBDIR  docs
)

FetchContent_MakeAvailable(reshade tinyexr imgui)

add_library(reshade_api INTERFACE)
target_include_directories(reshade_api SYSTEM INTERFACE ${reshade_SOURCE_DIR}/include ${imgui_SOURCE_DIR})

add_library(miniz STATIC ${tinyexr_SOURCE_DIR}/deps/miniz/miniz.c)
target_include_directories(miniz SYSTEM PUBLIC ${tinyexr_SOURCE_DIR}/deps/miniz)

add_library(tinyexr INTERFACE)
target_include_directories(tinyexr SYSTEM INTERFACE ${tinyexr_SOURCE_DIR})
target_link_libraries(tinyexr INTERFACE miniz)
