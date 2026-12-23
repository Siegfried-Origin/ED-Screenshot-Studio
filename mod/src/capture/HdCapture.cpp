#include "HdCapture.h"

#include "util/Log.h"

// Compiled shaders, generated at build time (see src/CMakeLists.txt)
#include "TileAccumulate.h"
#include "TileResolve.h"

#include <algorithm>
#include <cstring>
#include <new>

using Microsoft::WRL::ComPtr;


namespace
{
    // Slices of the accumulation buffer: R, G, B, weight, depth
    constexpr UINT ACCUMULATION_SLICES = 5;

    // Size of the bands read back, and how many are in flight
    constexpr size_t BAND_SIZE = 64 << 20;
    constexpr size_t STAGING_BAND_COUNT = 2;

    // After that many frames, the read back waits for the GPU
    constexpr uint32_t MAX_READBACK_FRAMES = 120;

    // Fade between tiles, as a fraction of the tile size (as in ED Screenshot v1)
    constexpr float FEATHER = 0.25f;


    struct AccumulateParams
    {
        int32_t tileOffset[2];
        uint32_t tileSize[2];
        uint32_t outputSize[2];
        float feather[2];
        uint32_t hasDepth;
        uint32_t padding[3];
    };

    struct ResolveParams
    {
        uint32_t outputSize[2];
        uint32_t bandStart;
        uint32_t bandHeight;
    };


    // Saves the compute shader bindings we change and restores them, so that
    // the game's state is left untouched
    class ComputeStateGuard
    {
    public:
        ComputeStateGuard(ID3D11DeviceContext* context)
            : _context(context)
        {
            _context->CSGetShader(&_shader, nullptr, nullptr);
            _context->CSGetConstantBuffers(0, 1, &_constantBuffer);
            _context->CSGetShaderResources(0, 2, _srvs[0].GetAddressOf());
            _context->CSGetUnorderedAccessViews(0, 1, &_uav);
        }

        ~ComputeStateGuard()
        {
            ID3D11ShaderResourceView* srvs[2] = { _srvs[0].Get(), _srvs[1].Get() };
            ID3D11UnorderedAccessView* uav = _uav.Get();
            const UINT keepCounter = (UINT)-1;

            _context->CSSetShader(_shader.Get(), nullptr, 0);
            _context->CSSetConstantBuffers(0, 1, _constantBuffer.GetAddressOf());
            _context->CSSetShaderResources(0, 2, srvs);
            _context->CSSetUnorderedAccessViews(0, 1, &uav, &keepCounter);
        }

    private:
        ID3D11DeviceContext* _context;
        ComPtr<ID3D11ComputeShader> _shader;
        ComPtr<ID3D11Buffer> _constantBuffer;
        ComPtr<ID3D11ShaderResourceView> _srvs[2];
        ComPtr<ID3D11UnorderedAccessView> _uav;
    };


    ComPtr<ID3D11Buffer> createConstantBuffer(ID3D11Device* device, UINT size)
    {
        D3D11_BUFFER_DESC desc = {};
        desc.ByteWidth = (size + 15) & ~15u;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;

        ComPtr<ID3D11Buffer> buffer;
        device->CreateBuffer(&desc, nullptr, &buffer);

        return buffer;
    }


    UINT groupCount(uint32_t size)
    {
        return (size + 7) / 8;
    }
}


bool HdCapture::init(ID3D11Device* device)
{
    if (FAILED(device->CreateComputeShader(g_tileAccumulate, sizeof(g_tileAccumulate), nullptr, &_accumulateShader)) ||
        FAILED(device->CreateComputeShader(g_tileResolve, sizeof(g_tileResolve), nullptr, &_resolveShader))) {
        Log::error("cannot create the HD capture shaders");
        return false;
    }

    _accumulateParams = createConstantBuffer(device, sizeof(AccumulateParams));
    _resolveParams = createConstantBuffer(device, sizeof(ResolveParams));

    return _accumulateParams && _resolveParams;
}


void HdCapture::release()
{
    abort();

    _accumulateShader.Reset();
    _resolveShader.Reset();
    _accumulateParams.Reset();
    _resolveParams.Reset();
}


