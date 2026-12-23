#include <app/ThumbnailStore.h>

#include <io/FileName.h>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include <stb_image.h>
#include <stb_image_write.h>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>


namespace {

constexpr const char* EXTENSION = ".thumbnail";


// First line of a file: what its image is the thumbnail of.
std::string header(int version, const std::filesystem::path& filepath, SDL_Time modifyTime)
{
    return "EDSS thumbnail " + std::to_string(version) + " " + std::to_string(modifyTime) + " " + filepath.u8string();
}


// FNV-1a: std::hash may change between two versions of the application.
uint64_t hashText(const std::string& text)
{
    uint64_t hash = 14695981039346656037ull;

    for (const char c : text) {
        hash = (hash ^ (unsigned char)c) * 1099511628211ull;
    }

    return hash;
}


void append(void* context, void* data, int size)
{
    static_cast<std::string*>(context)->append(static_cast<const char*>(data), (size_t)size);
}


// JPEG image, or PNG when it is not opaque.
std::string encode(const ThumbnailImage& thumbnail)
{
    constexpr int JPEG_QUALITY = 90;

    const int width  = (int)thumbnail.width;
    const int height = (int)thumbnail.height;

    bool opaque = true;

    for (size_t i = 3; i < thumbnail.pixels.size() && opaque; i += 4) {
        opaque = thumbnail.pixels[i] == 255;
    }

    std::string data;

    if (opaque) {
        stbi_write_jpg_to_func(append, &data, width, height, 4, thumbnail.pixels.data(), JPEG_QUALITY);
    }
    else {
        stbi_write_png_to_func(append, &data, width, height, 4, thumbnail.pixels.data(), 4 * width);
    }

    return data;
}

} // namespace


ThumbnailStore::ThumbnailStore(std::filesystem::path folder)
    : _folder(std::move(folder))
{
    if (!_folder.empty()) {
        std::error_code error;
        std::filesystem::create_directories(_folder, error);
    }
}


std::filesystem::path ThumbnailStore::thumbnailPath(const std::filesystem::path& filepath) const
{
    char name[17];
    std::snprintf(name, sizeof(name), "%016llx", (unsigned long long)hashText(filepath.u8string()));

    return _folder / (std::string(name) + EXTENSION);
}


std::optional<ThumbnailImage> ThumbnailStore::load(const std::filesystem::path& filepath, SDL_Time modifyTime) const
{
    if (_folder.empty()) {
        return std::nullopt;
    }

    std::ifstream file(thumbnailPath(filepath), std::ios::binary);
    std::string line, edited;

    if (!std::getline(file, line) || line != header(Version, filepath, modifyTime) || !std::getline(file, edited)) {
        return std::nullopt;
    }

    const std::string data{ std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };

    int width = 0;
    int height = 0;

    stbi_uc* pixels = stbi_load_from_memory(
        reinterpret_cast<const stbi_uc*>(data.data()), (int)data.size(), &width, &height, nullptr, 4);

    if (pixels == nullptr) {
        return std::nullopt;
    }

    ThumbnailImage thumbnail;
    thumbnail.pixels.assign(pixels, pixels + (size_t)width * height * 4);
    thumbnail.width  = (uint32_t)width;
    thumbnail.height = (uint32_t)height;
    thumbnail.edited = edited == "edited";

    stbi_image_free(pixels);

    return thumbnail;
}


void ThumbnailStore::save(const std::filesystem::path& filepath, SDL_Time modifyTime, const ThumbnailImage& thumbnail) const
{
    if (_folder.empty()) {
        return;
    }

    try {
        io::replaceFile(thumbnailPath(filepath), [&](const std::filesystem::path& temporaryPath) {
            std::ofstream file(temporaryPath, std::ios::binary);

            file << header(Version, filepath, modifyTime) << '\n'
                 << (thumbnail.edited ? "edited" : "original") << '\n'
                 << encode(thumbnail);

            file.close();

            if (!file) {
                throw std::runtime_error("Failed to write file: " + temporaryPath.u8string());
            }
        });
    }
    catch (const std::exception& e) {
        SDL_Log("Failed to keep a thumbnail: %s", e.what());
    }
}


void ThumbnailStore::removeOldest() const
{
    if (_folder.empty()) {
        return;
    }

    std::vector<std::pair<std::filesystem::file_time_type, std::filesystem::path>> files;
    std::error_code error;

    for (std::filesystem::directory_iterator it(_folder, error), end; !error && it != end; it.increment(error)) {
        std::error_code timeError;
        const std::filesystem::file_time_type time = it->last_write_time(timeError);

        if (!timeError && it->path().extension() == EXTENSION) {
            files.emplace_back(time, it->path());
        }
    }

    if (files.size() <= MaxFiles) {
        return;
    }

    std::sort(files.begin(), files.end());

    for (size_t i = 0; i < files.size() - MaxFiles; ++i) {
        std::filesystem::remove(files[i].second, error);
    }
}
