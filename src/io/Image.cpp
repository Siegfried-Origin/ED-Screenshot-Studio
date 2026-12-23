#include <io/Image.h>
#include <io/FileName.h>
#include <io/Parallel.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

#include <tiffio.h>
#include <tinyexr.h>
#include <zlib.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBIW_WINDOWS_UTF8
#include <stb_image_write.h>


using namespace io;


namespace {

// Private TIFF tag (in the range free to use) and EXR attribute holding the
// settings of the image. Unlike a standard description tag, other programs
// drop them when they save an image they modified.
constexpr uint32_t TiffTagSettings = 65210;
constexpr const char* ExrAttributeSettings = "edScreenshotStudioSettings";

// Same for the camera of the game, written by the ED Screenshot mod.
constexpr uint32_t TiffTagCamera = 65211;
constexpr const char* ExrAttributeCamera = "edScreenshotCamera";


// Declares the private tags to libtiff, for every file it opens.
void registerTiffTags(TIFF* tif)
{
    static const TIFFFieldInfo fields[] = {
        {
            TiffTagSettings, TIFF_VARIABLE, TIFF_VARIABLE, TIFF_ASCII,
            FIELD_CUSTOM, 1, 0, const_cast<char*>("EDScreenshotStudioSettings")
        },
        {
            TiffTagCamera, TIFF_VARIABLE, TIFF_VARIABLE, TIFF_ASCII,
            FIELD_CUSTOM, 1, 0, const_cast<char*>("EDScreenshotCamera")
        }
    };

    TIFFMergeFieldInfo(tif, fields, (uint32_t)std::size(fields));
}


// Opens a TIFF file, with Unicode path support on Windows.
TIFF* openTiff(const std::filesystem::path& filepath, const char* mode)
{
    static const TIFFExtendProc previousExtender = TIFFSetTagExtender(registerTiffTags);
    (void)previousExtender;

#ifdef _WIN32
    return TIFFOpenW(filepath.c_str(), mode);
#else
    return TIFFOpen(filepath.c_str(), mode);
#endif
}


// Only 32 bit float interleaved images are supported (as written by
// ED Screenshot and by this program).
bool isFloatTiffDirectory(TIFF* tif)
{
    uint16_t bitsPerSample = 0;
    uint16_t sampleFormat = SAMPLEFORMAT_UINT;
    uint16_t planarConfig = PLANARCONFIG_CONTIG;

    TIFFGetFieldDefaulted(tif, TIFFTAG_BITSPERSAMPLE, &bitsPerSample);
    TIFFGetFieldDefaulted(tif, TIFFTAG_SAMPLEFORMAT, &sampleFormat);
    TIFFGetFieldDefaulted(tif, TIFFTAG_PLANARCONFIG, &planarConfig);

    return bitsPerSample == 32
        && sampleFormat == SAMPLEFORMAT_IEEEFP
        && planarConfig == PLANARCONFIG_CONTIG;
}


using TiffPointer = std::unique_ptr<TIFF, decltype(&TIFFClose)>;


// Reads the first channels of a directory of a TIFF file, interleaved. The
// strips are decompressed by several threads, each one with its own access to
// the file. Returns false when the file cannot be read.
bool readTiffDirectory(
    const std::filesystem::path& filepath,
    tdir_t directory,
    uint32_t width, uint32_t height,
    size_t samplesPerPixel,
    size_t channels,
    std::vector<float>& pixels)
{
    uint32_t rowsPerStrip = height;

    {
        const TiffPointer tif(openTiff(filepath, "r"), TIFFClose);

        if (!tif || !TIFFSetDirectory(tif.get(), directory) || TIFFIsTiled(tif.get())) {
            return false;
        }

        TIFFGetFieldDefaulted(tif.get(), TIFFTAG_ROWSPERSTRIP, &rowsPerStrip);
        rowsPerStrip = std::clamp(rowsPerStrip, 1u, height);
    }

    pixels.resize((size_t)width * height * channels);

    std::atomic<bool> success = true;

    parallelFor((height + (size_t)rowsPerStrip - 1) / rowsPerStrip, [&](size_t begin, size_t end) {
        const TiffPointer tif(openTiff(filepath, "r"), TIFFClose);

        if (!tif || !TIFFSetDirectory(tif.get(), directory)) {
            success = false;
            return;
        }

        const size_t rowSize = (size_t)TIFFScanlineSize(tif.get());

        std::vector<uint8_t> strip((size_t)TIFFStripSize(tif.get()));

        for (size_t iStrip = begin; iStrip < end && success; ++iStrip) {
            const size_t firstRow = iStrip * rowsPerStrip;
            const size_t rows = std::min<size_t>(rowsPerStrip, height - firstRow);

            // A truncated strip is an error too.
            if (TIFFReadEncodedStrip(tif.get(), (uint32_t)iStrip, strip.data(), (tmsize_t)(rows * rowSize)) != (tmsize_t)(rows * rowSize)) {
                success = false;
                return;
            }

            for (size_t row = 0; row < rows; ++row) {
                const float* src = reinterpret_cast<const float*>(&strip[row * rowSize]);
                float* dst = &pixels[(firstRow + row) * width * channels];

                for (size_t x = 0; x < width; ++x) {
                    std::copy_n(&src[x * samplesPerPixel], channels, &dst[x * channels]);
                }
            }
        }
    });

    return success;
}


// Floating point predictor of the TIFF format, on a row: the bytes of the same
// weight are grouped, the most significant ones first, then replaced by their
// difference with the ones of the previous pixel.
void encodeFloatPredictor(const float* row, size_t valueCount, size_t samplesPerPixel, uint8_t* encoded)
{
    static_assert(sizeof(float) == 4, "32 bit floats expected");

    for (size_t i = 0; i < valueCount; ++i) {
        uint32_t bits;
        std::memcpy(&bits, &row[i], sizeof(bits));

        for (size_t iByte = 0; iByte < sizeof(bits); ++iByte) {
            encoded[iByte * valueCount + i] = (uint8_t)(bits >> (24 - 8 * iByte));
        }
    }

    for (size_t i = valueCount * sizeof(float); i-- > samplesPerPixel;) {
        encoded[i] = (uint8_t)(encoded[i] - encoded[i - samplesPerPixel]);
    }
}


// Writes the pixels of the current directory of a TIFF file, with a deflate
// compression and a floating point predictor. The strips are compressed by
// several threads. Returns false when they cannot be written.
bool writeTiffPixels(TIFF* tif, const float* pixels, uint32_t width, uint32_t height, size_t samplesPerPixel)
{
    // Strips compressed at once, before writing them
    constexpr size_t BATCH_SIZE = 256;

    uint32_t rowsPerStrip = height;
    TIFFGetField(tif, TIFFTAG_ROWSPERSTRIP, &rowsPerStrip);
    rowsPerStrip = std::clamp(rowsPerStrip, 1u, height);

    const size_t valuesPerRow = (size_t)width * samplesPerPixel;
    const size_t rowSize = valuesPerRow * sizeof(float);
    const size_t stripCount = (height + (size_t)rowsPerStrip - 1) / rowsPerStrip;

    std::vector<std::vector<uint8_t>> compressed(std::min(BATCH_SIZE, stripCount));

    for (size_t firstStrip = 0; firstStrip < stripCount; firstStrip += BATCH_SIZE) {
        const size_t batchSize = std::min(BATCH_SIZE, stripCount - firstStrip);

        std::atomic<bool> success = true;

        parallelFor(batchSize, [&](size_t begin, size_t end) {
            std::vector<uint8_t> strip(rowsPerStrip * rowSize);

            for (size_t i = begin; i < end; ++i) {
                const size_t firstRow = (firstStrip + i) * rowsPerStrip;
                const size_t rows = std::min<size_t>(rowsPerStrip, height - firstRow);

                for (size_t row = 0; row < rows; ++row) {
                    encodeFloatPredictor(&pixels[(firstRow + row) * valuesPerRow], valuesPerRow, samplesPerPixel, &strip[row * rowSize]);
                }

                uLongf size = compressBound((uLong)(rows * rowSize));
                compressed[i].resize(size);

                if (compress2(compressed[i].data(), &size, strip.data(), (uLong)(rows * rowSize), Z_DEFAULT_COMPRESSION) != Z_OK) {
                    success = false;
                    return;
                }

                compressed[i].resize(size);
            }
        });

        for (size_t i = 0; i < batchSize && success; ++i) {
            success = TIFFWriteRawStrip(tif, (uint32_t)(firstStrip + i), compressed[i].data(), (tmsize_t)compressed[i].size()) >= 0;
        }

        if (!success) {
            return false;
        }
    }

    return true;
}


// Averages of blocks of pixels of an image given row by row, to reduce it.
class RowReducer
{
public:
    RowReducer(uint32_t srcWidth, uint32_t srcHeight, uint32_t maxWidth, uint32_t maxHeight)
        : _srcWidth(srcWidth), _srcHeight(srcHeight)
    {
        const double scale = std::min({ 1.0, (double)maxWidth / srcWidth, (double)maxHeight / srcHeight });

        _width  = std::max(1u, (uint32_t)std::lround(srcWidth * scale));
        _height = std::max(1u, (uint32_t)std::lround(srcHeight * scale));

        _sum.resize((size_t)_width * 3);
    }

