# Version of the add-on, written in the DLL version resource (shown by ReShade)
# and in the log. EDSCREENSHOT_VERSION is set by the release workflow from the
# tag. When empty, the last "vX.Y.Z" tag of the repository is used.
set(EDSCREENSHOT_VERSION "" CACHE STRING "Add-on version, e.g. 1.2.0 (empty: last git tag)")

set(version "${EDSCREENSHOT_VERSION}")

if (version STREQUAL "")
    find_package(Git QUIET)

    if (GIT_FOUND)
        execute_process(
            COMMAND ${GIT_EXECUTABLE} describe --tags --abbrev=0 --match "v[0-9]*"
            WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
            OUTPUT_VARIABLE version
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET)
    endif()
endif()

string(REGEX REPLACE "^v" "" version "${version}")

# Numeric part for the version resource: 1.2.3-beta gives 1, 2, 3
if (version MATCHES "^([0-9]+)(\\.([0-9]+))?(\\.([0-9]+))?")
    set(EDSCREENSHOT_VERSION_MAJOR ${CMAKE_MATCH_1})
    set(EDSCREENSHOT_VERSION_MINOR 0)
    set(EDSCREENSHOT_VERSION_PATCH 0)

    if (CMAKE_MATCH_3)
        set(EDSCREENSHOT_VERSION_MINOR ${CMAKE_MATCH_3})
    endif()

    if (CMAKE_MATCH_5)
        set(EDSCREENSHOT_VERSION_PATCH ${CMAKE_MATCH_5})
    endif()

    set(EDSCREENSHOT_VERSION_STRING "${version}")
else()
    set(EDSCREENSHOT_VERSION_MAJOR 0)
    set(EDSCREENSHOT_VERSION_MINOR 0)
    set(EDSCREENSHOT_VERSION_PATCH 0)
    set(EDSCREENSHOT_VERSION_STRING "dev")
endif()

message(STATUS "ED Screenshot version: ${EDSCREENSHOT_VERSION_STRING}")
