add_subdirectory(SDL)
add_subdirectory(imgui)
add_subdirectory(zlib)
add_subdirectory(libtiff)
add_subdirectory(tinyexr)

# Reads and writes the EXR files with several threads
target_compile_definitions(tinyexr PRIVATE TINYEXR_USE_THREAD=1)
