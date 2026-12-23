#pragma once

#include "GpuReadback.h"
#include "ImageWriter.h"

#include <memory>
#include <vector>


// Follows the captures from the GPU copy to the image writer.
class CaptureManager
{
public:
    CaptureManager(ImageWriter& writer);

    // Queues the copy of the scene targets. 'depth' may be null.
    // 'quarterTurns' and 'metadata': see ImageJob. Does not wait for the GPU.
    bool capture(
        ID3D11Device* device,
        ID3D11DeviceContext* context,
        ID3D11Resource* color,
        ID3D11Resource* depth,
        const std::filesystem::path& path,
        ImageFormat format,
        int quarterTurns,
        const ImageMetadata& metadata);

    // Called once per frame: hands the captures whose copy is done to the writer
    void update(ID3D11DeviceContext* context);

    // Drops the captures in flight (device destroyed)
    void clear();

    size_t getPendingCount() const { return _pending.size(); }

private:
    struct PendingCapture
    {
        ImageJob job;
        std::unique_ptr<GpuReadback> color;
        std::unique_ptr<GpuReadback> depth;
        uint32_t frameCount = 0;
    };

    ImageWriter& _writer;
    std::vector<std::unique_ptr<PendingCapture>> _pending;
};
