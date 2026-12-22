#include <app/BatchExporter.h>
#include <app/RenderSettings.h>

#include <io/FileName.h>
#include <io/Image.h>

#include <vkutils/Buffer.h>
#include <vkutils/Image.h>
#include <vkutils/util.h>

#include <cstring>
#include <utility>


// Renderer of a job, with the commands and the images it needs.
class BatchExporter::Context
{
public:
    Context(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        uint32_t queueIndex,
        std::mutex& queueMutex)
        : _device(device)
        , _queue(device.queue(queueIndex))
        , _queueMutex(queueMutex)
        , _renderer(device, pipelineCache, VK_FORMAT_R32G32B32A32_SFLOAT)
    {
        const VkCommandPoolCreateInfo commandPoolCreateInfo = {
            VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr,
            VK_COMMAND_POOL_CREATE_TRANSIENT_BIT | VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
            device.queueFamilyIdx(queueIndex)
        };

        VK_THROW_IF_FAILED(vkCreateCommandPool(device.device(), &commandPoolCreateInfo, nullptr, &_commandPool));

        const VkCommandBufferAllocateInfo commandBufferAllocateInfo = {
            VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr,
            _commandPool,
            VK_COMMAND_BUFFER_LEVEL_PRIMARY,
            1
        };

        const VkFenceCreateInfo fenceCreateInfo = {
            VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr,               // sType, pNext
            VK_FENCE_CREATE_SIGNALED_BIT                                // flags
        };

        if (vkAllocateCommandBuffers(device.device(), &commandBufferAllocateInfo, &_commandBuffer) != VK_SUCCESS ||
            vkCreateFence(device.device(), &fenceCreateInfo, nullptr, &_fence) != VK_SUCCESS) {
            vkDestroyCommandPool(device.device(), _commandPool, nullptr);
            throw std::runtime_error("Failed to create the commands of the export");
        }
    }

    ~Context()
    {
        // Everything which submits commands waits for their end.
        vkDestroyFence(_device.device(), _fence, nullptr);
        vkDestroyCommandPool(_device.device(), _commandPool, nullptr);
    }

    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    ImageProcessingRenderer& renderer() { return _renderer; }

    Document& open(const std::filesystem::path& filepath)
    {
        // The previous document first: two large images may not fit in the
        // memory of the GPU.
        _targetHDR.reset();
        _targetLDR.reset();
        _document.reset();

        _document = std::make_unique<Document>(_device, _commandBuffer, _fence, _queue, _queueMutex, filepath);
        _renderer.setDocument(*_document);

        const VkImageUsageFlags usage =
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

        _targetHDR = std::make_unique<GPU::Image>(
            _device, usage, VK_FORMAT_R32G32B32A32_SFLOAT, _document->width(), _document->height()
        );

        _targetLDR = std::make_unique<GPU::Image>(
            _device, usage, LDR_FORMAT, _document->width(), _document->height()
        );

        return *_document;
    }

