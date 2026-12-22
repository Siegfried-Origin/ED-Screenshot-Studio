#include <io/Metadata.h>
#include <io/Image.h>
#include <io/TextFile.h>

#include <tiffio.h>
#include <zlib.h>

#include <cstdint>
#include <memory>
#include <stdexcept>


using namespace io;


namespace {

std::string escapeXml(const std::string& text)
{
    std::string escaped;

    for (const char c : text) {
        switch (c) {
            case '&':   escaped += "&amp;";     break;
            case '<':   escaped += "&lt;";      break;
            case '>':   escaped += "&gt;";      break;
            case '"':   escaped += "&quot;";    break;
            default:    escaped += c;           break;
        }
    }

    return escaped;
}


std::string xmpPacket(const ImageMetadata& metadata)
{
    std::string xmp =
        "<?xpacket begin=\"\xef\xbb\xbf\" id=\"W5M0MpCehiHzreSzNTczkc9d\"?>\n"
        "<x:xmpmeta xmlns:x=\"adobe:ns:meta/\">\n"
        "<rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">\n"
        "<rdf:Description rdf:about=\"\"\n"
        " xmlns:dc=\"http://purl.org/dc/elements/1.1/\"\n"
        " xmlns:xmp=\"http://ns.adobe.com/xap/1.0/\"\n"
        " xmlns:photoshop=\"http://ns.adobe.com/photoshop/1.0/\">\n";

    if (!metadata.dateTime.empty()) {
        const std::string dateTime = escapeXml(metadata.dateTime);

        xmp += "<xmp:CreateDate>" + dateTime + "</xmp:CreateDate>\n";
        xmp += "<photoshop:DateCreated>" + dateTime + "</photoshop:DateCreated>\n";
    }

    if (!metadata.title.empty()) {
        const std::string title = "<rdf:Alt><rdf:li xml:lang=\"x-default\">" + escapeXml(metadata.title) + "</rdf:li></rdf:Alt>";

        xmp += "<dc:title>" + title + "</dc:title>\n";
        xmp += "<dc:description>" + title + "</dc:description>\n";
    }

    if (!metadata.keywords.empty()) {
        xmp += "<dc:subject><rdf:Bag>";

        for (const std::string& keyword : metadata.keywords) {
            xmp += "<rdf:li>" + escapeXml(keyword) + "</rdf:li>";
        }

        xmp += "</rdf:Bag></dc:subject>\n";
    }

    xmp += "</rdf:Description>\n</rdf:RDF>\n</x:xmpmeta>\n<?xpacket end=\"w\"?>";

    return xmp;
}


void appendBigEndian(std::string& data, uint32_t value, int bytes)
{
    for (int shift = 8 * (bytes - 1); shift >= 0; shift -= 8) {
        data += (char)(value >> shift);
    }
}


uint32_t readBigEndian(const std::string& data, size_t position, int bytes)
{
    uint32_t value = 0;

    for (int i = 0; i < bytes; ++i) {
        value = (value << 8) | (uint8_t)data[position + i];
    }

    return value;
}


// Inserts a XMP segment after the JFIF header.
void embedInJpeg(std::string& file, const std::string& xmp)
{
    if (file.size() < 6 || file.compare(0, 3, "\xff\xd8\xff") != 0) {
        throw std::runtime_error("Not a valid JPEG file");
    }

    const bool hasJfifHeader = (uint8_t)file[3] == 0xe0;
    const size_t position = hasJfifHeader ? 4 + readBigEndian(file, 4, 2) : 2;

    // The null character at the end of the identifier is part of it.
    const std::string payload = std::string("http://ns.adobe.com/xap/1.0/") + '\0' + xmp;

    if (position > file.size() || payload.size() + 2 > 0xffff) {
        throw std::runtime_error("The metadata does not fit in the JPEG file");
    }

    std::string segment = "\xff\xe1";
    appendBigEndian(segment, (uint32_t)payload.size() + 2, 2);
    segment += payload;

    file.insert(position, segment);
}


// Inserts a text chunk after the header, which comes first.
void embedInPng(std::string& file, const std::string& xmp)
{
    constexpr size_t SIGNATURE_SIZE = 8;
    constexpr size_t HEADER_CHUNK_SIZE = 25;

    if (file.size() < SIGNATURE_SIZE + HEADER_CHUNK_SIZE || file.compare(1, 3, "PNG") != 0) {
        throw std::runtime_error("Not a valid PNG file");
    }

    // Keyword, not compressed, without language nor translated keyword.
    const std::string data = std::string("iTXtXML:com.adobe.xmp") + std::string(5, '\0') + xmp;

    std::string chunk;
    appendBigEndian(chunk, (uint32_t)data.size() - 4, 4);
    chunk += data;
    appendBigEndian(chunk, (uint32_t)crc32(0, reinterpret_cast<const Bytef*>(data.data()), (uInt)data.size()), 4);

    file.insert(SIGNATURE_SIZE + HEADER_CHUNK_SIZE, chunk);
}


void embedInTiff(const std::filesystem::path& filepath, const std::string& xmp)
{
#ifdef _WIN32
    const std::unique_ptr<TIFF, decltype(&TIFFClose)> tif(TIFFOpenW(filepath.c_str(), "r+"), TIFFClose);
#else
    const std::unique_ptr<TIFF, decltype(&TIFFClose)> tif(TIFFOpen(filepath.c_str(), "r+"), TIFFClose);
#endif

    if (!tif ||
        !TIFFSetField(tif.get(), TIFFTAG_XMLPACKET, (uint32_t)xmp.size(), xmp.data()) ||
        !TIFFRewriteDirectory(tif.get())) {
        throw std::runtime_error("Failed to write the metadata of the TIFF file");
    }
}

} // namespace


void io::embedMetadata(const std::filesystem::path& filepath, const ImageMetadata& metadata)
{
    if (metadata.empty()) {
        return;
    }

    const std::string ext = lowercaseExtension(filepath);
    const std::string xmp = xmpPacket(metadata);

    if (ext == ".tiff" || ext == ".tif") {
        embedInTiff(filepath, xmp);
    }
    else if (ext == ".jpg" || ext == ".jpeg" || ext == ".png") {
        std::string file = readTextFile(filepath);

        if (ext == ".png") {
            embedInPng(file, xmp);
        }
        else {
            embedInJpeg(file, xmp);
        }

        writeTextFile(filepath, file);
    }
}
