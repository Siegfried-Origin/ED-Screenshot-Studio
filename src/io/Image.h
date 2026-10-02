#pragma once

#include <filesystem>
#include <string>
#include <vector>
#include <cstdint>


namespace io
{
    // File extension in lower case, including the dot (e.g. ".tiff").
    std::string lowercaseExtension(const std::filesystem::path& filepath);

    class Image
    {
    public:
        // Reads a screenshot taken with ED Screenshot or saved from this program
        // in TIFF format.
        static void load_tiff(
            const std::filesystem::path& filepath,
            std::vector<float>& rgb,
            std::vector<float>& z,
            uint32_t& width, uint32_t& height,
            bool& hasZBuffer
        );

        // Write a TIFF file with the ZBuffer if present.
        static void save_tiff(
            const std::filesystem::path& filepath,
            const std::vector<float>& rgb,
            const std::vector<float>& z,
            uint32_t width, uint32_t height
        );

        // Reads a screenshot taken with ED Screenshot or saved from this program
        // in EXR format.
        static void load_exr(
            const std::filesystem::path& filepath,
            std::vector<float>& rgb,
            std::vector<float>& z,
            uint32_t& width, uint32_t& height,
            bool& hasZBuffer
        );

        // Write a EXR file with the ZBuffer if present.
        static void save_exr(
            const std::filesystem::path& filepath,
            const std::vector<float>& rgb,
            const std::vector<float>& z,
            uint32_t width, uint32_t height
        );

        static void save_image_ldr(
            const std::filesystem::path& filepath,
            const std::vector<uint8_t>& rgb,
            uint32_t width, uint32_t height
        );
    };
};