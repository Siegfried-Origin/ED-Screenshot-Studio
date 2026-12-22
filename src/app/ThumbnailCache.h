#pragma once

#include <vkutils/Buffer.h>
#include <vkutils/Device.h>
#include <vkutils/Image.h>

#include <SDL3/SDL.h>
#include <imgui.h>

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


// Thumbnails of the images shown by the library. They are read by background
// threads, only for the images on screen, and kept in the cells of a single GPU
// image: the least recently shown ones are replaced.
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

        // True when the file holds the settings of an edited image.
        bool edited = false;
    };

    // wakeUp is called, from another thread, when a thumbnail is ready.
    ThumbnailCache(const GPU::Device& device, std::function<void()> wakeUp);
    ~ThumbnailCache();

    ThumbnailCache(const ThumbnailCache&) = delete;
    ThumbnailCache& operator=(const ThumbnailCache&) = delete;

    // Copies the thumbnails just read to the GPU. To call once per frame,
    // before get(), when the commands of the previous frame are complete.
    void cmdUpdate(VkCommandBuffer commandBuffer);

    ImTextureID texture() const { return (ImTextureID)_descriptorSet; }

    // Thumbnail of a file to show in this frame. Without it yet, returns
    // nullptr and asks for it. It is read again when modifyTime changes.
    const Thumbnail* get(const std::filesystem::path& filepath, SDL_Time modifyTime);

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
    };

    struct Result
    {
        Request request;
        std::vector<uint8_t> pixels;    // RGBA, empty when the reading failed
        uint32_t width = 0;
        uint32_t height = 0;
        bool edited = false;
    };

    // Cell of the GPU image
    struct Cell
    {
        std::string key;                // Empty for a free cell
        SDL_Time modifyTime = 0;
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

    // Cell of the least recently shown thumbnail, -1 when they are all on
    // screen.
    int findFreeCell() const;

    const GPU::Device& _device;
    std::function<void()> _wakeUp;

    std::unique_ptr<GPU::Image> _image;
    std::unique_ptr<GPU::Buffer> _stagingBuffer;
    VkDescriptorSet _descriptorSet = VK_NULL_HANDLE;

    Uint64 _frame = 1;
    std::vector<Cell> _cells;
    std::unordered_map<std::string, int> _cellIndices;
    std::unordered_map<std::string, Failure> _failures;
    std::vector<Request> _missing;

    // Shared with the threads
    std::mutex _mutex;
    std::condition_variable _condition;
    std::deque<Request> _requests;
    std::set<std::string> _reading;     // Taken from the requests, until the result is used
    std::vector<Result> _results;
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

    // Few enough not to slow down the rest of the application.
    static constexpr int ThreadCount        = 3;
};
