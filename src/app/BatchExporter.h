#pragma once

#include <app/ExportSettings.h>
#include <app/ImageSettings.h>

#include <io/Document.h>
#include <io/Metadata.h>

#include <renderer/ImageProcessingRenderer.h>

#include <vkutils/Device.h>
#include <vkutils/PipelineCache.h>

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>


// Exports many images in the background, with their own settings or with a
// preset. It has its own renderer: the user goes on editing in the meantime.
class BatchExporter
{
public:
    struct Item
    {
        std::filesystem::path source;

        // Name of the exported file (UTF-8), without its extension.
        std::string name;

        io::ImageMetadata metadata;
    };

    struct Job
    {
        std::vector<Item> items;

        // Created when it does not exist. The files it holds are never
        // replaced: a number is added to the name of the new ones.
        std::filesystem::path folder;

        // Adjustments of all the images, instead of their own ones. Their crop
        // is kept.
        std::optional<ImageSettings> preset;

        // The preset only changes the look, see ImageSettings::withLookOf().
        bool presetIsLook = false;

        ExportSettings settings;
    };

    // Result of a job
    struct Report
    {
        size_t exported = 0;
        bool cancelled = false;
        std::vector<std::string> errors;
    };

    // The commands are sent to the given queue, guarded by its mutex. wakeUp is
    // called, from another thread, when the progress changes.
    BatchExporter(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        uint32_t queueIndex,
        std::mutex& queueMutex,
        std::function<void()> wakeUp
    );

    // Stops the job after the current image.
    ~BatchExporter();

    BatchExporter(const BatchExporter&) = delete;
    BatchExporter& operator=(const BatchExporter&) = delete;

    // Does nothing while another job is running.
    void start(Job job);

    // Stops the job after the current image.
    void cancel() { _cancelled = true; }

    // The functions below must be called from the main thread, as start().

    bool isRunning() const { return _thread.joinable(); }

    size_t done() const { return _done; }
    size_t total() const { return _total; }

    // Report of the job which has just ended, once.
    std::optional<Report> takeReport();

private:
    // GPU objects of a job
    class Context;

    void run(const Job& job);

    void exportItem(Context& context, const Item& item, const Job& job);

    const GPU::Device& _device;
    const GPU::PipelineCache& _pipelineCache;
    uint32_t _queueIndex;
    std::mutex& _queueMutex;
    std::function<void()> _wakeUp;

    std::thread _thread;
    std::atomic<bool> _cancelled = false;
    std::atomic<bool> _ended = false;
    std::atomic<size_t> _done = 0;
    size_t _total = 0;

    // Written by the thread, read once it has ended.
    Report _report;
};
