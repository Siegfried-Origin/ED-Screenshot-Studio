#include "ImageWriter.h"

#include "io/ExrWriter.h"
#include "io/ImageRotate.h"
#include "io/TiffWriter.h"
#include "util/Log.h"

#include <chrono>


ImageWriter::~ImageWriter()
{
    stop();
}


void ImageWriter::start()
{
    if (_thread.joinable()) {
        return;
    }

    _stop = false;
    _thread = std::thread(&ImageWriter::run, this);
}


void ImageWriter::stop()
{
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _stop = true;
    }

    _condition.notify_one();

    if (_thread.joinable()) {
        _thread.join();
    }
}


void ImageWriter::push(ImageJob&& job)
{
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _queue.push_back(std::move(job));
    }

    _condition.notify_one();
}


void ImageWriter::run()
{
    while (true) {
        ImageJob job;

        {
            std::unique_lock<std::mutex> lock(_mutex);
            _condition.wait(lock, [this]() { return _stop || !_queue.empty(); });

            // Finish the queued images before stopping
            if (_queue.empty()) {
                return;
            }

            job = std::move(_queue.front());
            _queue.pop_front();
        }

        std::string result;
        write(job, result);

        std::lock_guard<std::mutex> lock(_mutex);
        _lastResult = std::move(result);
    }
}


std::string ImageWriter::getLastResult() const
{
    std::lock_guard<std::mutex> lock(_mutex);
    return _lastResult;
}


bool ImageWriter::write(ImageJob& job, std::string& result)
{
    const auto start = std::chrono::steady_clock::now();

    std::vector<float> rgb;
    std::vector<float> depth;
    std::error_code ec;

    if (!PixelDecode::decodeColor(job.color, rgb)) {
        result = "unsupported color format, " + job.path.u8string() + " not written";
        Log::error(result);
        std::filesystem::remove(job.path, ec);
        return false;
    }

    // The depth comes with the color in the HD captures
    const RawImage& depthImage = job.depth.empty() ? job.color : job.depth;

    if (job.withDepth && PixelDecode::hasDepth(depthImage.format) && !PixelDecode::decodeDepth(depthImage, depth)) {
        Log::warning("cannot decode the depth, depth not written");
    }

    // Depth and color come from targets of the same size, but better safe than sorry
    if (!depth.empty() && (depthImage.width != job.color.width || depthImage.height != job.color.height)) {
        Log::warning("depth and color sizes differ, depth not written");
        depth.clear();
    }

    uint32_t width = job.color.width;
    uint32_t height = job.color.height;

    // The decoded images replace the raw ones: HD images take gigabytes
    job.color = RawImage();
    job.depth = RawImage();

    if (job.quarterTurns % 4 != 0) {
        uint32_t depthWidth = width;
        uint32_t depthHeight = height;

        ImageRotate::rotate(rgb, width, height, 3, job.quarterTurns);
        ImageRotate::rotate(depth, depthWidth, depthHeight, 1, job.quarterTurns);
    }

    // Write to a temporary file first: no partial file if the game closes meanwhile
    std::filesystem::path tmpPath = job.path;
    tmpPath += ".tmp";

    bool success = false;
    std::string error;

    switch (job.format) {
        case ImageFormat::Exr:
            success = ExrWriter::write(tmpPath, width, height, rgb, depth, job.metadata, error);
            break;

        case ImageFormat::Tiff: {
            std::vector<TiffWriter::Page> pages;
            pages.push_back({ width, height, 3, rgb.data(), "", job.metadata });

            if (!depth.empty()) {
                pages.push_back({ width, height, 1, depth.data(), "ZBuffer", {} });
            }

            success = TiffWriter::write(tmpPath, pages);
            break;
        }
    }

    // Replaces the empty file that reserved the name
    if (success) {
        std::filesystem::rename(tmpPath, job.path, ec);
        success = !ec;
        error = ec.message();
    }

    if (!success) {
        result = "cannot write " + job.path.u8string() + ": " + error;
        Log::error(result);
        std::filesystem::remove(tmpPath, ec);
        std::filesystem::remove(job.path, ec);
        return false;
    }

    const auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
    result = "saved " + job.path.u8string() + " in " + std::to_string(duration.count()) + " ms";
    Log::info(result);

    return true;
}
