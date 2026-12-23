#include <app/BatchExporter.h>
#include <app/RenderSettings.h>
#include <app/Translation.h>

#include <io/FileName.h>
#include <io/Image.h>

#include <utility>


BatchExporter::BatchExporter(
    const GPU::Device& device,
    const GPU::PipelineCache& pipelineCache,
    uint32_t queueIndex,
    std::mutex& queueMutex,
    std::function<void()> wakeUp)
    : _device(device)
    , _pipelineCache(pipelineCache)
    , _queueIndex(queueIndex)
    , _queueMutex(queueMutex)
    , _wakeUp(std::move(wakeUp))
{
}


BatchExporter::~BatchExporter()
{
    cancel();

    if (_thread.joinable()) {
        _thread.join();
    }
}


void BatchExporter::start(Job job)
{
    if (isRunning()) {
        return;
    }

    _report = Report();
    _cancelled = false;
    _ended = false;
    _done = 0;
    _total = job.items.size();

    _thread = std::thread([this, job = std::move(job)]() {
        try {
            run(job);
        }
        catch (const std::exception& e) {
            _report.errors.push_back(trPrefix(e.what()));
        }

        _ended = true;
        _wakeUp();
    });
}


std::optional<BatchExporter::Report> BatchExporter::takeReport()
{
    if (!_thread.joinable() || !_ended) {
        return std::nullopt;
    }

    _thread.join();

    return std::move(_report);
}


void BatchExporter::run(const Job& job)
{
    std::filesystem::create_directories(job.folder);

    std::unique_ptr<OffscreenRenderer> renderer;

    for (const Item& item : job.items) {
        if (_cancelled) {
            _report.cancelled = true;
            break;
        }

        try {
            if (!renderer) {
                renderer = std::make_unique<OffscreenRenderer>(_device, _pipelineCache, _queueIndex, _queueMutex);
            }

            exportItem(*renderer, item, job);
            ++_report.exported;
        }
        catch (const std::exception& e) {
            _report.errors.push_back(item.source.filename().u8string() + ": " + trPrefix(e.what()));

            // The renderer may be left half set up, e.g. when the GPU is out of
            // memory: the next image starts with a new one.
            renderer.reset();
        }

        ++_done;
        _wakeUp();
    }
}


void BatchExporter::exportItem(OffscreenRenderer& renderer, const Item& item, const Job& job)
{
    const Document& document = renderer.open(item.source);

    ImageSettings settings = documentSettings(io::Image::load_settings(item.source), document.width(), document.height());

    if (job.preset) {
        settings = job.presetIsLook ? settings.withLookOf(*job.preset) : settings.withAdjustmentsOf(*job.preset);
    }

    applyDocumentSettings(renderer.renderer(), document, settings);

    const std::filesystem::path filepath = io::uniquePath(job.folder, item.name, job.settings.extension());

    writeExport(filepath, renderer.render(job.settings.hdr()), settings.crop.geometry, job.settings, item.metadata);
}