    uint32_t width() const { return _width; }
    uint32_t height() const { return _height; }

    // Source rows covered by a row of the reduced image.
    uint32_t firstRow(uint32_t y) const { return (uint32_t)((uint64_t)y * _srcHeight / _height); }

    // Adds convert(value) of the three colors of the pixels.
    template<typename Convert>
    void addRow(const float* row, size_t samplesPerPixel, Convert convert)
    {
        for (uint32_t x = 0; x < _width; x++) {
            const uint32_t begin = (uint32_t)((uint64_t)x * _srcWidth / _width);
            const uint32_t end   = (uint32_t)((uint64_t)(x + 1) * _srcWidth / _width);

            for (size_t c = 0; c < 3; c++) {
                float sum = 0.0f;

                for (uint32_t srcX = begin; srcX < end; srcX++) {
                    sum += convert(row[srcX * samplesPerPixel + c]);
                }

                _sum[3 * x + c] += sum / (float)(end - begin);
            }
        }

        ++_rowCount;
    }

    // Calls write(index of a value, average) for the three colors of the pixels
    // of a reduced row, made of the source rows added since the last one.
    template<typename Write>
    void endRow(Write write)
    {
        for (size_t i = 0; i < _sum.size(); i++) {
            write(i, _sum[i] / (float)std::max(_rowCount, 1u));
        }

        std::fill(_sum.begin(), _sum.end(), 0.0f);
        _rowCount = 0;
    }

private:
    uint32_t _srcWidth;
    uint32_t _srcHeight;
    uint32_t _width;
    uint32_t _height;

    std::vector<float> _sum;
    uint32_t _rowCount = 0;
};


// Reduces an image, given row by row, to a sRGB encoded RGBA one. Each pixel is
// the average of the clipped colors it covers, as when the image is displayed
// reduced.
class ThumbnailBuilder
{
public:
    ThumbnailBuilder(uint32_t srcWidth, uint32_t srcHeight, uint32_t maxWidth, uint32_t maxHeight)
        : _reducer(srcWidth, srcHeight, maxWidth, maxHeight)
        , _pixels((size_t)_reducer.width() * _reducer.height() * 4, 255)
    {
    }

    uint32_t width() const { return _reducer.width(); }
    uint32_t height() const { return _reducer.height(); }
    uint32_t firstRow(uint32_t y) const { return _reducer.firstRow(y); }

    void addRow(const float* row, size_t samplesPerPixel)
    {
        // In this order, an invalid value (NaN) gives 0.
        _reducer.addRow(row, samplesPerPixel, [](float value) { return std::min(std::max(0.0f, value), 1.0f); });
    }

    void endRow(uint32_t y)
    {
        uint8_t* row = &_pixels[(size_t)y * width() * 4];

        _reducer.endRow([row](size_t i, float linear) {
            const float encoded = (linear <= 0.0031308f) ? 12.92f * linear : 1.055f * std::pow(linear, 1.0f / 2.4f) - 0.055f;

            row[i / 3 * 4 + i % 3] = (uint8_t)std::lround(encoded * 255.0f);
        });
    }

    std::vector<uint8_t> takePixels() { return std::move(_pixels); }

private:
    RowReducer _reducer;
    std::vector<uint8_t> _pixels;
};


// Reduces an image, given row by row, to a linear RGB one, to be rendered with
// its settings.
//
// The values over 1 are compressed for the average: with their full energy, the
// small stars and lights would be much brighter than in the whole image, which
// is clipped before it is displayed reduced. An uniform area keeps its value.
class ReducedImageBuilder
{
public:
    ReducedImageBuilder(uint32_t srcWidth, uint32_t srcHeight, uint32_t maxWidth, uint32_t maxHeight)
        : _reducer(srcWidth, srcHeight, maxWidth, maxHeight)
        , _pixels((size_t)_reducer.width() * _reducer.height() * 3)
    {
    }

    uint32_t width() const { return _reducer.width(); }
    uint32_t height() const { return _reducer.height(); }
    uint32_t firstRow(uint32_t y) const { return _reducer.firstRow(y); }

    void addRow(const float* row, size_t samplesPerPixel)
    {
        _reducer.addRow(row, samplesPerPixel, [](float value) {
            // In this order, an invalid value (NaN) gives 0.
            value = std::max(0.0f, value);

            return (value <= 1.0f) ? value : 2.0f - 1.0f / value;
        });
    }

    void endRow(uint32_t y)
    {
        float* row = &_pixels[(size_t)y * width() * 3];

        _reducer.endRow([row](size_t i, float value) {
            row[i] = (value <= 1.0f) ? value : 1.0f / (2.0f - std::min(value, MaxCompressed));
        });
    }

    std::vector<float> takePixels() { return std::move(_pixels); }

private:
    // Largest value kept: 10000
    static constexpr float MaxCompressed = 2.0f - 1e-4f;