    // Renders the document and copies the result to the CPU.
    RenderedImage render(bool hdr)
    {
        RenderedImage image;
        image.width  = _document->width();
        image.height = _document->height();

        const size_t values = (size_t)image.width * image.height * 4;
        void* pixels = nullptr;
        size_t size = 0;

        if (hdr) {
            image.hdr.resize(values);
            image.z = _document->zbuffer();
            pixels = image.hdr.data();
            size = values * sizeof(float);
        }
        else {
            image.ldr.resize(values);
            pixels = image.ldr.data();
            size = values * sizeof(uint16_t);
        }

        GPU::Buffer transferBuffer(
            _device,
            size,
            VK_BUFFER_USAGE_TRANSFER_DST_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
        );

        const VkCommandBufferBeginInfo beginInfo = {
            VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
            VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, nullptr
        };

        VK_THROW_IF_FAILED(vkBeginCommandBuffer(_commandBuffer, &beginInfo));

        _renderer.cmdRender(_commandBuffer, *_targetHDR, *_targetLDR);

        GPU::Image& target = hdr ? *_targetHDR : *_targetLDR;

        target.cmdBarrierTransition(
            _commandBuffer,
            VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_ACCESS_TRANSFER_READ_BIT,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL
        );

        const VkBufferImageCopy copyRegion = {
            0, 0, 0,                                    // bufferOffset, bufferRowLength, bufferImageHeight
            { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },     // imageSubresource
            { 0, 0, 0 },                                // imageOffset
            { image.width, image.height, 1 }            // imageExtent
        };

        vkCmdCopyImageToBuffer(
            _commandBuffer,
            target.image(),
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            transferBuffer.buffer(),
            1, &copyRegion
        );

        VK_THROW_IF_FAILED(vkEndCommandBuffer(_commandBuffer));

        const VkSubmitInfo submitInfo = {
            VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr,
            0, nullptr, nullptr,                        // waitSemaphoreCount, pWaitSemaphores, pWaitDstStageMask
            1, &_commandBuffer,                         // commandBufferCount, pCommandBuffers
            0, nullptr                                  // signalSemaphoreCount, pSignalSemaphores
        };

        // Reset last: the fence must stay signaled when something fails above.
        VK_THROW_IF_FAILED(vkResetFences(_device.device(), 1, &_fence));

        {
            std::scoped_lock lock(_queueMutex);
            VK_THROW_IF_FAILED(vkQueueSubmit(_queue, 1, &submitInfo, _fence));
        }

        // The queue is free for the viewer in the meantime.
        VK_THROW_IF_FAILED(vkWaitForFences(_device.device(), 1, &_fence, VK_TRUE, UINT64_MAX));

        transferBuffer.bind();
        std::memcpy(pixels, transferBuffer.mappedMemory(), size);

        return image;
    }

private:
    const GPU::Device& _device;
    VkQueue _queue;
    std::mutex& _queueMutex;

    VkCommandPool _commandPool = VK_NULL_HANDLE;
    VkCommandBuffer _commandBuffer = VK_NULL_HANDLE;
    VkFence _fence = VK_NULL_HANDLE;

    std::unique_ptr<Document> _document;
    std::unique_ptr<GPU::Image> _targetHDR;
    std::unique_ptr<GPU::Image> _targetLDR;

    ImageProcessingRenderer _renderer;
};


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
            _report.errors.push_back(e.what());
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

    std::unique_ptr<Context> context;

    for (const Item& item : job.items) {
        if (_cancelled) {
            _report.cancelled = true;
            break;
        }

        try {
            if (!context) {
                context = std::make_unique<Context>(_device, _pipelineCache, _queueIndex, _queueMutex);
            }

            exportItem(*context, item, job);
            ++_report.exported;
        }
        catch (const std::exception& e) {
            _report.errors.push_back(item.source.filename().u8string() + ": " + e.what());

            // The renderer may be left half set up, e.g. when the GPU is out of
            // memory: the next image starts with a new one.
            context.reset();
        }

        ++_done;
        _wakeUp();
    }
}


void BatchExporter::exportItem(Context& context, const Item& item, const Job& job)
{
    Document& document = context.open(item.source);

    const float width  = (float)document.width();
    const float height = (float)document.height();

    // Same settings as when the image is opened in the viewer, which checks
    // the crop.
    ImageViewer viewer;
    viewer.reset(width, height);

    ImageSettings settings;
    settings.focusPoint = ImVec2(0.5f * width, 0.5f * height);
    settings.crop = viewer.cropState();

    parseSettings(io::Image::load_settings(item.source), settings);

    if (job.preset) {
        settings = settings.withAdjustmentsOf(*job.preset);
    }

    viewer.setCropState(settings.crop);

    const ImageViewer::CropGeometry crop = viewer.cropGeometry();

    ImageProcessingRenderer& renderer = context.renderer();

    applyAdjustments(renderer, settings);
    applyVignetteFrame(renderer, crop);
    renderer.setLocalMasks(settings.masks);
    renderer.setFocusDepth(document.focusDepthAt(settings.focusPoint.x, settings.focusPoint.y));

    const std::filesystem::path filepath = io::uniquePath(job.folder, item.name, job.settings.extension());

    try {
        writeExport(filepath, context.render(job.settings.hdr()), crop, job.settings, item.metadata);
    }
    catch (const std::exception&) {
        // Not a truncated file
        std::error_code error;
        std::filesystem::remove(filepath, error);
        throw;
    }
}
