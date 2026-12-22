#pragma once

#include "io/PixelDecode.h"

#include <d3d11.h>
#include <wrl/client.h>

#include <memory>


// Copy of a GPU texture into a CPU readable (staging) texture.
//
// The copy is queued on the GPU and read back later, once the GPU is done
// with it: reading right after the copy would make the CPU wait for the GPU
// to finish the whole frame, which freezes the game.
class GpuReadback
{
public:
    // Queues the copy of the first mip of 'source', a 2D texture.
    // Returns nullptr if the format is not supported or on failure.
    static std::unique_ptr<GpuReadback> create(
        ID3D11Device* device,
        ID3D11DeviceContext* context,
        ID3D11Resource* source);

    // Reads the copy into 'image'. Without 'wait', returns false immediately
    // when the GPU has not finished the copy yet.
    // Must be called on the thread that uses the immediate context.
    bool read(ID3D11DeviceContext* context, RawImage& image, bool wait);

    uint32_t getWidth() const { return _desc.Width; }
    uint32_t getHeight() const { return _desc.Height; }

private:
    GpuReadback() = default;

    static PixelFormat toPixelFormat(DXGI_FORMAT format);
    static DXGI_FORMAT toStagingFormat(DXGI_FORMAT format);

private:
    Microsoft::WRL::ComPtr<ID3D11Texture2D> _staging;
    D3D11_TEXTURE2D_DESC _desc = {};
    PixelFormat _format = PixelFormat::Unknown;
};