    RowReducer _reducer;
    std::vector<float> _pixels;
};


// Rows of the current directory of a TIFF file, read one strip at a time.
class TiffRows
{
public:
    TiffRows(TIFF* tif, uint32_t height)
        : _tif(tif)
        , _rowSize(TIFFScanlineSize(tif))
        , _rowsPerStrip(height)
        , _strip((size_t)TIFFStripSize(tif))
    {
        TIFFGetFieldDefaulted(tif, TIFFTAG_ROWSPERSTRIP, &_rowsPerStrip);
        _rowsPerStrip = std::clamp(_rowsPerStrip, 1u, height);
    }

    // Valid until the next call, nullptr when the file cannot be read.
    const float* read(uint32_t row)
    {
        const uint32_t iStrip = row / _rowsPerStrip;

        if (iStrip != _loadedStrip) {
            if (TIFFReadEncodedStrip(_tif, iStrip, _strip.data(), (tmsize_t)_strip.size()) < 0) {
                return nullptr;
            }

            _loadedStrip = iStrip;
        }

        return reinterpret_cast<const float*>(&_strip[(size_t)(row % _rowsPerStrip) * _rowSize]);
    }

private:
    TIFF* _tif;
    tmsize_t _rowSize;
    uint32_t _rowsPerStrip;
    std::vector<uint8_t> _strip;
    uint32_t _loadedStrip = UINT32_MAX;
};


// Gives the first directory of a TIFF file to a builder. The captures have a
// strip per row: a few rows are enough for each one of the reduced image, the
// others are not even read. Returns false when the file cannot be read.
template<typename Builder>
bool reduceTiff(TIFF* tif, Builder& builder, uint32_t srcHeight, size_t samplesPerPixel)
{
    constexpr uint32_t MAX_ROWS = 4;

    TiffRows srcRows(tif, srcHeight);

    for (uint32_t y = 0; y < builder.height(); y++) {
        const uint32_t begin = builder.firstRow(y);
        const uint32_t rows  = builder.firstRow(y + 1) - begin;
        const uint32_t count = std::min(rows, MAX_ROWS);

        for (uint32_t i = 0; i < count; i++) {
            const float* row = srcRows.read(begin + i * rows / count);

            if (!row) {
                return false;
            }

            builder.addRow(row, samplesPerPixel);
        }

        builder.endRow(y);
    }

    return true;
}


// Same with an image in memory.
template<typename Builder>
void reducePixels(const std::vector<float>& rgb, uint32_t srcWidth, Builder& builder)
{
    for (uint32_t y = 0; y < builder.height(); y++) {
        for (uint32_t row = builder.firstRow(y); row < builder.firstRow(y + 1); row++) {
            builder.addRow(&rgb[(size_t)row * srcWidth * 3], 3);
        }

        builder.endRow(y);
    }
}


// Reduces a ZBuffer, whose rows are given by row(y). Each depth is the one of
// the center of the pixel: an average would be a depth between two objects,
// where there is nothing. Empty when a row is nullptr.
template<typename Row>
std::vector<float> reduceDepth(uint32_t srcWidth, uint32_t srcHeight, uint32_t width, uint32_t height, size_t samplesPerPixel, Row row)
{
    std::vector<float> z((size_t)width * height);

    for (uint32_t y = 0; y < height; y++) {
        const float* src = row((uint32_t)((2 * (uint64_t)y + 1) * srcHeight / (2 * (uint64_t)height)));

        if (!src) {
            return {};
        }

        for (uint32_t x = 0; x < width; x++) {
            z[(size_t)y * width + x] = src[(2 * (uint64_t)x + 1) * srcWidth / (2 * (uint64_t)width) * samplesPerPixel];
        }
    }

    return z;
}


// Writes a sRGB encoded, 8 or 16 bit RGB or RGBA image in TIFF format.
void saveTiffLDR(
    const std::filesystem::path& filepath,
    const void* pixels,
    uint32_t width, uint32_t height,
    uint32_t channels,
    uint16_t bitsPerSample)
{
    TIFF* tif = openTiff(filepath, "w");

    if (!tif) {
        throw std::runtime_error("Failed to open TIFF file for writing: " + filepath.u8string());
    }

    TIFFSetField(tif, TIFFTAG_IMAGEWIDTH, width);
    TIFFSetField(tif, TIFFTAG_IMAGELENGTH, height);
    TIFFSetField(tif, TIFFTAG_SAMPLESPERPIXEL, channels);
    TIFFSetField(tif, TIFFTAG_BITSPERSAMPLE, bitsPerSample);
    TIFFSetField(tif, TIFFTAG_SAMPLEFORMAT, SAMPLEFORMAT_UINT);
    TIFFSetField(tif, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_RGB);
    TIFFSetField(tif, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
    TIFFSetField(tif, TIFFTAG_COMPRESSION, COMPRESSION_ADOBE_DEFLATE);
    TIFFSetField(tif, TIFFTAG_PREDICTOR, PREDICTOR_HORIZONTAL);
    TIFFSetField(tif, TIFFTAG_ROWSPERSTRIP, TIFFDefaultStripSize(tif, 0));

    if (channels == 4) {
        const uint16_t extraSamples[1] = { EXTRASAMPLE_UNASSALPHA };
        TIFFSetField(tif, TIFFTAG_EXTRASAMPLES, 1, extraSamples);
    }

    const size_t rowSize = (size_t)width * channels * (bitsPerSample / 8);

    // TIFFWriteScanline() may modify the row it is given (predictor).
    std::vector<uint8_t> row(rowSize);

    bool success = true;

    for (uint32_t y = 0; y < height && success; y++) {
        std::memcpy(row.data(), static_cast<const uint8_t*>(pixels) + y * rowSize, rowSize);
        success = TIFFWriteScanline(tif, row.data(), y, 0) >= 0;
    }

    success = success && TIFFFlush(tif);

    TIFFClose(tif);

    if (!success) {
        throw std::runtime_error("Failed to write TIFF file: " + filepath.u8string());
    }
}


void appendBigEndian(std::vector<uint8_t>& data, uint32_t value)
{
    for (int shift = 24; shift >= 0; shift -= 8) {
        data.push_back((uint8_t)(value >> shift));
    }
}


void writePngChunk(std::ofstream& file, const char* type, const std::vector<uint8_t>& data)
{
    std::vector<uint8_t> chunk;
    chunk.reserve(data.size() + 12);

    appendBigEndian(chunk, (uint32_t)data.size());
    chunk.insert(chunk.end(), type, type + 4);
    chunk.insert(chunk.end(), data.begin(), data.end());

    // The checksum covers the type and the data.
    appendBigEndian(chunk, (uint32_t)crc32(0, chunk.data() + 4, (uInt)(data.size() + 4)));

    file.write(reinterpret_cast<const char*>(chunk.data()), chunk.size());
}


// Paeth predictor of the PNG format, from the bytes on the left, above and
// above left.
uint8_t paethPredictor(int left, int above, int aboveLeft)
{
    const int p = left + above - aboveLeft;
    const int distLeft      = std::abs(p - left);
    const int distAbove     = std::abs(p - above);
    const int distAboveLeft = std::abs(p - aboveLeft);

    if (distLeft <= distAbove && distLeft <= distAboveLeft) {
        return (uint8_t)left;
    }

    return (uint8_t)((distAbove <= distAboveLeft) ? above : aboveLeft);
}


// Writes a sRGB encoded, 16 bit RGB or RGBA image in PNG format: stb only writes 8 bit
// ones.
void savePng16(
    const std::filesystem::path& filepath,
    const std::vector<uint16_t>& pixels,
    uint32_t width, uint32_t height,
    uint32_t channels)
{
    constexpr uint8_t FILTER_PAETH = 4;

    const size_t pixelSize = channels * sizeof(uint16_t);
    const size_t valuesPerRow = (size_t)width * channels;
    const size_t rowSize = (size_t)width * pixelSize;

    // Rows of big endian values, each one after its filter type.
    std::vector<uint8_t> filtered;
    filtered.reserve((rowSize + 1) * height);

    std::vector<uint8_t> previous(rowSize, 0);
    std::vector<uint8_t> current(rowSize);

    for (uint32_t y = 0; y < height; y++) {
        const uint16_t* row = &pixels[y * valuesPerRow];

        for (size_t i = 0; i < valuesPerRow; i++) {
            current[2 * i + 0] = (uint8_t)(row[i] >> 8);
            current[2 * i + 1] = (uint8_t)(row[i] & 0xff);
        }

        filtered.push_back(FILTER_PAETH);

        for (size_t i = 0; i < rowSize; i++) {
            const uint8_t left      = (i >= pixelSize) ? current[i - pixelSize] : 0;
            const uint8_t aboveLeft = (i >= pixelSize) ? previous[i - pixelSize] : 0;

            filtered.push_back((uint8_t)(current[i] - paethPredictor(left, previous[i], aboveLeft)));
        }

        previous.swap(current);
    }

    uLongf compressedSize = compressBound((uLong)filtered.size());
    std::vector<uint8_t> compressed(compressedSize);

    if (compress2(compressed.data(), &compressedSize, filtered.data(), (uLong)filtered.size(), Z_DEFAULT_COMPRESSION) != Z_OK) {
        throw std::runtime_error("Failed to compress PNG file: " + filepath.u8string());
    }

    compressed.resize(compressedSize);

    std::vector<uint8_t> header;
    appendBigEndian(header, width);
    appendBigEndian(header, height);
    header.push_back(16);   // Bits per channel
    header.push_back((channels == 4) ? 6 : 2);  // Color type: RGBA or RGB
    header.push_back(0);    // Compression method: deflate
    header.push_back(0);    // Filter method: adaptive
    header.push_back(0);    // Not interlaced

    std::ofstream file(filepath, std::ios::binary);

    const uint8_t signature[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
    file.write(reinterpret_cast<const char*>(signature), sizeof(signature));

    writePngChunk(file, "IHDR", header);
    writePngChunk(file, "sRGB", { 0 });     // Perceptual rendering intent
    writePngChunk(file, "IDAT", compressed);
    writePngChunk(file, "IEND", {});

    file.close();

    if (!file) {
        throw std::runtime_error("Failed to write PNG file: " + filepath.u8string());
    }
}


// The settings are followed by empty lines, up to a multiple of this size: the
// next ones can be written in their place.
constexpr size_t SETTINGS_BLOCK_SIZE = 4096;
constexpr char SETTINGS_PADDING = '\n';


std::string padSettings(std::string settings)
{
    settings.resize((settings.size() / SETTINGS_BLOCK_SIZE + 1) * SETTINGS_BLOCK_SIZE, SETTINGS_PADDING);
    return settings;
}


std::string trimSettings(std::string settings)
{
    settings.resize(settings.find_last_not_of(SETTINGS_PADDING) + 1);
    return settings;
}


// Text of the settings in a file, padding included
struct SettingsRange
{
    uint64_t offset = 0;
    uint64_t size = 0;
};


// Only looks at the first directory, the one of the image. Not found in the big
// endian and BigTIFF files, which neither the game tool nor this program write.
std::optional<SettingsRange> findTiffSettings(std::istream& file)
{
    struct Entry
    {
        uint16_t tag;
        uint16_t type;
        uint32_t count;
        uint32_t offset;
    };

    static_assert(sizeof(Entry) == 12, "Entry of a TIFF directory");

    char signature[4] = {};
    uint32_t directory = 0;
    uint16_t entryCount = 0;

    file.read(signature, sizeof(signature));
    file.read(reinterpret_cast<char*>(&directory), sizeof(directory));

    if (!file || std::memcmp(signature, "II*\0", sizeof(signature)) != 0) {
        return std::nullopt;
    }

    file.seekg(directory);
    file.read(reinterpret_cast<char*>(&entryCount), sizeof(entryCount));

    for (uint16_t i = 0; i < entryCount; ++i) {
        Entry entry = {};

        if (!file.read(reinterpret_cast<char*>(&entry), sizeof(entry))) {
            break;
        }

        // Smaller texts are stored in the entry itself. The null character at
        // the end is kept.
        if (entry.tag == TiffTagSettings && entry.type == TIFF_ASCII && entry.count > sizeof(entry.offset)) {
            return SettingsRange{ entry.offset, entry.count - 1 };
        }
    }

    return std::nullopt;
}


constexpr size_t EXR_MAGIC_AND_VERSION_SIZE = 8;


// Reads the name, the type and the size of the next attribute of the header of
// an EXR file, up to its value. Returns false at the end of the header, or when
// it is not valid: file is then in a failed state.
bool readExrAttribute(std::istream& file, std::string& name, std::string& type, int32_t& size)
{
    if (!std::getline(file, name, '\0') || name.empty()) {
        return false;
    }

    std::getline(file, type, '\0');
    file.read(reinterpret_cast<char*>(&size), sizeof(size));

    if (size < 0) {
        file.setstate(std::ios::failbit);
    }

    return (bool)file;
}


std::optional<SettingsRange> findExrSettings(std::istream& file)
{
    std::string name;
    std::string type;
    int32_t size = 0;

    file.seekg(EXR_MAGIC_AND_VERSION_SIZE);

    while (readExrAttribute(file, name, type, size)) {
        if (name == ExrAttributeSettings) {
            return SettingsRange{ (uint64_t)file.tellg(), (uint64_t)size };
        }

        file.seekg(size, std::ios::cur);
    }

    return std::nullopt;
}


// Writes the settings over the ones of the file: nothing else changes. Returns
// false, changing nothing, when there is not enough room for them.
bool overwriteSettings(const std::filesystem::path& filepath, std::string settings)
{
    std::fstream file(filepath, std::ios::in | std::ios::out | std::ios::binary);

    if (!file) {
        return false;
    }

    const std::optional<SettingsRange> range =
        lowercaseExtension(filepath) == ".exr" ? findExrSettings(file) : findTiffSettings(file);

    if (!range || range->size < settings.size() || range->offset + range->size > std::filesystem::file_size(filepath)) {
        return false;
    }

    settings.resize((size_t)range->size, SETTINGS_PADDING);

    file.seekp((std::streamoff)range->offset);
    file.write(settings.data(), (std::streamsize)settings.size());
    file.close();

    if (!file) {
        throw std::runtime_error("Failed to write file: " + filepath.u8string());
    }

    return true;
}


// Replaces the settings in the metadata of a TIFF file. Only the directory of
// the image is written again, at the end of the file.
void replaceTiffSettings(const std::filesystem::path& filepath, const std::string& settings)
{
    const TiffPointer tif(openTiff(filepath, "r+"), TIFFClose);

    if (!tif) {
        throw std::runtime_error("Failed to open TIFF file for writing: " + filepath.u8string());
    }

    if (!TIFFSetField(tif.get(), TiffTagSettings, settings.c_str()) ||
        !TIFFRewriteDirectory(tif.get()) ||
        !TIFFFlush(tif.get())) {
        throw std::runtime_error("Failed to write TIFF file: " + filepath.u8string());
    }
}


// Copies an EXR file with other settings in its header. The pixels follow the
// header and a table of their offsets in the file: they are moved together.
void copyExrWithSettings(
    const std::filesystem::path& source,
    const std::filesystem::path& destination,
    const std::string& settings)
{
    std::ifstream input(source, std::ios::binary);

    if (!input) {
        throw std::runtime_error("Failed to open file: " + source.u8string());
    }

    const uint64_t fileSize = std::filesystem::file_size(source);

    const auto throwInvalid = [&]() {
        throw std::runtime_error("Not a valid EXR file: " + source.u8string());
    };

    // Attributes: name, type, size and value, up to an empty name.
    std::string header(EXR_MAGIC_AND_VERSION_SIZE, '\0');
    input.read(header.data(), (std::streamsize)header.size());

    const auto appendAttribute = [&](const std::string& name, const std::string& type, const std::string& value) {
        const int32_t size = (int32_t)value.size();

        header.append(name.c_str(), name.size() + 1);
        header.append(type.c_str(), type.size() + 1);
        header.append(reinterpret_cast<const char*>(&size), sizeof(size));
        header.append(value);
    };

    std::string name;
    std::string type;
    int32_t size = 0;

    while (readExrAttribute(input, name, type, size)) {
        if ((uint64_t)size > fileSize) {
            throwInvalid();
        }

        std::string value((size_t)size, '\0');
        input.read(value.data(), size);

        if (name != ExrAttributeSettings) {
            appendAttribute(name, type, value);
        }
    }

    if (!input) {
        throwInvalid();
    }

    appendAttribute(ExrAttributeSettings, "string", settings);
    header.push_back('\0');

    // The table ends where the pixels start. An offset is missing when the
    // writing of the file was interrupted.
    const uint64_t tableStart = (uint64_t)input.tellg();
    uint64_t pixelsStart = fileSize;
    std::vector<uint64_t> offsets;

    while (tableStart + offsets.size() * sizeof(uint64_t) < pixelsStart) {
        uint64_t offset = 0;
        input.read(reinterpret_cast<char*>(&offset), sizeof(offset));

        if (!input || offset <= tableStart || offset >= fileSize) {
            throwInvalid();
        }

        offsets.push_back(offset);
        pixelsStart = std::min(pixelsStart, offset);
    }

    if (tableStart + offsets.size() * sizeof(uint64_t) != pixelsStart) {
        throwInvalid();
    }

    for (uint64_t& offset : offsets) {
        offset = offset - tableStart + header.size();
    }

    std::ofstream output(destination, std::ios::binary);

    output.write(header.data(), (std::streamsize)header.size());
    output.write(reinterpret_cast<const char*>(offsets.data()), (std::streamsize)(offsets.size() * sizeof(uint64_t)));
    output << input.rdbuf();
    output.close();

    if (!output) {
        throw std::runtime_error("Failed to write file: " + destination.u8string());
    }
}


// Reads a text of the metadata of a TIFF or EXR file. Empty when there is none.
std::string readMetadataText(const std::filesystem::path& filepath, uint32_t tiffTag, const char* exrAttribute)
{
    const std::string ext = lowercaseExtension(filepath);
    std::string text;

    if (ext == ".tiff" || ext == ".tif") {
        if (TIFF* tif = openTiff(filepath, "r")) {
            const char* value = nullptr;

            if (TIFFGetField(tif, tiffTag, &value) && value) {
                text = value;
            }

            TIFFClose(tif);
        }
    }
    else if (ext == ".exr") {
        const std::string filename = filepath.u8string();

        EXRVersion version;
        EXRHeader header;
        InitEXRHeader(&header);

        const char* err = nullptr;

        if (ParseEXRVersionFromFile(&version, filename.c_str()) != TINYEXR_SUCCESS || version.multipart) {
            return text;
        }

        if (ParseEXRHeaderFromFile(&header, &version, filename.c_str(), &err) != TINYEXR_SUCCESS) {
            FreeEXRErrorMessage(err);
            return text;
        }

        for (int i = 0; i < header.num_custom_attributes; i++) {
            const EXRAttribute& attribute = header.custom_attributes[i];

            if (strcmp(attribute.name, exrAttribute) == 0) {
                text.assign(reinterpret_cast<const char*>(attribute.value), attribute.size);
            }
        }

        FreeEXRHeader(&header);
    }

    return text;
}

} // namespace


std::string io::lowercaseExtension(const std::filesystem::path& filepath)
{
    std::string ext = filepath.extension().u8string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });

