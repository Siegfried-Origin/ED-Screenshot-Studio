#include <app/RenderSettings.h>
#include <app/ThumbnailCache.h>

#include <io/Image.h>

#include <backends/imgui_impl_vulkan.h>

#include <algorithm>
#include <cstring>
#include <optional>
#include <string>
#include <utility>


ThumbnailCache::ThumbnailCache(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    uint32_t queueIndex,
    std::mutex& queueMutex,
    const std::filesystem::path& folder,
    std::function<void()> wakeUp)
    : _device(device)
    , _wakeUp(std::move(wakeUp))
    , _store(folder)
    , _renderer(device, pipelineCache, queueIndex, queueMutex)
    , _cells((size_t)Columns * Rows)
{
    _image = std::make_unique<GPU::Image>(
        "Thumbnails",
        _device,
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
        Format,
        Columns * CellWidth, Rows * CellHeight
    );

    _stagingBuffer = std::make_unique<GPU::Buffer>(
        "Thumbnails upload",
        _device,
        MaxUploads * CellSize,
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    _stagingBuffer->bind();

    _descriptorSet = ImGui_ImplVulkan_AddTexture(_image->imageView(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    for (int i = 0; i < ThreadCount; ++i) {
        _threads.emplace_back([this, i]() {
            if (i == 0) {
                _store.removeOldest();
            }

            readThumbnails();
        });
    }
}


ThumbnailCache::~ThumbnailCache()
{
    stop();

    ImGui_ImplVulkan_RemoveTexture(_descriptorSet);
}


void ThumbnailCache::stop()
{
    {
        std::scoped_lock lock(_mutex);
        _stop = true;
    }

    _condition.notify_all();

    for (std::thread& thread : _threads) {
        thread.join();
    }

    _threads.clear();
}


void ThumbnailCache::readThumbnails()
{
    std::unique_lock lock(_mutex);

    for (;;) {
        const auto isNeeded = [this]() { return _stop || !_requests.empty(); };

        if (!_rendererUsed) {
            _condition.wait(lock, isNeeded);
        }
        else if (!_condition.wait_for(lock, RendererDelay, isNeeded)) {
            // The other threads may still be rendering.
            if (_reading.empty()) {
                _rendererUsed = false;
                _renderer.release();
            }

            continue;
        }

        if (_stop) {
            return;
        }

        Result result;
        result.request = std::move(_requests.front());
        _requests.pop_front();
        _reading.insert(result.request.filepath.u8string());

        lock.unlock();

        try {
            result.image = readThumbnail(result.request);
        }
        catch (const std::exception&) {
            // The library shows the name of the file alone.
        }

        lock.lock();

        _results.push_back(std::move(result));
        _wakeUp();
    }
}


ThumbnailImage ThumbnailCache::readThumbnail(const Request& request)
{
    const std::filesystem::path& filepath = request.filepath;

    if (!request.settings) {
        if (std::optional<ThumbnailImage> stored = _store.load(filepath, request.modifyTime)) {
            return std::move(*stored);
        }
    }

    ThumbnailImage thumbnail;
    bool complete = true;

    const std::string text = request.settings ? std::string() : io::Image::load_settings(filepath);

    if (request.settings || !text.empty()) {
        try {
            {
                std::scoped_lock lock(_mutex);
                _rendererUsed = true;
            }

            thumbnail.pixels = _renderer.render(
                filepath, request.modifyTime,
                [&](uint32_t width, uint32_t height) {
                    const ImageSettings settings = request.settings ? *request.settings : documentSettings(text, width, height);
                    thumbnail.edited = settings != documentSettings({}, width, height);

                    return settings;
                },
                CellWidth, CellHeight,
                thumbnail.width, thumbnail.height
            );
        }
        catch (const std::exception& e) {
            // For example when the GPU is out of memory: the original image is
            // better than nothing.
            SDL_Log("Failed to render a thumbnail: %s", e.what());

            thumbnail.pixels.clear();
            thumbnail.edited = true;
            complete = false;
        }
    }

    if (thumbnail.pixels.empty()) {
        bool hasSettings;

        io::Image::load_thumbnail(
            filepath,
            CellWidth, CellHeight,
            thumbnail.pixels,
            thumbnail.width, thumbnail.height,
            hasSettings
        );
    }

    if (!request.settings && complete) {
        _store.save(filepath, request.modifyTime, thumbnail);
    }

    return thumbnail;
}


void ThumbnailCache::cmdUpdate(VkCommandBuffer commandBuffer)
{
    ++_frame;

    std::vector<Result> results;

    {
        std::scoped_lock lock(_mutex);

        const auto end = _results.begin() + std::min(_results.size(), MaxUploads);

        results.assign(std::make_move_iterator(_results.begin()), std::make_move_iterator(end));
        _results.erase(_results.begin(), end);

        for (const Result& result : results) {
            _reading.erase(result.request.filepath.u8string());
        }
    }

    std::vector<VkBufferImageCopy> copies;

    for (const Result& result : results) {
        const std::string key = result.request.filepath.u8string();

        if (result.image.pixels.empty()) {
            Failure& failure = _failures[key];

            failure.count = (failure.modifyTime == result.request.modifyTime) ? failure.count + 1 : 1;
            failure.modifyTime = result.request.modifyTime;
            failure.retryTime = SDL_GetTicks() + RetryDelay;
            continue;
        }

        _failures.erase(key);

        const ThumbnailImage& image = result.image;

        // A file read again keeps its cell.
        const auto it = _cellIndices.find(key);
        const int iCell = (it != _cellIndices.end()) ? it->second : findFreeCell();

        if (iCell < 0) {
            continue;
        }

        Cell& cell = _cells[iCell];

        _cellIndices.erase(cell.key);
        _cellIndices[key] = iCell;

        const uint32_t x = (iCell % Columns) * CellWidth;
        const uint32_t y = (iCell / Columns) * CellHeight;

        // Half a pixel inside, not to blend with the neighbour cells.
        const float imageWidth  = (float)_image->width();
        const float imageHeight = (float)_image->height();

        cell.key = key;
        cell.modifyTime = result.request.modifyTime;
        cell.settings = result.request.settings;
        cell.lastFrame = _frame;
        cell.thumbnail.uvMin = ImVec2(((float)x + 0.5f) / imageWidth, ((float)y + 0.5f) / imageHeight);
        cell.thumbnail.uvMax = ImVec2(((float)(x + image.width) - 0.5f) / imageWidth, ((float)(y + image.height) - 0.5f) / imageHeight);
        cell.thumbnail.aspectRatio = (float)image.width / (float)image.height;
        cell.thumbnail.edited = image.edited;

        const size_t offset = copies.size() * CellSize;
        std::memcpy(_stagingBuffer->mappedMemory() + offset, image.pixels.data(), image.pixels.size());

        copies.push_back({
            offset, 0, 0,                               // bufferOffset, bufferRowLength, bufferImageHeight
            { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },     // imageSubresource
            { (int32_t)x, (int32_t)y, 0 },              // imageOffset
            { image.width, image.height, 1 }          // imageExtent
        });
    }

    if (copies.empty()) {
        return;
    }

    _image->cmdBarrierTransition(
        commandBuffer,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
    );

    vkCmdCopyBufferToImage(
        commandBuffer,
        _stagingBuffer->buffer(),
        _image->image(),
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        (uint32_t)copies.size(), copies.data()
    );

    _image->cmdBarrierTransition(
        commandBuffer,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        VK_ACCESS_SHADER_READ_BIT,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
    );
}


const ThumbnailCache::Thumbnail* ThumbnailCache::get(const std::filesystem::path& filepath, SDL_Time modifyTime)
{
    const auto it = _cellIndices.find(filepath.u8string());
    Cell* cell = (it != _cellIndices.end()) ? &_cells[it->second] : nullptr;

    if (cell) {
        cell->lastFrame = _frame;
    }

    const std::shared_ptr<const ImageSettings> settings = (filepath == _unsavedPath) ? _unsavedSettings : nullptr;

    if (!cell || cell->modifyTime != modifyTime || cell->settings != settings) {
        _missing.push_back({ filepath, modifyTime, settings });
    }

    // The outdated thumbnail is shown in the meantime.
    return cell ? &cell->thumbnail : nullptr;
}


void ThumbnailCache::setUnsavedSettings(const std::filesystem::path& filepath, std::shared_ptr<const ImageSettings> settings)
{
    _unsavedPath = filepath;
    _unsavedSettings = std::move(settings);
}


void ThumbnailCache::settingsSaved(const std::filesystem::path& filepath, SDL_Time modifyTime)
{
    _renderer.settingsSaved(filepath, modifyTime);
}


bool ThumbnailCache::isUnreadable(const std::filesystem::path& filepath) const
{
    return _failures.count(filepath.u8string()) > 0;
}


void ThumbnailCache::requestMissing()
{
    // Without a free cell, the thumbnails would be read for nothing, over and
    // over.
    size_t freeCells = std::count_if(_cells.begin(), _cells.end(), [&](const Cell& cell) { return cell.lastFrame < _frame; });

    std::deque<Request> requests;

    {
        std::scoped_lock lock(_mutex);

        for (Request& request : _missing) {
            const std::string key = request.filepath.u8string();

            if (_reading.count(key) > 0) {
                freeCells -= std::min<size_t>(freeCells, 1);
                continue;
            }

            const auto failure = _failures.find(key);

            if (failure != _failures.end() && failure->second.modifyTime == request.modifyTime &&
                (failure->second.count >= MaxFailures || SDL_GetTicks() < failure->second.retryTime)) {
                continue;
            }

            if (_cellIndices.count(key) == 0) {
                if (freeCells == 0) {
                    continue;
                }

                --freeCells;
            }

            requests.push_back(std::move(request));
        }

        _requests.swap(requests);
    }

    _missing.clear();
    _condition.notify_all();
}


bool ThumbnailCache::isBusy()
{
    std::scoped_lock lock(_mutex);
    return !_requests.empty() || !_reading.empty();
}


int ThumbnailCache::findFreeCell() const
{
    const auto oldest = std::min_element(_cells.begin(), _cells.end(), [](const Cell& a, const Cell& b) {
        return a.lastFrame < b.lastFrame;
    });

    // The cells of the last frame are still on screen.
    return (oldest->lastFrame + 1 < _frame) ? (int)(oldest - _cells.begin()) : -1;
}
