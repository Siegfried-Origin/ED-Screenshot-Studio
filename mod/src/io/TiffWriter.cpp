#include "TiffWriter.h"

#include <miniz.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <fstream>
#include <limits>
#include <thread>


namespace
{
    // TIFF 6.0 tags and field types used by the writer
    enum Tag : uint16_t
    {
        TAG_NEW_SUBFILE_TYPE  = 254,
        TAG_IMAGE_WIDTH       = 256,
        TAG_IMAGE_LENGTH      = 257,
        TAG_BITS_PER_SAMPLE   = 258,
        TAG_COMPRESSION       = 259,
        TAG_PHOTOMETRIC       = 262,
        TAG_STRIP_OFFSETS     = 273,
        TAG_SAMPLES_PER_PIXEL = 277,
        TAG_ROWS_PER_STRIP    = 278,
        TAG_STRIP_BYTE_COUNTS = 279,
        TAG_PLANAR_CONFIG     = 284,
        TAG_PAGE_NAME         = 285,
        TAG_PAGE_NUMBER       = 297,
        TAG_SOFTWARE          = 305,
        TAG_DATE_TIME         = 306,
        TAG_SAMPLE_FORMAT     = 339,
        TAG_CAMERA            = 65211 // Private. ED Screenshot Studio has its settings in 65210.
    };

    enum FieldType : uint16_t
    {
        TYPE_ASCII = 2,
        TYPE_SHORT = 3,
        TYPE_LONG  = 4
    };

    constexpr uint16_t COMPRESSION_ADOBE_DEFLATE = 8;
    constexpr uint16_t PHOTOMETRIC_MINISBLACK    = 1;
    constexpr uint16_t PHOTOMETRIC_RGB           = 2;
    constexpr uint16_t SAMPLEFORMAT_IEEEFP       = 3;
    constexpr uint32_t FILETYPE_PAGE             = 2;

    // Uncompressed size targeted for each strip
    constexpr size_t STRIP_SIZE = 1 << 20;

    // Strips compressed in parallel by each thread before being written:
    // bounds the memory used by the compressed data
    constexpr uint32_t STRIPS_PER_THREAD = 4;


    struct IfdEntry
    {
        uint16_t tag;
        uint16_t type;
        uint32_t count;
        std::vector<uint8_t> value; // Little endian, stored after the IFD when larger than 4 bytes
    };


    IfdEntry makeShorts(uint16_t tag, const std::vector<uint16_t>& values)
    {
        IfdEntry entry = { tag, TYPE_SHORT, (uint32_t)values.size(), {} };
        entry.value.resize(values.size() * sizeof(uint16_t));
        std::memcpy(entry.value.data(), values.data(), entry.value.size());

        return entry;
    }


    IfdEntry makeLongs(uint16_t tag, const std::vector<uint32_t>& values)
    {
        IfdEntry entry = { tag, TYPE_LONG, (uint32_t)values.size(), {} };
        entry.value.resize(values.size() * sizeof(uint32_t));
        std::memcpy(entry.value.data(), values.data(), entry.value.size());

        return entry;
    }


    IfdEntry makeAscii(uint16_t tag, const std::string& text)
    {
        // The count includes the terminating NUL
        IfdEntry entry = { tag, TYPE_ASCII, (uint32_t)text.size() + 1, {} };
        entry.value.assign(text.begin(), text.end());
        entry.value.push_back(0);

        return entry;
    }


    class TiffFile
    {
    public:
        TiffFile(const std::filesystem::path& path)
            : _out(path, std::ios::binary | std::ios::trunc)
        {
            // Little endian header, the first IFD offset is patched later
            const uint8_t header[8] = { 'I', 'I', 42, 0, 0, 0, 0, 0 };
            _out.write((const char*)header, sizeof(header));
            _nextIfdOffsetPos = 4;
        }

        bool good() const { return _out.good() && !_tooLarge; }

