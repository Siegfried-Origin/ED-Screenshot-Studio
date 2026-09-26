cmake_minimum_required(VERSION 3.15)

project(EDScreenshotStudio)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(GNUInstallDirs)

# Allow libtiff's find_package(ZLIB) to resolve to the vendored in-tree zlib.
list(PREPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/${CMAKE_INSTALL_BINDIR})
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/${CMAKE_INSTALL_LIBDIR}/plugins)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/${CMAKE_INSTALL_LIBDIR})
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Configuration
set(APP_NAME_STR "ED Screenshot Studio")
if(GIT_TAG)
    set(APP_VERSION_STR "${GIT_TAG}")
else()
    set(APP_VERSION_STR "0.0.0")
endif()

set(APP_IDENTIFIER_STR "siegfried.origin")

configure_file(cmake/config.h.in config.h @ONLY)

# Dependencies configuration (must be set before 3rdparty is built)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build shared libraries" FORCE)
set(ZLIB_USE_STATIC_LIBS ON CACHE BOOL "Use static zlib" FORCE)
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)

# zlib build options (vendored, needed for libtiff Deflate support)
set(ZLIB_BUILD_SHARED ON CACHE BOOL "" FORCE)
set(ZLIB_BUILD_STATIC OFF CACHE BOOL "" FORCE)
set(ZLIB_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(ZLIB_INSTALL OFF CACHE BOOL "" FORCE)

# libtiff feature toggles
set(zlib ON CACHE BOOL "" FORCE)
set(jpeg OFF CACHE BOOL "" FORCE)
set(webp OFF CACHE BOOL "" FORCE)
set(zstd OFF CACHE BOOL "" FORCE)
set(lzma OFF CACHE BOOL "" FORCE)
set(jbig OFF CACHE BOOL "" FORCE)

# Build
add_subdirectory(3rdparty)
add_subdirectory(tools)
add_subdirectory(src)

# CPack
set(CPACK_PACKAGE_NAME "ED Screenshot Studio")
set(CPACK_PACKAGE_VENDOR "Siegfried Origin")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
set(CPACK_GENERATOR "ZIP")
# Remove source, can be problematic on WIN32 with SDL_Mixer
set(CPACK_SOURCE_GENERATOR "")

execute_process(
    COMMAND git describe --tags --abbrev=0
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    OUTPUT_VARIABLE GIT_TAG
    OUTPUT_STRIP_TRAILING_WHITESPACE
)
if(GIT_TAG)
    set(CPACK_PACKAGE_VERSION "${GIT_TAG}")
else()
    set(CPACK_PACKAGE_VERSION "0.0.0")
endif()

include(CPack)
