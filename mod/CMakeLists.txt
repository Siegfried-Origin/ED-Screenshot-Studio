cmake_minimum_required(VERSION 3.20)

project(EDScreenshot LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(EDSCREENSHOT_BUILD_TESTS "Build the image writer tests" ON)

if (WIN32 AND NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Elite Dangerous is 64-bit: configure with -A x64")
endif()

set(EDSCREENSHOT_AUTHOR "Siegfried-Origin")
set(EDSCREENSHOT_URL "https://github.com/Siegfried-Origin/EDScreenshot")

include(cmake/Version.cmake)
include(cmake/Dependencies.cmake)

add_subdirectory(src)

if (EDSCREENSHOT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
