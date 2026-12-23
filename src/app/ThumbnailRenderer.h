#pragma once

#include <app/ImageSettings.h>
#include <app/OffscreenRenderer.h>

#include <SDL3/SDL.h>

#include <vkutils/Device.h>
#include <vkutils/PipelineCache.h>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>


// Renders the thumbnails of the edited images, from a reduced version of the
// original ones: the settings look the same at the size of a thumbnail, without
// the memory and the time that a whole image takes.
//
// Safe to use from several threads: the files are read at the same time, the
// images are rendered one after the other.
class ThumbnailRenderer
{
public:
    // The commands are sent to the given queue, guarded by its mutex.
    ThumbnailRenderer(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        uint32_t queueIndex,
        std::mutex& queueMutex
    );

    ThumbnailRenderer(const ThumbnailRenderer&) = delete;
    ThumbnailRenderer& operator=(const ThumbnailRenderer&) = delete;

    // Settings of an image, from its size.
    using Settings = std::function<ImageSettings(uint32_t width, uint32_t height)>;

    // Image with the given settings, cropped, fitting in the given size: sRGB
    // encoded RGBA pixels. modifyTime is the one of the file. Throws an
    // exception on failure.
    std::vector<uint8_t> render(
        const std::filesystem::path& filepath,
        SDL_Time modifyTime,
        const Settings& settings,
        uint32_t maxWidth, uint32_t maxHeight,
        uint32_t& width, uint32_t& height
    );

    // The settings saved in a file changed, not its image: it does not need to
    // be read again.
    void settingsSaved(const std::filesystem::path& filepath, SDL_Time modifyTime);

    // Releases the memory of the GPU until the next image.
    void release();

private:
    // Longest side of the reduced images. Much larger than a thumbnail: the
    // size of the clarity, of the texture and of the bloom is in pixels.
    static constexpr uint32_t ImageSize = 1920;

    // The renderer has this image. Takes the last save into account.
    bool isOpen(const std::filesystem::path& filepath, SDL_Time modifyTime);

    const GPU::Device& _device;
    const GPU::PipelineCache& _pipelineCache;
    uint32_t _queueIndex;
    std::mutex& _queueMutex;

    // Guards the members below.
    std::mutex _mutex;

    std::unique_ptr<OffscreenRenderer> _renderer;

    // Image kept by the renderer: only its settings change while it is edited.
    std::filesystem::path _filepath;
    SDL_Time _modifyTime = 0;

    // Last save, from another thread which must not wait for a rendering
    struct Save
    {
        std::filesystem::path filepath;
        SDL_Time modifyTime = 0;
    };

    std::mutex _saveMutex;
    Save _save;

    // Size of the whole image
    uint32_t _width = 0;
    uint32_t _height = 0;
};
