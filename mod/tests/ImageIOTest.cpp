// Checks the pixel decoding and writes sample TIFF and EXR files that can
// be inspected in an image editor. Usage: ImageIOTest <output folder>

#include "io/ExrWriter.h"
#include "io/ImageRotate.h"
#include "io/PixelDecode.h"
#include "io/TiffWriter.h"

#include <cmath>
#include <cstring>
#include <iostream>


namespace
{
    int failures = 0;


    void check(bool condition, const char* what)
    {
        if (!condition) {
            std::cerr << "[FAILED] " << what << std::endl;
            failures++;
        }
    }


    uint32_t packR11G11B10(uint32_t rm, uint32_t re, uint32_t gm, uint32_t ge, uint32_t bm, uint32_t be)
    {
        return rm | (re << 6) | (gm << 11) | (ge << 17) | (bm << 22) | (be << 27);
    }


    void testR11G11B10()
    {
        float r, g, b;

        // 1.0 = exponent 15, mantissa 0. 0.5 = exponent 14. 3.0 = exponent 16, mantissa 0.5
        PixelDecode::decodeR11G11B10Float(packR11G11B10(0, 15, 0, 14, 16, 16), r, g, b);
        check(r == 1.0f && g == 0.5f && b == 3.0f, "R11G11B10 normal values");

        PixelDecode::decodeR11G11B10Float(0, r, g, b);
        check(r == 0.0f && g == 0.0f && b == 0.0f, "R11G11B10 zero");

        // Largest finite value: (1 + 63/64) * 2^15
        PixelDecode::decodeR11G11B10Float(packR11G11B10(63, 30, 0, 0, 0, 0), r, g, b);
        check(r == 65024.0f, "R11G11B10 max value");

        PixelDecode::decodeR11G11B10Float(packR11G11B10(0, 31, 0, 0, 0, 0), r, g, b);
        check(std::isinf(r), "R11G11B10 infinity");

        // Smallest denormal: 1/64 * 2^-14
        PixelDecode::decodeR11G11B10Float(packR11G11B10(1, 0, 0, 0, 0, 0), r, g, b);
        check(r == std::ldexp(1.0f, -20), "R11G11B10 denormal");
    }


    void testDepth()
    {
        RawImage image;
        image.width = 2;
        image.height = 1;
        image.format = PixelFormat::D32FloatS8X24;
        image.data.resize(16, 0xFF); // Stencil and unused bits set

        const float values[2] = { 0.25f, 1.0f };
        std::memcpy(&image.data[0], &values[0], 4);
        std::memcpy(&image.data[8], &values[1], 4);

        std::vector<float> depth;
        check(PixelDecode::decodeDepth(image, depth), "D32S8X24 decode");
        check(depth.size() == 2 && depth[0] == 0.25f && depth[1] == 1.0f, "D32S8X24 values");
    }


    void testRgbz()
    {
        RawImage image;
        image.width = 2;
        image.height = 1;
        image.format = PixelFormat::Rgbz32Float;

        const float values[8] = { 1.0f, 2.0f, 3.0f, 0.5f, 4.0f, 5.0f, 6.0f, 0.25f };
        image.data.resize(sizeof(values));
        std::memcpy(image.data.data(), values, sizeof(values));

        std::vector<float> rgb;
        std::vector<float> depth;
        check(PixelDecode::decodeColor(image, rgb), "RGBZ color decode");
        check(rgb.size() == 6 && rgb[0] == 1.0f && rgb[2] == 3.0f && rgb[3] == 4.0f && rgb[5] == 6.0f, "RGBZ color values");
        check(PixelDecode::decodeDepth(image, depth), "RGBZ depth decode");
        check(depth.size() == 2 && depth[0] == 0.5f && depth[1] == 0.25f, "RGBZ depth values");
    }


    void testRotate()
    {
        // 3x2 image, 2 channels: pixel value = 10 * y + x, second channel negated
        //   0  1  2
        //  10 11 12
        auto makeImage = []() {
            std::vector<float> data;

            for (int y = 0; y < 2; y++) {
                for (int x = 0; x < 3; x++) {
                    data.push_back((float)(10 * y + x));
                    data.push_back(-(float)(10 * y + x));
                }
            }

            return data;
        };

        auto firstChannel = [](const std::vector<float>& data) {
            std::vector<float> values;

            for (size_t i = 0; i < data.size(); i += 2) {
                values.push_back(data[i]);
            }

            return values;
        };

        std::vector<float> data = makeImage();
        uint32_t width = 3, height = 2;
        ImageRotate::rotate(data, width, height, 2, 1);
        check(width == 2 && height == 3, "rotate counterclockwise size");
        check(firstChannel(data) == std::vector<float>({ 2, 12, 1, 11, 0, 10 }), "rotate counterclockwise");
        check(data[1] == -2.0f, "rotate keeps the channels together");

        data = makeImage();
        width = 3, height = 2;
        ImageRotate::rotate(data, width, height, 2, -1);
        check(width == 2 && height == 3, "rotate clockwise size");
        check(firstChannel(data) == std::vector<float>({ 10, 0, 11, 1, 12, 2 }), "rotate clockwise");

        data = makeImage();
        width = 3, height = 2;
        ImageRotate::rotate(data, width, height, 2, 2);
        check(width == 3 && height == 2, "rotate half turn size");
        check(firstChannel(data) == std::vector<float>({ 12, 11, 10, 2, 1, 0 }), "rotate half turn");
    }


    void testWriters(const std::filesystem::path& folder)
    {
        // HDR gradient: horizontal ramp from 0 to 16, color varying vertically
        // Large enough for many TIFF strips, compressed in parallel
        const uint32_t width = 2560;
        const uint32_t height = 1440;

        std::vector<float> rgb(3 * width * height);
        std::vector<float> depth(width * height);

        for (uint32_t y = 0; y < height; y++) {
            for (uint32_t x = 0; x < width; x++) {
                const size_t i = (size_t)y * width + x;
                const float intensity = 16.0f * (float)x / (float)(width - 1);
                const float v = (float)y / (float)(height - 1);

                rgb[3 * i + 0] = intensity * v;
                rgb[3 * i + 1] = intensity * 0.5f;
                rgb[3 * i + 2] = intensity * (1.0f - v);
                depth[i] = 0.025f / (1.0f + 0.1f * (float)x);
            }
        }

        std::vector<TiffWriter::Page> pages = {
            { width, height, 3, rgb.data(), "" },
            { width, height, 1, depth.data(), "ZBuffer" }
        };

        check(TiffWriter::write(folder / "test.tiff", pages), "TIFF write");

        std::string error;
        check(ExrWriter::write(folder / "test.exr", width, height, rgb, depth, error), "EXR write");
        check(ExrWriter::write(folder / "test-nodepth.exr", width, height, rgb, {}, error), "EXR write without depth");
    }
}


int main(int argc, char* argv[])
{
    const std::filesystem::path folder = argc > 1 ? argv[1] : ".";

    testR11G11B10();
    testDepth();
    testRgbz();
    testRotate();
    testWriters(folder);

    if (failures == 0) {
        std::cout << "[INFO  ] All tests passed" << std::endl;
    }

    return failures == 0 ? 0 : 1;
}
