#pragma once

#include <app/ExportSettings.h>

#include <io/Document.h>

#include <renderer/ImageProcessingRenderer.h>

#include <vkutils/Device.h>
#include <vkutils/Image.h>
#include <vkutils/PipelineCache.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>


// Renders images out of the viewer, from another thread, with its own renderer,
// commands and images: the user goes on editing in the meantime.
class OffscreenRenderer
{
public:
    // The commands are sent to the given queue, guarded by its mutex.
    OffscreenRenderer(
        const GPU::Device& device,
        const GPU::PipelineCache& pipelineCache,
        uint32_t queueIndex,
        std::mutex& queueMutex
    );

    ~OffscreenRenderer();

    OffscreenRenderer(const OffscreenRenderer&) = delete;
    OffscreenRenderer& operator=(const OffscreenRenderer&) = delete;

    // Settings of the next rendering, see applyDocumentSettings().
    ImageProcessingRenderer& renderer() { return _renderer; }

    // Replaces the document. The previous one is released first: two large
    // images may not fit in the memory of the GPU.
    Document& open(const std::filesystem::path& filepath);
    Document& open(DocumentPixels pixels);

    // Document to render, once opened.
    const Document& document() const { return *_document; }

    // Renders the document and copies the result to the CPU.
    RenderedImage render(bool hdr);

private:
    void close();
    Document& setDocument(std::unique_ptr<Document> document);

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
