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

        // Write a TIFF file with the ZBuffer if present. settings and camera, if
        // any, are stored in the metadata (see load_settings(), load_camera()).
        static void save_tiff(
            const std::filesystem::path& filepath,
            const std::vector<float>& rgb,
            const std::vector<float>& z,
            uint32_t width, uint32_t height,
            const std::string& settings = {},
            const std::string& camera = {}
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

        // Write a EXR file with the ZBuffer if present. With settings, stored
        // in the metadata (see load_settings()), the image is an original to
        // edit again: it is kept at full precision. camera: see load_camera().
        static void save_exr(
            const std::filesystem::path& filepath,
            const std::vector<float>& rgb,
            const std::vector<float>& z,
            uint32_t width, uint32_t height,
            const std::string& settings = {},
            const std::string& camera = {}
        );

        // Reads the settings stored in the metadata of a TIFF or EXR file
        // saved from this program. Empty when there is none.
        static std::string load_settings(const std::filesystem::path& filepath);

        // Reads the camera of the game stored by the ED Screenshot mod in the
        // metadata of a TIFF or EXR file. Empty when there is none. This text
        // is not interpreted, only kept when the image is saved again.
        static std::string load_camera(const std::filesystem::path& filepath);

        // Replaces the settings stored in the metadata of a TIFF or EXR file,
        // none when empty. Room is left for them: most of the time, they are
        // written over the previous ones and the file does not grow. Otherwise
        // it is replaced by a copy (see copy_with_settings()).
        static void write_settings(const std::filesystem::path& filepath, const std::string& settings);

        // Copies a TIFF or EXR file, replacing the settings stored in its
        // metadata (see load_settings()). The rest of the file is kept as is:
        // the pixels are neither decoded nor compressed again.
        static void copy_with_settings(
            const std::filesystem::path& source,
            const std::filesystem::path& destination,
            const std::string& settings
        );

        // Reads a reduced, sRGB encoded RGBA version of the image of a TIFF or
        // EXR file, fitting in the given size, without its settings: only the
        // needed part of a TIFF file is read. hasSettings tells if the file
        // holds settings (see load_settings()).
        static void load_thumbnail(
            const std::filesystem::path& filepath,
            uint32_t maxWidth, uint32_t maxHeight,
            std::vector<uint8_t>& rgba,
            uint32_t& width, uint32_t& height,
            bool& hasSettings
        );

        // Reads a reduced version of the image and of the ZBuffer of a TIFF or
        // EXR file, whose longest side is at most maxSize, to be rendered with
        // its settings. z is empty without a ZBuffer. srcWidth and srcHeight
        // receive the size of the whole image.
        static void load_reduced(
            const std::filesystem::path& filepath,
            uint32_t maxSize,
            std::vector<float>& rgb,
            std::vector<float>& z,
            uint32_t& width, uint32_t& height,
            uint32_t& srcWidth, uint32_t& srcHeight
        );

        // Write a sRGB encoded image with 8 bits per channel, in PNG, JPEG,
        // BMP, TGA or TIFF format depending on the file extension. channels: 3
        // for RGB, 4 for RGBA (PNG and TIFF only), not premultiplied.
        static void save_image_ldr(
            const std::filesystem::path& filepath,
            const std::vector<uint8_t>& pixels,
            uint32_t width, uint32_t height,
            uint32_t channels,
            int jpegQuality = 90
        );

        // Same with 16 bits per channel, in PNG or TIFF format.
        static void save_image_ldr(
            const std::filesystem::path& filepath,
            const std::vector<uint16_t>& pixels,
            uint32_t width, uint32_t height,
            uint32_t channels
        );
    };
};