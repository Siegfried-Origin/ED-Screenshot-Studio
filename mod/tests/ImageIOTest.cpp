// Checks the pixel decoding and writes sample TIFF and EXR files that can
// be inspected in an image editor. Usage: ImageIOTest <output folder>

#include "io/CameraMetadata.h"
#include "io/ExrWriter.h"
#include "io/ImageRotate.h"
#include "io/PixelDecode.h"
#include "io/TiffWriter.h"

#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>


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


    CameraMetadata makeCamera()
    {
        CameraMetadata camera;
        camera.modVersion = "1.2.3";
        camera.time = 1766407248; // 2025-12-22 12:40:48 UTC

        for (int i = 0; i < 16; i++) {
            camera.viewProj[i / 4][i % 4] = 0.1f * (float)(i - 5);
        }

        camera.register274[0] = -12345.678f;
        camera.register274[1] = 1e-7f;
        camera.nearPlane = 0.025f;
        camera.renderWidth = 2560;
        camera.renderHeight = 1440;
        camera.hasDepth = true;

        return camera;
    }


    void testCameraMetadata()
    {
        CameraMetadata camera = makeCamera();

        check(camera.toText() ==
            "formatVersion = 1\n"
            "modVersion = 1.2.3\n"
            "captureTimeUtc = 2025-12-22T12:40:48Z\n"
            "viewProjection = -0.5 -0.400000006 -0.300000012 -0.200000003 -0.100000001 0 0.100000001 0.200000003"
            " 0.300000012 0.400000006 0.5 0.600000024 0.699999988 0.800000012 0.900000036 1\n"
            "register274 = -12345.6777 1.00000001e-07 0 0\n"
            "renderWidth = 2560\n"
            "renderHeight = 1440\n"
            "quarterTurns = 0\n"
            "hdZoom = 1\n"
            "rollMode = none\n"
            "rollAngle = 0\n"
            "includeUi = 0\n"
            "zEncoding = near / distance\n"
            "nearPlane = 0.0250000004\n", "camera text");

        // Left out, not replaced
        camera.viewProj[2][1] = std::numeric_limits<float>::quiet_NaN();
        camera.nearPlane = std::numeric_limits<float>::infinity();
        const std::string text = camera.toText();
        check(text.find("viewProjection") == std::string::npos && text.find("nearPlane") == std::string::npos &&
            text.find("register274") != std::string::npos, "camera text without the invalid values");
    }


    std::string readFile(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(file), {});
    }


    // Texts of the tag 65211 in the pages of a TIFF file, which must have
    // their tags in ascending order
    std::vector<std::string> readTiffCameras(const std::filesystem::path& path)
    {
        const std::string data = readFile(path);
        std::vector<std::string> cameras;

        auto read16 = [&data](size_t offset) { uint16_t v; std::memcpy(&v, &data.at(offset), 2); return v; };
        auto read32 = [&data](size_t offset) { uint32_t v; std::memcpy(&v, &data.at(offset), 4); return v; };

        for (uint32_t ifd = read32(4); ifd != 0;) {
            const uint16_t count = read16(ifd);
            uint16_t previousTag = 0;
            std::string camera;

            for (uint16_t i = 0; i < count; i++) {
                const size_t entry = ifd + 2 + 12 * (size_t)i;
                const uint16_t tag = read16(entry);

                check(tag > previousTag, "TIFF tags in ascending order");
                previousTag = tag;

                if (tag == 65211) {
                    check(read16(entry + 2) == 2, "TIFF camera in ASCII");
                    camera = data.substr(read32(entry + 8), read32(entry + 4) - 1);
                }
            }

            cameras.push_back(camera);
            ifd = read32(ifd + 2 + 12 * (size_t)count);
        }

        return cameras;
    }


    // Value of the edScreenshotCamera attribute of an EXR file
    std::string readExrCamera(const std::filesystem::path& path)
    {
        const std::string data = readFile(path);
        const std::string attribute("edScreenshotCamera\0string\0", 26);
        const size_t start = data.find(attribute);

        if (start == std::string::npos) {
            return "";
        }

        int32_t size;
        std::memcpy(&size, &data.at(start + attribute.size()), 4);

        return data.substr(start + attribute.size() + 4, size);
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
            { width, height, 3, rgb.data(), "", "" },
            { width, height, 1, depth.data(), "ZBuffer", "" }
        };

        check(TiffWriter::write(folder / "test.tiff", pages), "TIFF write");

        std::string error;
        check(ExrWriter::write(folder / "test.exr", width, height, rgb, depth, "", error), "EXR write");
        check(ExrWriter::write(folder / "test-nodepth.exr", width, height, rgb, {}, "", error), "EXR write without depth");

        // Without a camera, the images have no trace of it
        check(readTiffCameras(folder / "test.tiff") == std::vector<std::string>({ "", "" }), "TIFF without camera");
        check(readExrCamera(folder / "test.exr").empty(), "EXR without camera");

        const std::string camera = makeCamera().toText();
        pages[0].camera = camera;

        check(TiffWriter::write(folder / "test-camera.tiff", pages), "TIFF write with a camera");
        check(ExrWriter::write(folder / "test-camera.exr", width, height, rgb, depth, camera, error), "EXR write with a camera");
        check(readTiffCameras(folder / "test-camera.tiff") == std::vector<std::string>({ camera, "" }), "TIFF camera");
        check(readExrCamera(folder / "test-camera.exr") == camera, "EXR camera");
    }
}


int main(int argc, char* argv[])
{
    const std::filesystem::path folder = argc > 1 ? argv[1] : ".";

    testR11G11B10();
    testDepth();
    testRgbz();
    testRotate();
    testCameraMetadata();
    testWriters(folder);

    if (failures == 0) {
        std::cout << "[INFO  ] All tests passed" << std::endl;
    }

    return failures == 0 ? 0 : 1;
}