bool HdCapture::begin(
    ID3D11Device* device,
    const std::filesystem::path& path,
    ImageFormat format,
    bool withDepth,
    uint32_t tileWidth, uint32_t tileHeight,
    uint32_t zoom,
    const ImageMetadata& metadata)
{
    abort();

    if (!_accumulateShader || !_resolveShader) {
        return false;
    }

    _tileWidth = tileWidth;
    _tileHeight = tileHeight;
    _zoom = zoom;
    _outputWidth = zoom * tileWidth;
    _outputHeight = zoom * tileHeight;
    _withDepth = withDepth;

    if (_outputWidth > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION || _outputHeight > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION) {
        Log::error("HD image too large for the GPU (" + std::to_string(_outputWidth) + "x" + std::to_string(_outputHeight) +
            "), lower the supersampling");
        return false;
    }

    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = _outputWidth;
    desc.Height = _outputHeight;
    desc.MipLevels = 1;
    desc.ArraySize = ACCUMULATION_SLICES;
    desc.Format = DXGI_FORMAT_R32_FLOAT;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_UNORDERED_ACCESS | D3D11_BIND_SHADER_RESOURCE;

    if (FAILED(device->CreateTexture2D(&desc, nullptr, &_accumulation)) ||
        FAILED(device->CreateUnorderedAccessView(_accumulation.Get(), nullptr, &_accumulationUav)) ||
        FAILED(device->CreateShaderResourceView(_accumulation.Get(), nullptr, &_accumulationSrv))) {
        Log::error("not enough GPU memory for the HD image (" + std::to_string(_outputWidth) + "x" + std::to_string(_outputHeight) + ")");
        abort();
        return false;
    }

    ComPtr<ID3D11DeviceContext> context;
    device->GetImmediateContext(&context);

    const float zero[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    context->ClearUnorderedAccessViewFloat(_accumulationUav.Get(), zero);

    _job = ImageJob();
    _job.path = path;
    _job.format = format;
    _job.metadata = metadata;

    _state = State::Accumulating;

    return true;
}


bool HdCapture::addTile(
    ID3D11Device* device,
    ID3D11DeviceContext* context,
    ID3D11Resource* color,
    ID3D11Resource* depth,
    int offsetX, int offsetY)
{
    if (_state != State::Accumulating || !_tiles.insert({ offsetX, offsetY }).second) {
        return false;
    }

    if (!_tileColor && !createTileTextures(device, color, depth)) {
        abort();
        return false;
    }

    // Work on copies: the game's targets may be bound to the pipeline
    context->CopySubresourceRegion(_tileColor.Get(), 0, 0, 0, 0, color, 0, nullptr);

    const bool hasDepth = _withDepth && _tileDepth && depth;

    if (hasDepth) {
        context->CopySubresourceRegion(_tileDepth.Get(), 0, 0, 0, 0, depth, 0, nullptr);
    }

    AccumulateParams params = {};
    params.tileOffset[0] = offsetX;
    params.tileOffset[1] = offsetY;
    params.tileSize[0] = _tileWidth;
    params.tileSize[1] = _tileHeight;
    params.outputSize[0] = _outputWidth;
    params.outputSize[1] = _outputHeight;
    params.feather[0] = FEATHER * _tileWidth;
    params.feather[1] = FEATHER * _tileHeight;
    params.hasDepth = hasDepth ? 1 : 0;

    context->UpdateSubresource(_accumulateParams.Get(), 0, nullptr, &params, 0, 0);

    ComputeStateGuard guard(context);

    ID3D11ShaderResourceView* srvs[2] = { _tileColorSrv.Get(), _tileDepthSrv.Get() };
    ID3D11UnorderedAccessView* uav = _accumulationUav.Get();

    context->CSSetShader(_accumulateShader.Get(), nullptr, 0);
    context->CSSetConstantBuffers(0, 1, _accumulateParams.GetAddressOf());
    context->CSSetShaderResources(0, 2, srvs);
    context->CSSetUnorderedAccessViews(0, 1, &uav, nullptr);
    context->Dispatch(groupCount(_tileWidth), groupCount(_tileHeight), 1);

    // Unbind before restoring, the UAV must not stay bound
    ID3D11UnorderedAccessView* nullUav = nullptr;
    ID3D11ShaderResourceView* nullSrvs[2] = { nullptr, nullptr };
    context->CSSetUnorderedAccessViews(0, 1, &nullUav, nullptr);
    context->CSSetShaderResources(0, 2, nullSrvs);

    return true;
}


void HdCapture::finish()
{
    if (_state != State::Accumulating) {
        return;
    }

    // No depth in the accumulation buffer if it could not be copied
    _job.withDepth = _withDepth && _tileDepth != nullptr;

    // The tile copies are not needed anymore
    _tileColor.Reset();
    _tileColorSrv.Reset();
    _tileDepth.Reset();
    _tileDepthSrv.Reset();

    try {
        _job.color.data.resize((size_t)_outputWidth * _outputHeight * PixelDecode::getBytesPerPixel(PixelFormat::Rgbz32Float));
    }
    catch (const std::bad_alloc&) {
        Log::error("not enough memory for the HD image, " + _job.path.u8string() + " not written");
        std::error_code ec;
        std::filesystem::remove(_job.path, ec);
        abort();
        return;
    }

    _job.color.width = _outputWidth;
    _job.color.height = _outputHeight;
    _job.color.format = PixelFormat::Rgbz32Float;

    _nextBandStart = 0;
    _readbackFrames = 0;
    _state = State::ReadingBack;
}


bool HdCapture::update(ID3D11Device* device, ID3D11DeviceContext* context, ImageJob& job)
{
    if (_state != State::ReadingBack) {
        return false;
    }

    if (!_band && !createReadbackTextures(device)) {
        Log::error("not enough GPU memory to read the HD image back, " + _job.path.u8string() + " not written");
        std::error_code ec;
        std::filesystem::remove(_job.path, ec);
        abort();
        return false;
    }

    const bool wait = ++_readbackFrames >= MAX_READBACK_FRAMES;
    bool busy = false;

    for (StagingBand& band : _stagingBands) {
        if (band.busy && readBand(context, band, wait)) {
            band.busy = false;
        }

        if (!band.busy && _nextBandStart < _outputHeight) {
            resolveBand(context, band);
        }

        busy |= band.busy;
    }

    if (busy) {
        return false;
    }

    job = std::move(_job);
    abort();

    return true;
}


void HdCapture::abort()
{
    _state = State::Idle;

    _accumulation.Reset();
    _accumulationUav.Reset();
    _accumulationSrv.Reset();
    _tileColor.Reset();
    _tileColorSrv.Reset();
    _tileDepth.Reset();
    _tileDepthSrv.Reset();
    _band.Reset();
    _bandUav.Reset();
    _stagingBands.clear();

    _job = ImageJob();
    _tiles.clear();
}


bool HdCapture::createTileTextures(ID3D11Device* device, ID3D11Resource* color, ID3D11Resource* depth)
{
    D3D11_TEXTURE2D_DESC desc;
    ((ID3D11Texture2D*)color)->GetDesc(&desc);

    if (desc.Format != DXGI_FORMAT_R11G11B10_FLOAT || desc.Width != _tileWidth || desc.Height != _tileHeight) {
        Log::error("unexpected scene color format for the HD capture");
        return false;
    }

    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.CPUAccessFlags = 0;
    desc.MiscFlags = 0;

    if (FAILED(device->CreateTexture2D(&desc, nullptr, &_tileColor)) ||
        FAILED(device->CreateShaderResourceView(_tileColor.Get(), nullptr, &_tileColorSrv))) {
        return false;
    }

    if (!_withDepth || !depth) {
        return true;
    }

    ((ID3D11Texture2D*)depth)->GetDesc(&desc);

    // Typeless copy of the depth, read as a float in the shader
    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = 1;

    switch (desc.Format) {
        case DXGI_FORMAT_R32G8X24_TYPELESS:
        case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:
            desc.Format = DXGI_FORMAT_R32G8X24_TYPELESS;
            srvDesc.Format = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
            break;

        case DXGI_FORMAT_R32_TYPELESS:
        case DXGI_FORMAT_D32_FLOAT:
            desc.Format = DXGI_FORMAT_R32_TYPELESS;
            srvDesc.Format = DXGI_FORMAT_R32_FLOAT;
            break;

        default:
            Log::warning("unsupported depth format, the HD screenshot is saved without depth");
            return true;
    }

    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.CPUAccessFlags = 0;
    desc.MiscFlags = 0;

    if (FAILED(device->CreateTexture2D(&desc, nullptr, &_tileDepth)) ||
        FAILED(device->CreateShaderResourceView(_tileDepth.Get(), &srvDesc, &_tileDepthSrv))) {
        Log::warning("cannot copy the scene depth, the HD screenshot is saved without depth");
        _tileDepth.Reset();
        _tileDepthSrv.Reset();
    }

    return true;
}


bool HdCapture::createReadbackTextures(ID3D11Device* device)
{
    const size_t rowSize = (size_t)_outputWidth * PixelDecode::getBytesPerPixel(PixelFormat::Rgbz32Float);
    _bandHeight = (uint32_t)std::clamp<size_t>(BAND_SIZE / rowSize, 8, _outputHeight);

    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = _outputWidth;
    desc.Height = _bandHeight;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_UNORDERED_ACCESS;

    if (FAILED(device->CreateTexture2D(&desc, nullptr, &_band)) ||
        FAILED(device->CreateUnorderedAccessView(_band.Get(), nullptr, &_bandUav))) {
        return false;
    }

    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

    _stagingBands.resize(STAGING_BAND_COUNT);

    for (StagingBand& band : _stagingBands) {
        if (FAILED(device->CreateTexture2D(&desc, nullptr, &band.texture))) {
            return false;
        }
    }

    return true;
}


void HdCapture::resolveBand(ID3D11DeviceContext* context, StagingBand& band)
{
    band.start = _nextBandStart;
    band.rows = std::min(_bandHeight, _outputHeight - band.start);
    band.busy = true;
    _nextBandStart += band.rows;

    const ResolveParams params = { { _outputWidth, _outputHeight }, band.start, band.rows };
    context->UpdateSubresource(_resolveParams.Get(), 0, nullptr, &params, 0, 0);

    {
        ComputeStateGuard guard(context);

        ID3D11ShaderResourceView* srv = _accumulationSrv.Get();
        ID3D11UnorderedAccessView* uav = _bandUav.Get();

        context->CSSetShader(_resolveShader.Get(), nullptr, 0);
        context->CSSetConstantBuffers(0, 1, _resolveParams.GetAddressOf());
        context->CSSetShaderResources(0, 1, &srv);
        context->CSSetUnorderedAccessViews(0, 1, &uav, nullptr);
        context->Dispatch(groupCount(_outputWidth), groupCount(band.rows), 1);

        ID3D11UnorderedAccessView* nullUav = nullptr;
        ID3D11ShaderResourceView* nullSrv = nullptr;
        context->CSSetUnorderedAccessViews(0, 1, &nullUav, nullptr);
        context->CSSetShaderResources(0, 1, &nullSrv);
    }

    // The band texture is reused by the next band: copy the rows now
    const D3D11_BOX box = { 0, 0, 0, _outputWidth, band.rows, 1 };
    context->CopySubresourceRegion(band.texture.Get(), 0, 0, 0, 0, _band.Get(), 0, &box);
}


bool HdCapture::readBand(ID3D11DeviceContext* context, StagingBand& band, bool wait)
{
    D3D11_MAPPED_SUBRESOURCE mapped;

    if (FAILED(context->Map(band.texture.Get(), 0, D3D11_MAP_READ, wait ? 0 : D3D11_MAP_FLAG_DO_NOT_WAIT, &mapped))) {
        return false;
    }

    const size_t rowSize = (size_t)_outputWidth * PixelDecode::getBytesPerPixel(PixelFormat::Rgbz32Float);

    for (uint32_t y = 0; y < band.rows; y++) {
        std::memcpy(
            &_job.color.data[(band.start + y) * rowSize],
            (const uint8_t*)mapped.pData + (size_t)y * mapped.RowPitch,
            rowSize);
    }

    context->Unmap(band.texture.Get(), 0);

    return true;
}