        bool writePage(const TiffWriter::Page& page, uint16_t pageIndex, uint16_t pageCount)
        {
            const size_t rowSize = (size_t)page.width * page.channels * sizeof(float);
            const uint32_t rowsPerStrip = (uint32_t)std::max<size_t>(1, STRIP_SIZE / rowSize);
            const uint32_t stripCount = (page.height + rowsPerStrip - 1) / rowsPerStrip;

            std::vector<uint32_t> stripOffsets(stripCount);
            std::vector<uint32_t> stripByteCounts(stripCount);

            // Deflate is the slow part: compress batches of strips on all
            // cores, then write them in order
            const uint32_t threadCount = std::max(1u, std::thread::hardware_concurrency());
            const uint32_t batchSize = threadCount * STRIPS_PER_THREAD;
            std::vector<std::vector<uint8_t>> compressed(std::min(batchSize, stripCount));

            for (uint32_t batchStart = 0; batchStart < stripCount; batchStart += batchSize) {
                const uint32_t batchCount = std::min(batchSize, stripCount - batchStart);
                std::atomic<uint32_t> nextStrip = 0;
                std::atomic<bool> success = true;

                auto compressStrips = [&]() {
                    for (uint32_t i = nextStrip++; i < batchCount && success; i = nextStrip++) {
                        if (!compressStrip(page, batchStart + i, rowsPerStrip, compressed[i])) {
                            success = false;
                        }
                    }
                };

                std::vector<std::thread> threads;

                for (uint32_t iThread = 1; iThread < std::min(threadCount, batchCount); iThread++) {
                    threads.emplace_back(compressStrips);
                }

                compressStrips();

                for (std::thread& thread : threads) {
                    thread.join();
                }

                if (!success) {
                    return false;
                }

                for (uint32_t i = 0; i < batchCount; i++) {
                    stripOffsets[batchStart + i] = writeData(compressed[i].data(), compressed[i].size());
                    stripByteCounts[batchStart + i] = (uint32_t)compressed[i].size();
                }
            }

            const std::vector<uint16_t> bitsPerSample(page.channels, 32);
            const std::vector<uint16_t> sampleFormat(page.channels, SAMPLEFORMAT_IEEEFP);

            // Entries must be sorted by tag
            std::vector<IfdEntry> entries;
            entries.push_back(makeLongs(TAG_NEW_SUBFILE_TYPE, { pageCount > 1 ? FILETYPE_PAGE : 0 }));
            entries.push_back(makeLongs(TAG_IMAGE_WIDTH, { page.width }));
            entries.push_back(makeLongs(TAG_IMAGE_LENGTH, { page.height }));
            entries.push_back(makeShorts(TAG_BITS_PER_SAMPLE, bitsPerSample));
            entries.push_back(makeShorts(TAG_COMPRESSION, { COMPRESSION_ADOBE_DEFLATE }));
            entries.push_back(makeShorts(TAG_PHOTOMETRIC, { page.channels == 3 ? PHOTOMETRIC_RGB : PHOTOMETRIC_MINISBLACK }));
            entries.push_back(makeLongs(TAG_STRIP_OFFSETS, stripOffsets));
            entries.push_back(makeShorts(TAG_SAMPLES_PER_PIXEL, { (uint16_t)page.channels }));
            entries.push_back(makeLongs(TAG_ROWS_PER_STRIP, { rowsPerStrip }));
            entries.push_back(makeLongs(TAG_STRIP_BYTE_COUNTS, stripByteCounts));
            entries.push_back(makeShorts(TAG_PLANAR_CONFIG, { 1 }));

            if (!page.name.empty()) {
                entries.push_back(makeAscii(TAG_PAGE_NAME, page.name));
            }

            if (pageCount > 1) {
                entries.push_back(makeShorts(TAG_PAGE_NUMBER, { pageIndex, pageCount }));
            }

            if (!page.metadata.software.empty()) {
                entries.push_back(makeAscii(TAG_SOFTWARE, page.metadata.software));
            }

            const std::string date = page.metadata.getLocalDate();

            if (!date.empty()) {
                entries.push_back(makeAscii(TAG_DATE_TIME, date));
            }

            entries.push_back(makeShorts(TAG_SAMPLE_FORMAT, sampleFormat));

            if (!page.metadata.camera.empty()) {
                entries.push_back(makeAscii(TAG_CAMERA, page.metadata.camera));
            }

            writeIfd(entries);

            return good();
        }

