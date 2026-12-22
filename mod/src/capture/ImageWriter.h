#pragma once

#include "io/PixelDecode.h"

#include <condition_variable>
#include <deque>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>


enum class ImageFormat
{
    Tiff,
    Exr
};


struct ImageJob
{
    std::filesystem::path path;
    ImageFormat format = ImageFormat::Tiff;
    RawImage color;
    RawImage depth; // Empty when the depth is not captured, or when it is part of 'color'
    bool withDepth = true;
    int quarterTurns = 0; // Counterclockwise rotation applied before writing (portrait)
    std::string camera;   // Text of a CameraMetadata, empty when the camera is unknown
};


// Decodes and writes the captured images on a background thread, one at a
// time, in the order they were captured.
class ImageWriter
{
public:
    ImageWriter() = default;
    ~ImageWriter();

    void start();

    // Writes the queued images, then stops the thread
    void stop();

    void push(ImageJob&& job);

    // Result of the last write, for the overlay
    std::string getLastResult() const;

private:
    void run();

    // Returns false on failure, 'result' describes the outcome
    // Releases the raw data of 'job' once decoded
    static bool write(ImageJob& job, std::string& result);

private:
    std::thread _thread;
    mutable std::mutex _mutex;
    std::condition_variable _condition;
    std::deque<ImageJob> _queue;
    bool _stop = false;
    std::string _lastResult;
};
