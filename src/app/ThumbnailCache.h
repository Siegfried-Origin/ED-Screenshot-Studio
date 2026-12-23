#pragma once

#include <app/ImageSettings.h>
#include <app/ThumbnailRenderer.h>
#include <app/ThumbnailStore.h>

#include <vkutils/Buffer.h>
#include <vkutils/Device.h>
#include <vkutils/Image.h>
#include <vkutils/PipelineCache.h>

#include <SDL3/SDL.h>
#include <imgui.h>

#include <chrono>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>


// Thumbnails of the images shown by the library, with their settings. They are
// made by background threads, only for the images on screen, and kept in the
// cells of a single GPU image: the least recently shown ones are replaced. They
// are also kept on the disk for the next time.
class ThumbnailCache
{
public:
    struct Thumbnail
    {
        // Texture coordinates in texture()
        ImVec2 uvMin;
        ImVec2 uvMax;

        // Width / height
        float aspectRatio = 1.0f;

        // True when the image has settings.
        bool edited = false;
    };

    // The edited images are rendered on the given queue, guarded by its mutex.
    // The thumbnails are kept in folder. wakeUp is called, from another thread,
    // when a thumbnail is ready.
    ThumbnailCache(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        uint32_t queueIndex,
        std::mutex& queueMutex,
        const std::filesystem::path& folder,
        std::function<void()> wakeUp
    );

    ~ThumbnailCache();

    // Ends the background threads: they do not use the GPU anymore. No other
    // thumbnail is made.
    void stop();

    ThumbnailCache(const ThumbnailCache&) = delete;
    ThumbnailCache& operator=(const ThumbnailCache&) = delete;

    // Copies the thumbnails just read to the GPU. To call once per frame,
    // before get(), when the commands of the previous frame are complete.
    void cmdUpdate(VkCommandBuffer commandBuffer);

    ImTextureID texture() const { return (ImTextureID)_descriptorSet; }

    // Thumbnail of a file to show in this frame. Without it yet, returns
    // nullptr and asks for it. It is read again when modifyTime changes.
    const Thumbnail* get(const std::filesystem::path& filepath, SDL_Time modifyTime);

    // Settings of the image being edited, not saved in its file yet, nullptr
    // without any: its thumbnail follows them. To call before get().
    void setUnsavedSettings(const std::filesystem::path& filepath, std::shared_ptr<const ImageSettings> settings);

    // The settings saved in a file changed, not its image: the new thumbnail
    // does not need to read it again.
    void settingsSaved(const std::filesystem::path& filepath, SDL_Time modifyTime);

    // True when the last reading of the file failed.
    bool isUnreadable(const std::filesystem::path& filepath) const;

    // Starts reading the thumbnails which get() asked for, and gives up the
    // ones not needed anymore. To call once per frame, after get().
    void requestMissing();

    // True while thumbnails are being read.
    bool isBusy();

private:
    struct Request
    {
        std::filesystem::path filepath;
        SDL_Time modifyTime = 0;

        // Unsaved settings, nullptr for the ones of the file.
        std::shared_ptr<const ImageSettings> settings;
    };

    struct Result
    {
        Request request;
        ThumbnailImage image;           // Without pixels when the reading failed
    };

    // Cell of the GPU image
    struct Cell
    {
        std::string key;                // Empty for a free cell
        SDL_Time modifyTime = 0;
        std::shared_ptr<const ImageSettings> settings;
        Uint64 lastFrame = 0;
        Thumbnail thumbnail;
    };

    // File which could not be read, e.g. still being written by the game: read
    // again later.
    struct Failure
    {
        SDL_Time modifyTime = 0;
        int count = 0;
        Uint64 retryTime = 0;
    };

    void readThumbnails();
    ThumbnailImage readThumbnail(const Request& request);

    // Cell of the least recently shown thumbnail, -1 when they are all on
    // screen.
    int findFreeCell() const;

    const GPU::Device& _device;
    std::function<void()> _wakeUp;

    ThumbnailStore _store;
    ThumbnailRenderer _renderer;

    std::unique_ptr<GPU::Image> _image;
    std::unique_ptr<GPU::Buffer> _stagingBuffer;
    VkDescriptorSet _descriptorSet = VK_NULL_HANDLE;

    Uint64 _frame = 1;
    std::vector<Cell> _cells;
    std::unordered_map<std::string, int> _cellIndices;
    std::unordered_map<std::string, Failure> _failures;
    std::vector<Request> _missing;

    // Image being edited
    std::filesystem::path _unsavedPath;
    std::shared_ptr<const ImageSettings> _unsavedSettings;

    // Shared with the threads
    std::mutex _mutex;
    std::condition_variable _condition;
    std::deque<Request> _requests;
    std::set<std::string> _reading;     // Taken from the requests, until the result is used
    std::vector<Result> _results;
    bool _rendererUsed = false;
    bool _stop = false;

    std::vector<std::thread> _threads;

    static constexpr uint32_t CellWidth     = 256;
    static constexpr uint32_t CellHeight    = 144;
    static constexpr uint32_t Columns       = 14;
    static constexpr uint32_t Rows          = 24;

    static constexpr VkFormat Format        = VK_FORMAT_R8G8B8A8_UNORM;
    static constexpr size_t CellSize        = (size_t)CellWidth * CellHeight * 4;

    // Thumbnails copied to the GPU per frame
    static constexpr size_t MaxUploads      = 16;

    static constexpr int MaxFailures        = 5;
    static constexpr Uint64 RetryDelay      = 2000;     // ms

    // The renderer is released after this time without any thumbnail to make.
    static constexpr std::chrono::seconds RendererDelay{ 30 };

    // Few enough not to slow down the rest of the application.
    static constexpr int ThreadCount        = 3;
};
