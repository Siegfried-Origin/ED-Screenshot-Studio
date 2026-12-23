#include "CaptureManager.h"

#include "util/Log.h"


namespace
{
    // A copy normally completes within 1 to 3 frames. If it is still not
    // available after that many frames, wait for it.
    constexpr uint32_t MAX_WAIT_FRAMES = 30;
}


CaptureManager::CaptureManager(ImageWriter& writer)
    : _writer(writer)
{
}


bool CaptureManager::capture(
    ID3D11Device* device,
    ID3D11DeviceContext* context,
    ID3D11Resource* color,
    ID3D11Resource* depth,
    const std::filesystem::path& path,
    ImageFormat format,
    int quarterTurns,
    const ImageMetadata& metadata)
{
    auto pending = std::make_unique<PendingCapture>();

    pending->job.path = path;
    pending->job.format = format;
    pending->job.quarterTurns = quarterTurns;
    pending->job.metadata = metadata;
    pending->color = GpuReadback::create(device, context, color);

    if (!pending->color) {
        Log::error("cannot copy the scene color");
        return false;
    }

    if (depth) {
        pending->depth = GpuReadback::create(device, context, depth);

        if (!pending->depth) {
            Log::warning("cannot copy the scene depth, the screenshot is saved without depth");
        }
    }

    _pending.push_back(std::move(pending));

    return true;
}


void CaptureManager::update(ID3D11DeviceContext* context)
{
    for (auto it = _pending.begin(); it != _pending.end();) {
        PendingCapture& pending = **it;

        const bool wait = ++pending.frameCount >= MAX_WAIT_FRAMES;

        if (pending.color && pending.color->read(context, pending.job.color, wait)) {
            pending.color.reset();
        }

        if (pending.depth && pending.depth->read(context, pending.job.depth, wait)) {
            pending.depth.reset();
        }

        // Even a blocking read failed (device lost?)
        if (wait && pending.depth) {
            Log::warning("cannot read the scene depth back from the GPU, the screenshot is saved without depth");
            pending.depth.reset();
            pending.job.depth = RawImage();
        }

        if (!pending.color && !pending.depth) {
            _writer.push(std::move(pending.job));
            it = _pending.erase(it);
        }
        else if (wait) {
            Log::error("cannot read the capture back from the GPU, " + pending.job.path.u8string() + " not written");
            std::error_code ec;
            std::filesystem::remove(pending.job.path, ec);
            it = _pending.erase(it);
        }
        else {
            ++it;
        }
    }
}


void CaptureManager::clear()
{
    _pending.clear();
}
