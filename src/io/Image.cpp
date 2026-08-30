#include <io/Image.h>


using namespace io;

void Image::load_tiff(
    const std::filesystem::path& filepath,
    std::vector<float>& rgb,
    std::vector<float>& z,
    uint32_t& width, uint32_t& height)
{
    // TODO: load the tiff file

    rgb.resize(3 * width * height);
    z.resize(width * height);
}


void Image::save_image_ldr(
    const std::filesystem::path& filepath,
    const std::vector<uint8_t>& rgb,
    uint32_t width, uint32_t height)
{
}