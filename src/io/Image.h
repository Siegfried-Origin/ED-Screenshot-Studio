#pragma once

#include <filesystem>
#include <vector>
#include <cstdint>


namespace io
{
    class Image
    {
    public:
        static void load_tiff(
            const std::filesystem::path& filepath,
            std::vector<float>& rgb,
            std::vector<float>& z,
            uint32_t& width, uint32_t& height
        );

        static void save_image_ldr(
            const std::filesystem::path& filepath,
            const std::vector<uint8_t>& rgb,
            uint32_t width, uint32_t height
        );
    };
};