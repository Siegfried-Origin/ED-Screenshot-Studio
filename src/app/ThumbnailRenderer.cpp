#include <app/RenderSettings.h>
#include <app/ThumbnailRenderer.h>

#include <io/Image.h>

#include <utility>


ThumbnailRenderer::ThumbnailRenderer(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    uint32_t queueIndex,
    std::mutex& queueMutex)
    : _device(device)
    , _pipelineCache(pipelineCache)
    , _queueIndex(queueIndex)
    , _queueMutex(queueMutex)
{
}


std::vector<uint8_t> ThumbnailRenderer::render(
    const std::filesystem::path& filepath,
    SDL_Time modifyTime,
    const Settings& settings,
    uint32_t maxWidth, uint32_t maxHeight,
    uint32_t& width, uint32_t& height)
{
    std::unique_lock lock(_mutex);

    if (!isOpen(filepath, modifyTime)) {
        // The other threads go on rendering in the meantime.
        lock.unlock();

        DocumentPixels pixels;
        uint32_t srcWidth, srcHeight;

        io::Image::load_reduced(filepath, ImageSize, pixels.rgb, pixels.z, pixels.width, pixels.height, srcWidth, srcHeight);

        lock.lock();

        // Left empty if something fails below.
        _filepath.clear();

        if (!_renderer) {
            _renderer = std::make_unique<OffscreenRenderer>(_device, _pipelineCache, _queueIndex, _queueMutex);
        }

        try {
            _renderer->open(std::move(pixels));
        }
        catch (const std::exception&) {
            // It may be left half set up.
            _renderer.reset();
            throw;
        }

        _filepath = filepath;
        _modifyTime = modifyTime;
        _width = srcWidth;
        _height = srcHeight;
    }

    const Document& document = _renderer->document();
    ImageSettings reduced = reducedSettings(settings(_width, _height), document.width(), document.height());

    // The difference is not visible at this size.
    reduced.depthOfFieldQuality = 0;

    applyDocumentSettings(_renderer->renderer(), document, reduced);

    try {
        const RenderedImage image = _renderer->render(false);
        lock.unlock();

        return cropAndReduce(image, reduced.crop.geometry, maxWidth, maxHeight, width, height);
    }
    catch (const std::exception&) {
        if (lock.owns_lock()) {
            _renderer.reset();
            _filepath.clear();
        }

        throw;
    }
}


void ThumbnailRenderer::settingsSaved(const std::filesystem::path& filepath, SDL_Time modifyTime)
{
    std::scoped_lock lock(_saveMutex);
    _save = { filepath, modifyTime };
}


void ThumbnailRenderer::release()
{
    std::scoped_lock lock(_mutex);

    _renderer.reset();
    _filepath.clear();
}


bool ThumbnailRenderer::isOpen(const std::filesystem::path& filepath, SDL_Time modifyTime)
{
    {
        std::scoped_lock lock(_saveMutex);

        if (!_save.filepath.empty() && _save.filepath == _filepath) {
            _modifyTime = _save.modifyTime;
        }

        _save = Save();
    }

    return !_filepath.empty() && _filepath == filepath && _modifyTime == modifyTime;
}