    return ext;
}


void Image::load_tiff(
    const std::filesystem::path& filepath,
    std::vector<float>& rgb,
    std::vector<float>& z,
    uint32_t& width, uint32_t& height,
    bool& hasZBuffer)
{
    rgb.clear();
    z.clear();
    width = 0;
    height = 0;
    hasZBuffer = false;

    const TiffPointer tif(openTiff(filepath, "r"), TIFFClose);

    if (!tif) {
        throw std::runtime_error("Failed to open TIFF file: " + filepath.u8string());
    }

    // First directory holds the interleaved RGB color image.
    uint16_t samplesPerPixel = 1;

    TIFFGetField(tif.get(), TIFFTAG_IMAGEWIDTH, &width);
    TIFFGetField(tif.get(), TIFFTAG_IMAGELENGTH, &height);
    TIFFGetFieldDefaulted(tif.get(), TIFFTAG_SAMPLESPERPIXEL, &samplesPerPixel);

    if (!isFloatTiffDirectory(tif.get()) || samplesPerPixel < 3 || width == 0 || height == 0) {
        throw std::runtime_error("Unsupported TIFF format, 32 bit float RGB expected: " + filepath.u8string());
    }

    if (!readTiffDirectory(filepath, 0, width, height, samplesPerPixel, 3, rgb)) {
        throw std::runtime_error("Failed to read TIFF file: " + filepath.u8string());
    }

    // Second directory holds the single-channel depth image. It is optional:
    // ignore it when it does not match the color image.
    if (TIFFReadDirectory(tif.get())) {
        uint32_t depthWidth = 0;
        uint32_t depthHeight = 0;

        TIFFGetField(tif.get(), TIFFTAG_IMAGEWIDTH, &depthWidth);
        TIFFGetField(tif.get(), TIFFTAG_IMAGELENGTH, &depthHeight);
        TIFFGetFieldDefaulted(tif.get(), TIFFTAG_SAMPLESPERPIXEL, &samplesPerPixel);

        if (isFloatTiffDirectory(tif.get()) && depthWidth == width && depthHeight == height &&
            !readTiffDirectory(filepath, 1, width, height, samplesPerPixel, 1, z)) {
            z.clear();
        }
    }

    hasZBuffer = !z.empty();
}


