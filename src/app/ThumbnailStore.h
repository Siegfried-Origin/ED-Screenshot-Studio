#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>


// Thumbnail of an image file
struct ThumbnailImage
{
    // RGBA, sRGB encoded, not premultiplied
    std::vector<uint8_t> pixels;
    uint32_t width = 0;
    uint32_t height = 0;

    // The file holds the settings of an edited image.
    bool edited = false;
};


// Thumbnails kept on the disk from one run to the next, a small file for each
// image. Nothing here is worth an error: a missing thumbnail is made again.
//
// Safe to use from several threads, for different images.
class ThumbnailStore
{
public:
    // Without a folder, nothing is kept.
    explicit ThumbnailStore(std::filesystem::path folder);

    // Thumbnail of a file, unless it changed since.
    std::optional<ThumbnailImage> load(const std::filesystem::path& filepath, SDL_Time modifyTime) const;

    // Replaces the previous one of the file.
    void save(const std::filesystem::path& filepath, SDL_Time modifyTime, const ThumbnailImage& thumbnail) const;

    // Removes the oldest thumbnails when there are too many of them.
    void removeOldest() const;

private:
    std::filesystem::path thumbnailPath(const std::filesystem::path& filepath) const;

    std::filesystem::path _folder;

    // To increment when the thumbnails look different, for example after a
    // change of a rendering pass: the previous ones are made again.
    static constexpr int Version = 1;

    // About 10 KB each
    static constexpr size_t MaxFiles = 5000;
};