    private:
        static bool compressStrip(
            const TiffWriter::Page& page,
            uint32_t iStrip,
            uint32_t rowsPerStrip,
            std::vector<uint8_t>& compressed)
        {
            const size_t rowSize = (size_t)page.width * page.channels * sizeof(float);
            const uint32_t firstRow = iStrip * rowsPerStrip;
            const uint32_t rowCount = std::min(rowsPerStrip, page.height - firstRow);

            const uint8_t* src = (const uint8_t*)(page.data + (size_t)firstRow * page.width * page.channels);
            const mz_ulong srcSize = (mz_ulong)(rowCount * rowSize);

            mz_ulong dstSize = mz_compressBound(srcSize);
            compressed.resize(dstSize);

            if (mz_compress(compressed.data(), &dstSize, src, srcSize) != MZ_OK) {
                return false;
            }

            compressed.resize(dstSize);

            return true;
        }

        // Appends data at the end of the file, on a word boundary as required
        // by the specification. Returns the offset of the data.
        uint32_t writeData(const void* data, size_t size)
        {
            if (_out.tellp() % 2 != 0) {
                _out.put(0);
            }

            const uint64_t offset = (uint64_t)_out.tellp();

            // Classic TIFF uses 32-bit offsets
            if (offset + size > std::numeric_limits<uint32_t>::max()) {
                _tooLarge = true;
            }

            _out.write((const char*)data, size);

            return (uint32_t)offset;
        }

        void writeIfd(std::vector<IfdEntry>& entries)
        {
            // Values that do not fit in the entry are stored before the IFD
            std::vector<uint32_t> valueOffsets(entries.size(), 0);

            for (size_t i = 0; i < entries.size(); i++) {
                if (entries[i].value.size() > 4) {
                    valueOffsets[i] = writeData(entries[i].value.data(), entries[i].value.size());
                }
            }

            std::vector<uint8_t> ifd;

            auto put16 = [&ifd](uint16_t v) { ifd.insert(ifd.end(), (uint8_t*)&v, (uint8_t*)&v + 2); };
            auto put32 = [&ifd](uint32_t v) { ifd.insert(ifd.end(), (uint8_t*)&v, (uint8_t*)&v + 4); };

            put16((uint16_t)entries.size());

            for (size_t i = 0; i < entries.size(); i++) {
                const IfdEntry& entry = entries[i];

                put16(entry.tag);
                put16(entry.type);
                put32(entry.count);

                if (entry.value.size() > 4) {
                    put32(valueOffsets[i]);
                }
                else {
                    // Small values are stored in the entry, left aligned
                    uint8_t inlineValue[4] = { 0, 0, 0, 0 };
                    std::memcpy(inlineValue, entry.value.data(), entry.value.size());
                    ifd.insert(ifd.end(), inlineValue, inlineValue + 4);
                }
            }

            // Offset of the next IFD, patched when another page is written
            const size_t nextIfdOffsetInIfd = ifd.size();
            put32(0);

            const uint32_t ifdOffset = writeData(ifd.data(), ifd.size());

            // Link the previous IFD (or the header) to this one
            const std::streampos end = _out.tellp();
            _out.seekp(_nextIfdOffsetPos);
            _out.write((const char*)&ifdOffset, sizeof(ifdOffset));
            _out.seekp(end);

            _nextIfdOffsetPos = ifdOffset + nextIfdOffsetInIfd;
        }

    private:
        std::ofstream _out;
        std::streamoff _nextIfdOffsetPos;
        bool _tooLarge = false;
    };
}


bool TiffWriter::write(const std::filesystem::path& path, const std::vector<Page>& pages)
{
    if (pages.empty()) {
        return false;
    }

    for (const Page& page : pages) {
        if (page.width == 0 || page.height == 0 || page.data == nullptr ||
            (page.channels != 1 && page.channels != 3)) {
            return false;
        }
    }

    TiffFile file(path);

    for (size_t iPage = 0; iPage < pages.size(); iPage++) {
        if (!file.writePage(pages[iPage], (uint16_t)iPage, (uint16_t)pages.size())) {
            return false;
        }
    }

    return file.good();
}
