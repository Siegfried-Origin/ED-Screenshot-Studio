#include "ImageRotate.h"

#include <algorithm>
#include <utility>


void ImageRotate::rotate(std::vector<float>& data, uint32_t& width, uint32_t& height, uint32_t channels, int quarterTurns)
{
    const int turns = ((quarterTurns % 4) + 4) % 4;

    if (turns == 0 || data.size() != (size_t)width * height * channels) {
        return;
    }

    if (turns == 2) {
        // Half turn: the pixel order is reversed
        const size_t count = (size_t)width * height;

        for (size_t i = 0, j = count - 1; i < j; i++, j--) {
            std::swap_ranges(&data[i * channels], &data[i * channels] + channels, &data[j * channels]);
        }

        return;
    }

    std::vector<float> rotated(data.size());
    const uint32_t rotatedWidth = height;

    for (uint32_t y = 0; y < height; y++) {
        for (uint32_t x = 0; x < width; x++) {
            // Counterclockwise: the right column becomes the top row.
            // Clockwise: the left column becomes the top row.
            const uint32_t rx = turns == 1 ? y : height - 1 - y;
            const uint32_t ry = turns == 1 ? width - 1 - x : x;

            std::copy_n(
                &data[((size_t)y * width + x) * channels],
                channels,
                &rotated[((size_t)ry * rotatedWidth + rx) * channels]);
        }
    }

    data = std::move(rotated);
    std::swap(width, height);
}
