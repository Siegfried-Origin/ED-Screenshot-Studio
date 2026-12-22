#include "GpuReadback.h"

#include <cstring>


std::unique_ptr<GpuReadback> GpuReadback::create(
    ID3D11Device* device,
    ID3D11DeviceContext* context,
    ID3D11Resource* source)
{
    D3D11_RESOURCE_DIMENSION dimension;
    source->GetType(&dimension);

    if (dimension != D3D11_RESOURCE_DIMENSION_TEXTURE2D) {
        return nullptr;
    }

    D3D11_TEXTURE2D_DESC desc;
    ((ID3D11Texture2D*)source)->GetDesc(&desc);

    const PixelFormat format = toPixelFormat(desc.Format);

    if (format == PixelFormat::Unknown || desc.SampleDesc.Count != 1) {
        return nullptr;
    }

    std::unique_ptr<GpuReadback> readback(new GpuReadback());

    readback->_format = format;
    readback->_desc = desc;
    readback->_desc.Format = toStagingFormat(desc.Format);
    readback->_desc.MipLevels = 1;
    readback->_desc.ArraySize = 1;
    readback->_desc.Usage = D3D11_USAGE_STAGING;
    readback->_desc.BindFlags = 0;
    readback->_desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    readback->_desc.MiscFlags = 0;

    if (FAILED(device->CreateTexture2D(&readback->_desc, nullptr, &readback->_staging))) {
        return nullptr;
    }

    // Only the first mip: the game's targets may have more
    context->CopySubresourceRegion(readback->_staging.Get(), 0, 0, 0, 0, source, 0, nullptr);

    return readback;
}


bool GpuReadback::read(ID3D11DeviceContext* context, RawImage& image, bool wait)
{
    D3D11_MAPPED_SUBRESOURCE mapped;

    const HRESULT hr = context->Map(
        _staging.Get(), 0, D3D11_MAP_READ,
        wait ? 0 : D3D11_MAP_FLAG_DO_NOT_WAIT,
        &mapped);

    if (FAILED(hr)) {
        // DXGI_ERROR_WAS_STILL_DRAWING: the copy is not finished yet
        return false;
    }

    const uint32_t rowSize = _desc.Width * PixelDecode::getBytesPerPixel(_format);

    image.width = _desc.Width;
    image.height = _desc.Height;
    image.format = _format;
    image.data.resize((size_t)rowSize * _desc.Height);

    // Rows are padded in the mapped memory, store them tightly packed.
    // The decoding is left to the writer thread to keep this short.
    for (uint32_t y = 0; y < _desc.Height; y++) {
        std::memcpy(
            &image.data[(size_t)y * rowSize],
            (const uint8_t*)mapped.pData + (size_t)y * mapped.RowPitch,
            rowSize);
    }

    context->Unmap(_staging.Get(), 0);

    return true;
}


PixelFormat GpuReadback::toPixelFormat(DXGI_FORMAT format)
{
    switch (format) {
        case DXGI_FORMAT_R11G11B10_FLOAT:
            return PixelFormat::R11G11B10Float;

        case DXGI_FORMAT_R32_TYPELESS:
        case DXGI_FORMAT_D32_FLOAT:
        case DXGI_FORMAT_R32_FLOAT:
            return PixelFormat::D32Float;

        case DXGI_FORMAT_R32G8X24_TYPELESS:
        case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:
            return PixelFormat::D32FloatS8X24;

        default:
            return PixelFormat::Unknown;
    }
}


DXGI_FORMAT GpuReadback::toStagingFormat(DXGI_FORMAT format)
{
    // Staging textures cannot use depth formats, use the typeless format of
    // the same family (copies are allowed within a family)
    switch (format) {
        case DXGI_FORMAT_D32_FLOAT:
        case DXGI_FORMAT_R32_FLOAT:
            return DXGI_FORMAT_R32_TYPELESS;

        case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:
            return DXGI_FORMAT_R32G8X24_TYPELESS;

        default:
            return format;
    }
}
