#pragma once

#include <cstdint>
#include <vector>


// Rotates decoded images by quarter turns (portrait screenshots)
struct ImageRotate
{
    // 'quarterTurns': counterclockwise quarter turns, any value (taken modulo 4).
    // 'data' holds width * height * channels interleaved values. Width and
    // height are swapped for odd turns.
    static void rotate(std::vector<float>& data, uint32_t& width, uint32_t& height, uint32_t channels, int quarterTurns);
};
