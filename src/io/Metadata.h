#pragma once

#include <filesystem>
#include <string>
#include <vector>


namespace io
{
    // Description of an exported image, for the photo libraries and the
    // websites. The texts are in UTF-8, the unknown parts are empty.
    struct ImageMetadata
    {
        std::string title;
        std::vector<std::string> keywords;
        std::string dateTime;       // ISO 8601, e.g. 2026-12-21T19:22:17

        bool empty() const { return title.empty() && keywords.empty() && dateTime.empty(); }
    };

    // Adds the metadata, in XMP format, to an existing JPEG, PNG or TIFF file.
    // The files of another format are left as is. An exception is thrown on
    // failure.
    void embedMetadata(const std::filesystem::path& filepath, const ImageMetadata& metadata);
}
