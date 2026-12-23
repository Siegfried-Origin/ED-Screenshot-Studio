#pragma once

#include "ImageWriter.h"

#include <d3d11.h>
#include <wrl/client.h>

#include <filesystem>
#include <set>
#include <utility>
#include <vector>


// High resolution screenshot (Alt+F10): the game renders the image as
// overlapping tiles, one per frame. Each tile is blended on the GPU into an
// accumulation buffer at the final resolution. When the game is done, the
// result is normalized and read back band by band over a few frames, so the
// CPU never holds more than the final image.
class HdCapture
{
public:
    enum class State
    {
        Idle,
        Accumulating,
        ReadingBack
    };

    bool init(ID3D11Device* device);
    void release();

    // Allocates the accumulation buffer for an image of 'zoom' times the tile size.
    // 'metadata': see ImageJob, for the whole image.
    bool begin(
        ID3D11Device* device,
        const std::filesystem::path& path,
        ImageFormat format,
        bool withDepth,
        uint32_t tileWidth, uint32_t tileHeight,
        uint32_t zoom,
        const ImageMetadata& metadata);

    // Blends a tile at 'offsetX, offsetY' (pixels, may be negative) in the output image.
    // Returns false if the tile was already added.
    bool addTile(
        ID3D11Device* device,
        ID3D11DeviceContext* context,
        ID3D11Resource* color,
        ID3D11Resource* depth,
        int offsetX, int offsetY);

    // All tiles added: starts the read back
    void finish();

    // Called once per frame while reading back. Returns true when the image
    // is complete, 'job' is then ready for the writer.
    bool update(ID3D11Device* device, ID3D11DeviceContext* context, ImageJob& job);

    void abort();

    State getState() const { return _state; }
    uint32_t getZoom() const { return _zoom; }
    size_t getTileCount() const { return _tiles.size(); }
    uint32_t getOutputWidth() const { return _outputWidth; }
    uint32_t getOutputHeight() const { return _outputHeight; }

private:
    struct StagingBand
    {
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        uint32_t start = 0;
        uint32_t rows = 0;
        bool busy = false;
    };

    bool createTileTextures(ID3D11Device* device, ID3D11Resource* color, ID3D11Resource* depth);
    bool createReadbackTextures(ID3D11Device* device);
    void resolveBand(ID3D11DeviceContext* context, StagingBand& band);
    bool readBand(ID3D11DeviceContext* context, StagingBand& band, bool wait);

private:
    State _state = State::Idle;

    // Shaders and their parameters
    Microsoft::WRL::ComPtr<ID3D11ComputeShader> _accumulateShader;
    Microsoft::WRL::ComPtr<ID3D11ComputeShader> _resolveShader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> _accumulateParams;
    Microsoft::WRL::ComPtr<ID3D11Buffer> _resolveParams;

    // Accumulation buffer, see TileAccumulate.hlsl
    Microsoft::WRL::ComPtr<ID3D11Texture2D> _accumulation;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> _accumulationUav;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> _accumulationSrv;

    // Copies of the game's targets for the current tile
    Microsoft::WRL::ComPtr<ID3D11Texture2D> _tileColor;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> _tileColorSrv;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> _tileDepth;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> _tileDepthSrv;

    // Read back
    Microsoft::WRL::ComPtr<ID3D11Texture2D> _band;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> _bandUav;
    std::vector<StagingBand> _stagingBands;
    uint32_t _bandHeight = 0;
    uint32_t _nextBandStart = 0;
    uint32_t _readbackFrames = 0;

    ImageJob _job;
    bool _withDepth = true;
    uint32_t _tileWidth = 0;
    uint32_t _tileHeight = 0;
    uint32_t _zoom = 0;
    uint32_t _outputWidth = 0;
    uint32_t _outputHeight = 0;
    std::set<std::pair<int, int>> _tiles;
};
