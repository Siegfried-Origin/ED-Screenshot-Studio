# Writes the content of a file in a C++ header, as an array of bytes:
#
#   embed_file(resources/file.jpg resources/file.jpg.h FILE_JPG)
#
# The source is relative to the current source directory, the header to the
# current binary directory.
function(embed_file source header name)
    set(source_full "${CMAKE_CURRENT_SOURCE_DIR}/${source}")

    # The header follows the changes of the file.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${source_full})

    file(READ ${source_full} content HEX)
    string(REGEX REPLACE "(..)" "0x\\1," content "${content}")

    file(GENERATE
        OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${header}
        CONTENT "#pragma once\n\n// Generated from ${source}\ninline constexpr unsigned char ${name}[] = {${content}};\n"
    )
endfunction()