void Image::save_tiff(
    const std::filesystem::path& filepath,
    const std::vector<float>& rgb,
    const std::vector<float>& z,
    uint32_t width, uint32_t height,
    const std::string& settings,
    const std::string& camera)
{
    TIFF* tif = openTiff(filepath, "w");

    if (!tif) {
        throw std::runtime_error("Failed to open TIFF file for writing: " + filepath.u8string());
    }

    const bool hasZBuffer = !z.empty();
    
    uint16_t extraSamples[1] = { EXTRASAMPLE_UNASSALPHA };

    TIFFSetField(tif, TIFFTAG_IMAGEWIDTH, width);
    TIFFSetField(tif, TIFFTAG_IMAGELENGTH, height);
    TIFFSetField(tif, TIFFTAG_SAMPLESPERPIXEL, 4);
    TIFFSetField(tif, TIFFTAG_BITSPERSAMPLE, 32);
    TIFFSetField(tif, TIFFTAG_SAMPLEFORMAT, SAMPLEFORMAT_IEEEFP);
    TIFFSetField(tif, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_RGB);
    TIFFSetField(tif, TIFFTAG_EXTRASAMPLES, 1, extraSamples);
    TIFFSetField(tif, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
    TIFFSetField(tif, TIFFTAG_COMPRESSION, COMPRESSION_ADOBE_DEFLATE);
    TIFFSetField(tif, TIFFTAG_PREDICTOR, PREDICTOR_FLOATINGPOINT);
    TIFFSetField(tif, TIFFTAG_ROWSPERSTRIP, TIFFDefaultStripSize(tif, 0));

    if (!settings.empty()) {
        TIFFSetField(tif, TiffTagSettings, settings.c_str());
    }

    if (!camera.empty()) {
        TIFFSetField(tif, TiffTagCamera, camera.c_str());
    }

    if (hasZBuffer) {
        // Mark the color image as the first page of a multi-page document so
        // the depth layer can be appended as an additional directory below.
        TIFFSetField(tif, TIFFTAG_SUBFILETYPE, FILETYPE_PAGE);
        TIFFSetField(tif, TIFFTAG_PAGENUMBER, 0, 2);
    }

    // A failed write (e.g. a full disk) must not go unnoticed: the file would
    // be truncated.
    const auto throwWriteError = [&]() {
        TIFFClose(tif);
        throw std::runtime_error("Failed to write TIFF file: " + filepath.u8string());
    };

    if (!writeTiffPixels(tif, rgb.data(), width, height, 4)) {
        throwWriteError();
    }

    if (hasZBuffer) {
        // Append the depth buffer as a second directory. Readers that only
        // look at the first page ignore it, keeping the file compatible with
        // common software.
        if (!TIFFWriteDirectory(tif)) {
            throwWriteError();
        }

        TIFFSetField(tif, TIFFTAG_IMAGEWIDTH, width);
        TIFFSetField(tif, TIFFTAG_IMAGELENGTH, height);
        TIFFSetField(tif, TIFFTAG_SAMPLESPERPIXEL, 1);
        TIFFSetField(tif, TIFFTAG_BITSPERSAMPLE, 32);
        TIFFSetField(tif, TIFFTAG_SAMPLEFORMAT, SAMPLEFORMAT_IEEEFP);
        TIFFSetField(tif, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_MINISBLACK);
        TIFFSetField(tif, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
        TIFFSetField(tif, TIFFTAG_COMPRESSION, COMPRESSION_ADOBE_DEFLATE);
        TIFFSetField(tif, TIFFTAG_PREDICTOR, PREDICTOR_FLOATINGPOINT);
        TIFFSetField(tif, TIFFTAG_ROWSPERSTRIP, TIFFDefaultStripSize(tif, 0));
        TIFFSetField(tif, TIFFTAG_SUBFILETYPE, FILETYPE_PAGE);
        TIFFSetField(tif, TIFFTAG_PAGENUMBER, 1, 2);
        TIFFSetField(tif, TIFFTAG_PAGENAME, "ZBuffer");

        if (!writeTiffPixels(tif, z.data(), width, height, 1)) {
            throwWriteError();
        }
    }

    // Writes the last directory
    if (!TIFFFlush(tif)) {
        throwWriteError();
    }

    TIFFClose(tif);
}


void Image::load_exr(
    const std::filesystem::path& filepath,
    std::vector<float>& rgb,
    std::vector<float>& z,
    uint32_t& width, uint32_t& height,
    bool& hasZBuffer)
{
    rgb.clear();
    z.clear();
    width = 0;
    height = 0;
    hasZBuffer = false;

    // tinyexr expects UTF-8 file names
    const std::string filename = filepath.u8string();

    EXRVersion version;
    if (ParseEXRVersionFromFile(&version, filename.c_str()) != TINYEXR_SUCCESS) {
        throw std::runtime_error("Not a valid EXR file: " + filename);
    }

    if (version.multipart || version.tiled) {
        throw std::runtime_error("Unsupported EXR format, single part scanline image expected: " + filename);
    }

    EXRHeader header;
    InitEXRHeader(&header);

    const char* err = nullptr;
    if (ParseEXRHeaderFromFile(&header, &version, filename.c_str(), &err)
        != TINYEXR_SUCCESS) {
		std::string errorMessage;

        if (err) {
            errorMessage = err;
            FreeEXRErrorMessage(err);
        }

		throw std::runtime_error("Failed to parse EXR header: " + errorMessage);
    }

    // Read everything back as full float.
    for (int i = 0; i < header.num_channels; i++) {
        header.requested_pixel_types[i] = TINYEXR_PIXELTYPE_FLOAT;
    }

    EXRImage image;
    InitEXRImage(&image);

    if (LoadEXRImageFromFile(&image, &header, filename.c_str(), &err)
        != TINYEXR_SUCCESS) {
		std::string errorMessage;

        if (err) {
			errorMessage = err;
            FreeEXRErrorMessage(err);
        }
        FreeEXRHeader(&header);

		throw std::runtime_error("Failed to load EXR image: " + errorMessage);
    }

    width = static_cast<uint32_t>(image.width);
    height = static_cast<uint32_t>(image.height);

    int channelR = -1;
    int channelG = -1;
    int channelB = -1;
    int channelZ = -1;

    for (int i = 0; i < header.num_channels; i++) {
        const char* name = header.channels[i].name;

        if (strcmp(name, "R") == 0) {
            channelR = i;
        }
        else if (strcmp(name, "G") == 0) {
            channelG = i;
        }
        else if (strcmp(name, "B") == 0) {
            channelB = i;
        }
        else if (strcmp(name, "Z") == 0) {
            channelZ = i;
        }
    }

    const size_t numPixels = static_cast<size_t>(width) * height;

    rgb.resize(numPixels * 3);

    const float* srcR = channelR >= 0
        ? reinterpret_cast<const float*>(image.images[channelR]) : nullptr;
    const float* srcG = channelG >= 0
        ? reinterpret_cast<const float*>(image.images[channelG]) : nullptr;
    const float* srcB = channelB >= 0
        ? reinterpret_cast<const float*>(image.images[channelB]) : nullptr;

    for (size_t iPx = 0; iPx < numPixels; iPx++) {
        rgb[3 * iPx + 0] = srcR ? srcR[iPx] : 0.0f;
        rgb[3 * iPx + 1] = srcG ? srcG[iPx] : 0.0f;
        rgb[3 * iPx + 2] = srcB ? srcB[iPx] : 0.0f;
    }

    if (channelZ >= 0) {
        const float* srcZ =
            reinterpret_cast<const float*>(image.images[channelZ]);

        z.resize(numPixels);

        for (size_t iPx = 0; iPx < numPixels; iPx++) {
            z[iPx] = srcZ[iPx];
        }
    }

    FreeEXRImage(&image);
    FreeEXRHeader(&header);

    hasZBuffer = channelZ >= 0;
}


void Image::save_exr(
    const std::filesystem::path& filepath,
    const std::vector<float>& rgb,
    const std::vector<float>& z,
    uint32_t width, uint32_t height,
    const std::string& settings,
    const std::string& camera)
{
    const bool hasZBuffer = !z.empty();
    const int numChannels = hasZBuffer ? 5 : 4;

    EXRHeader header;
    InitEXRHeader(&header);

    EXRImage image;
    InitEXRImage(&image);

    image.num_channels = numChannels;
    image.width = static_cast<int>(width);
    image.height = static_cast<int>(height);

    const size_t numPixels = static_cast<size_t>(width) * height;

    // De-interleave into planar channels.
    std::vector<float> planes[4];

    for (size_t iImage = 0; iImage < 4; iImage++) {
        planes[iImage].resize(numPixels);

        for (size_t iPx = 0; iPx < numPixels; iPx++) {
            planes[iImage][iPx] = rgb[4 * iPx + iImage];
        }
    }

    // EXR requires channels sorted alphabetically: B, G, R, Z
    float* image_ptr[5];
    image_ptr[0] = planes[3].data(); // A
    image_ptr[1] = planes[2].data(); // B
    image_ptr[2] = planes[1].data(); // G
    image_ptr[3] = planes[0].data(); // R

    if (hasZBuffer) {
        image_ptr[4] = const_cast<float*>(z.data()); // Z
    }

    image.images = reinterpret_cast<unsigned char**>(image_ptr);

    header.num_channels = numChannels;

    // Lossless: much smaller files than uncompressed ones.
    header.compression_type = TINYEXR_COMPRESSIONTYPE_ZIP;

    header.channels =
        static_cast<EXRChannelInfo*>(
            malloc(sizeof(EXRChannelInfo) * numChannels));

    strcpy(header.channels[0].name, "A");
    strcpy(header.channels[1].name, "B");
    strcpy(header.channels[2].name, "G");
    strcpy(header.channels[3].name, "R");

    if (hasZBuffer) {
        strcpy(header.channels[4].name, "Z");
    }

    header.pixel_types =
        static_cast<int*>(malloc(sizeof(int) * numChannels));

    header.requested_pixel_types =
        static_cast<int*>(malloc(sizeof(int) * numChannels));

    for (int i = 0; i < 4; i++) {
        header.pixel_types[i]           = TINYEXR_PIXELTYPE_FLOAT;
        header.requested_pixel_types[i] = settings.empty() ? TINYEXR_PIXELTYPE_HALF : TINYEXR_PIXELTYPE_FLOAT;
    }

    if (hasZBuffer) {
        // Keep depth at full float precision.
        header.pixel_types[4]           = TINYEXR_PIXELTYPE_FLOAT;
        header.requested_pixel_types[4] = TINYEXR_PIXELTYPE_FLOAT;
    }

    EXRAttribute attributes[2] = {};
    int attributeCount = 0;

    const auto addAttribute = [&](const char* name, const std::string& text) {
        if (text.empty()) {
            return;
        }

        EXRAttribute& attribute = attributes[attributeCount++];

        strcpy(attribute.name, name);
        strcpy(attribute.type, "string");
        attribute.value = reinterpret_cast<unsigned char*>(const_cast<char*>(text.data()));
        attribute.size = static_cast<int>(text.size());
    };

    addAttribute(ExrAttributeSettings, settings);
    addAttribute(ExrAttributeCamera, camera);

    header.custom_attributes = attributes;
    header.num_custom_attributes = attributeCount;

    const char* err = nullptr;

    int ret = SaveEXRImageToFile(
        &image,
        &header,
        filepath.u8string().c_str(),    // tinyexr expects UTF-8 file names
        &err);

    free(header.channels);
    free(header.pixel_types);
    free(header.requested_pixel_types);

    if (ret != TINYEXR_SUCCESS) {
		std::string errorMessage;

        if (err) {
			errorMessage = err;
            FreeEXRErrorMessage(err);
        }

        throw std::runtime_error("Failed to save EXR image: " + filepath.u8string() + " Error: " + errorMessage);
    }
}


std::string Image::load_settings(const std::filesystem::path& filepath)
{
    return trimSettings(readMetadataText(filepath, TiffTagSettings, ExrAttributeSettings));
}


std::string Image::load_camera(const std::filesystem::path& filepath)
{
    return readMetadataText(filepath, TiffTagCamera, ExrAttributeCamera);
}


void Image::write_settings(const std::filesystem::path& filepath, const std::string& settings)
{
    const std::filesystem::perms permissions = std::filesystem::status(filepath).permissions();

    if ((permissions & std::filesystem::perms::owner_write) == std::filesystem::perms::none) {
        throw std::runtime_error("The file is read-only: " + filepath.u8string());
    }

    if (!overwriteSettings(filepath, settings)) {
        replaceFile(filepath, [&](const std::filesystem::path& temporaryPath) {
            copy_with_settings(filepath, temporaryPath, settings);
        });
    }
}


void Image::copy_with_settings(
    const std::filesystem::path& source,
    const std::filesystem::path& destination,
    const std::string& settings)
{
    if (lowercaseExtension(source) == ".exr") {
        copyExrWithSettings(source, destination, padSettings(settings));
        return;
    }

    std::filesystem::copy_file(source, destination, std::filesystem::copy_options::overwrite_existing);
    replaceTiffSettings(destination, padSettings(settings));
}


void Image::load_thumbnail(
    const std::filesystem::path& filepath,
    uint32_t maxWidth, uint32_t maxHeight,
    std::vector<uint8_t>& rgba,
    uint32_t& width, uint32_t& height,
    bool& hasSettings)
{
    if (lowercaseExtension(filepath) == ".exr") {
        std::vector<float> rgb;
        std::vector<float> z;
        uint32_t srcWidth, srcHeight;
        bool hasZBuffer;

        load_exr(filepath, rgb, z, srcWidth, srcHeight, hasZBuffer);

        ThumbnailBuilder thumbnail(srcWidth, srcHeight, maxWidth, maxHeight);

        reducePixels(rgb, srcWidth, thumbnail);

        width  = thumbnail.width();
        height = thumbnail.height();
        rgba   = thumbnail.takePixels();
        hasSettings = !load_settings(filepath).empty();
        return;
    }

    const TiffPointer tif(openTiff(filepath, "r"), TIFFClose);

    if (!tif) {
        throw std::runtime_error("Failed to open TIFF file: " + filepath.u8string());
    }

    uint32_t srcWidth = 0;
    uint32_t srcHeight = 0;
    uint16_t samplesPerPixel = 1;
    const char* settings = nullptr;

    TIFFGetField(tif.get(), TIFFTAG_IMAGEWIDTH, &srcWidth);
    TIFFGetField(tif.get(), TIFFTAG_IMAGELENGTH, &srcHeight);
    TIFFGetFieldDefaulted(tif.get(), TIFFTAG_SAMPLESPERPIXEL, &samplesPerPixel);

    if (!isFloatTiffDirectory(tif.get()) || TIFFIsTiled(tif.get()) || samplesPerPixel < 3 || srcWidth == 0 || srcHeight == 0) {
        throw std::runtime_error("Unsupported TIFF format, 32 bit float RGB expected: " + filepath.u8string());
    }

    hasSettings = TIFFGetField(tif.get(), TiffTagSettings, &settings) && settings && !trimSettings(settings).empty();

    ThumbnailBuilder thumbnail(srcWidth, srcHeight, maxWidth, maxHeight);

    if (!reduceTiff(tif.get(), thumbnail, srcHeight, samplesPerPixel)) {
        throw std::runtime_error("Failed to read TIFF file: " + filepath.u8string());
    }

    width  = thumbnail.width();
    height = thumbnail.height();
    rgba   = thumbnail.takePixels();
}


void Image::load_reduced(
    const std::filesystem::path& filepath,
    uint32_t maxSize,
    std::vector<float>& rgb,
    std::vector<float>& z,
    uint32_t& width, uint32_t& height,
    uint32_t& srcWidth, uint32_t& srcHeight)
{
    z.clear();

    if (lowercaseExtension(filepath) == ".exr") {
        std::vector<float> srcRgb;
        std::vector<float> srcZ;
        bool hasZBuffer;

        load_exr(filepath, srcRgb, srcZ, srcWidth, srcHeight, hasZBuffer);

        ReducedImageBuilder image(srcWidth, srcHeight, maxSize, maxSize);
        reducePixels(srcRgb, srcWidth, image);

        width  = image.width();
        height = image.height();
        rgb    = image.takePixels();

        if (hasZBuffer) {
            z = reduceDepth(srcWidth, srcHeight, width, height, 1, [&](uint32_t row) { return &srcZ[(size_t)row * srcWidth]; });
        }

        return;
    }

    const TiffPointer tif(openTiff(filepath, "r"), TIFFClose);

    if (!tif) {
        throw std::runtime_error("Failed to open TIFF file: " + filepath.u8string());
    }

    uint16_t samplesPerPixel = 1;

    srcWidth = 0;
    srcHeight = 0;

    TIFFGetField(tif.get(), TIFFTAG_IMAGEWIDTH, &srcWidth);
    TIFFGetField(tif.get(), TIFFTAG_IMAGELENGTH, &srcHeight);
    TIFFGetFieldDefaulted(tif.get(), TIFFTAG_SAMPLESPERPIXEL, &samplesPerPixel);

    if (!isFloatTiffDirectory(tif.get()) || TIFFIsTiled(tif.get()) || samplesPerPixel < 3 || srcWidth == 0 || srcHeight == 0) {
        throw std::runtime_error("Unsupported TIFF format, 32 bit float RGB expected: " + filepath.u8string());
    }

    ReducedImageBuilder image(srcWidth, srcHeight, maxSize, maxSize);

    if (!reduceTiff(tif.get(), image, srcHeight, samplesPerPixel)) {
        throw std::runtime_error("Failed to read TIFF file: " + filepath.u8string());
    }

    width  = image.width();
    height = image.height();
    rgb    = image.takePixels();

    // Optional depth image, as in load_tiff()
    if (TIFFReadDirectory(tif.get())) {
        uint32_t depthWidth = 0;
        uint32_t depthHeight = 0;

        TIFFGetField(tif.get(), TIFFTAG_IMAGEWIDTH, &depthWidth);
        TIFFGetField(tif.get(), TIFFTAG_IMAGELENGTH, &depthHeight);
        TIFFGetFieldDefaulted(tif.get(), TIFFTAG_SAMPLESPERPIXEL, &samplesPerPixel);

        if (isFloatTiffDirectory(tif.get()) && !TIFFIsTiled(tif.get()) && depthWidth == srcWidth && depthHeight == srcHeight) {
            TiffRows rows(tif.get(), srcHeight);

            z = reduceDepth(srcWidth, srcHeight, width, height, samplesPerPixel, [&](uint32_t row) { return rows.read(row); });
        }
    }
}


void Image::save_image_ldr(
    const std::filesystem::path& filepath,
    const std::vector<uint8_t>& pixels,
    uint32_t width, uint32_t height,
    uint32_t channels,
    int jpegQuality)
{
    // stb expects UTF-8 file names (STBIW_WINDOWS_UTF8)
    const std::string filename = filepath.u8string();
    const std::string ext = lowercaseExtension(filepath);

    if (ext == ".tiff" || ext == ".tif") {
        saveTiffLDR(filepath, pixels.data(), width, height, channels, 8);
        return;
    }

    int ret = 0;

    if (ext == ".png") {
        ret = stbi_write_png(filename.c_str(), width, height, channels, pixels.data(), channels * sizeof(uint8_t) * width);
    }
    else if (ext == ".jpg" || ext == ".jpeg") {
        ret = stbi_write_jpg(filename.c_str(), width, height, channels, pixels.data(), jpegQuality);
    }
    else if (ext == ".bmp") {
        ret = stbi_write_bmp(filename.c_str(), width, height, channels, pixels.data());
    }
    else if (ext == ".tga") {
        ret = stbi_write_tga(filename.c_str(), width, height, channels, pixels.data());
    }

    if (ret == 0) {
        throw std::runtime_error("Failed to save image: " + filename);
    }
}


void Image::save_image_ldr(
    const std::filesystem::path& filepath,
    const std::vector<uint16_t>& pixels,
    uint32_t width, uint32_t height,
    uint32_t channels)
{
    const std::string ext = lowercaseExtension(filepath);

    if (ext == ".png") {
        savePng16(filepath, pixels, width, height, channels);
    }
    else if (ext == ".tiff" || ext == ".tif") {
        saveTiffLDR(filepath, pixels.data(), width, height, channels, 16);
    }
    else {
        throw std::runtime_error("Unsupported 16 bit image format: " + filepath.u8string());
    }
}
