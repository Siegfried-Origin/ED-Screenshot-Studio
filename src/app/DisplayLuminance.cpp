#include <app/DisplayLuminance.h>

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <cwchar>
#include <vector>

using Microsoft::WRL::ComPtr;


// SDL has these values too, but does not update them when the window moves to
// another display, nor when the brightness of the SDR content is changed in
// the Windows settings.
namespace {

// Description of the output showing the monitor.
bool findOutput(HMONITOR monitor, DXGI_OUTPUT_DESC1& desc)
{
    // The state of the outputs is the one at the creation of the factory.
    ComPtr<IDXGIFactory1> factory;

    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        return false;
    }

    ComPtr<IDXGIAdapter1> adapter;

    for (UINT iAdapter = 0; SUCCEEDED(factory->EnumAdapters1(iAdapter, adapter.ReleaseAndGetAddressOf())); ++iAdapter) {
        ComPtr<IDXGIOutput> output;

        for (UINT iOutput = 0; SUCCEEDED(adapter->EnumOutputs(iOutput, output.ReleaseAndGetAddressOf())); ++iOutput) {
            ComPtr<IDXGIOutput6> output6;

            if (SUCCEEDED(output.As(&output6)) &&
                SUCCEEDED(output6->GetDesc1(&desc)) &&
                desc.Monitor == monitor) {
                return true;
            }
        }
    }

    return false;
}


// Luminance of the SDR white on a display in HDR mode, given its GDI name.
// Returns 0 when it is unknown.
float findSdrWhite(const wchar_t* deviceName)
{
    UINT32 nPaths = 0;
    UINT32 nModes = 0;

    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &nPaths, &nModes) != ERROR_SUCCESS) {
        return 0.0f;
    }

    std::vector<DISPLAYCONFIG_PATH_INFO> paths(nPaths);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(nModes);

    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &nPaths, paths.data(), &nModes, modes.data(), nullptr) != ERROR_SUCCESS) {
        return 0.0f;
    }

    paths.resize(nPaths);

    for (const DISPLAYCONFIG_PATH_INFO& path : paths) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME source = {};
        source.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
        source.header.size = sizeof(source);
        source.header.adapterId = path.sourceInfo.adapterId;
        source.header.id = path.sourceInfo.id;

        if (DisplayConfigGetDeviceInfo(&source.header) != ERROR_SUCCESS ||
            std::wcscmp(source.viewGdiDeviceName, deviceName) != 0) {
            continue;
        }

        DISPLAYCONFIG_SDR_WHITE_LEVEL white = {};
        white.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SDR_WHITE_LEVEL;
        white.header.size = sizeof(white);
        white.header.adapterId = path.targetInfo.adapterId;
        white.header.id = path.targetInfo.id;

        if (DisplayConfigGetDeviceInfo(&white.header) == ERROR_SUCCESS) {
            // 1000 stands for 80 nits
            return (float)white.SDRWhiteLevel * 80.0f / 1000.0f;
        }
    }

    return 0.0f;
}

} // namespace


DisplayLuminance queryDisplayLuminance(SDL_Window* window)
{
    DisplayLuminance luminance;

    HWND hwnd = (HWND)SDL_GetPointerProperty(
        SDL_GetWindowProperties(window),
        SDL_PROP_WINDOW_WIN32_HWND_POINTER,
        nullptr
    );

    DXGI_OUTPUT_DESC1 desc;

    if (!hwnd || !findOutput(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), desc)) {
        return luminance;
    }

    if (desc.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020) {
        const float sdrWhite = findSdrWhite(desc.DeviceName);

        luminance.hdr = true;
        luminance.peak = desc.MaxLuminance;

        if (sdrWhite > 0.0f) {
            luminance.sdrWhite = sdrWhite;
        }
    }

    return luminance;
}

#else

DisplayLuminance queryDisplayLuminance(SDL_Window* window)
{
    const SDL_PropertiesID properties = SDL_GetWindowProperties(window);

    DisplayLuminance luminance;

    if (SDL_GetBooleanProperty(properties, SDL_PROP_WINDOW_HDR_ENABLED_BOOLEAN, false)) {
        luminance.hdr = true;
        luminance.sdrWhite = 80.0f * SDL_GetFloatProperty(properties, SDL_PROP_WINDOW_SDR_WHITE_LEVEL_FLOAT, 1.0f);
        luminance.peak = luminance.sdrWhite * SDL_GetFloatProperty(properties, SDL_PROP_WINDOW_HDR_HEADROOM_FLOAT, 1.0f);
    }

    return luminance;
}

#endif // _WIN32
