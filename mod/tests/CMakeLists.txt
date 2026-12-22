add_executable(ImageIOTest ImageIOTest.cpp)
target_link_libraries(ImageIOTest PRIVATE EDScreenshotIO)

add_test(NAME ImageIOTest COMMAND ImageIOTest ${CMAKE_CURRENT_BINARY_DIR})
