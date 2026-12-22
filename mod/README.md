# ED Screenshot v2

A [ReShade](https://reshade.me) add-on for **Elite Dangerous** that saves HDR
screenshots with their depth buffer, captured in the game's rendering pipeline
before bloom, tone mapping and anti-aliasing.

> [!WARNING]
> This mod is a community-made project and is not affiliated with or endorsed by Frontier Developments.
> Use it at your own risk.

Compared to ED Screenshot v1 (a 3DMigoto fork):

- It is a ReShade add-on: EDHM keeps its own `d3d11.dll`, and ED Screenshot
  runs next to other add-ons such as EDAA.
- The game no longer freezes when taking a screenshot: the image is copied on
  the GPU and read back a few frames later, then decoded and written on a
  background thread.
- The scene is found from the structure of the frame instead of shader hashes,
  which change with game updates.

- High resolution captures (Alt+F10) are assembled on the GPU.

Horizon leveling and panoramas are not available yet.

## Installation

### Installer (recommended)

Download `EDScreenshot-Setup-X.Y.Z.exe` from the
[releases](https://github.com/Siegfried-Origin/EDScreenshot/releases) and run it.
It finds the game, installs ReShade with full add-on support if needed, and
uninstalls ED Screenshot v1 (which restores EDHM's `d3d11.dll`).

### Manual installation

1. Install **ReShade 6.8.0 or newer "with full add-on support"** for
   `EliteDangerous64.exe`, API **DirectX 10/11/12**. It installs `dxgi.dll`
   next to the game executable.
2. Copy `EDScreenshot.addon64` from `EDScreenshot-X.Y.Z.zip` next to `dxgi.dll`.
3. If ED Screenshot v1 is installed, restore EDHM's original `d3d11.dll`.

Game folder (Steam): `C:\Program Files (x86)\Steam\steamapps\common\Elite Dangerous\Products\elite-dangerous-odyssey-64`

## Usage

Press `F12` in game. Screenshots are saved to `%USERPROFILE%\Pictures\ED Screenshot`:

- **TIFF** (default): 32-bit float RGB, the depth is stored as a second page
  named `ZBuffer`. Lightroom and most editors read the first page only.
- **OpenEXR**: half float `R`, `G`, `B` channels and a 32-bit float `Z` channel.

The depth is the raw reverse-Z value of the game: `distance = 0.025 / depth`
(meters, 0 at infinity).

Screenshots are taken at the internal render resolution: set
**Options → Graphics → Quality → Supersampling** to 1.0 or higher for sharper
images.

### High resolution screenshots

Press `Alt+F10` in game, as for the game's own high resolution screenshots.
The game renders the image as tiles, one per frame: ED Screenshot recognizes
them from the camera, blends them on the GPU and saves the result (the
game's own screenshot is still saved too).

The assembled image is limited to 16384×16384 pixels and needs 20 bytes per
pixel of video memory (about 2.8 GB for 16384×9216): lower the zoom or the
supersampling if the log reports a lack of memory.

### Camera of the captures

Each image has the camera of the game in its metadata, as text with one
`key = value` line per value: the string attribute `edScreenshotCamera` of the
OpenEXR files, the private tag 65211 (ASCII) of the first page of the TIFF files.

| Key | Value |
| :--- | :--- |
| `formatVersion` | 1 |
| `modVersion` | Version of the mod |
| `captureTimeUtc` | Time of the capture, e.g. `2026-12-22T12:40:48Z` |
| `viewProjection` | 16 numbers: registers c269 to c272 of the game's camera buffer |
| `register274` | 4 numbers: register c274 |
| `renderWidth`, `renderHeight` | Render size of the game, before the rotation |
| `quarterTurns` | Counterclockwise quarter turns applied to the image |
| `hdZoom` | 1, or the zoom of a high resolution screenshot: it is that many times larger than the render size |
| `rollMode`, `rollAngle` | `none` and 0, or the roll added by the experimental option, in degrees |
| `includeUi` | 1 with the cockpit HUD and holograms |
| `zEncoding`, `nearPlane` | `near / distance` and the near plane, when the depth is saved |

The camera is the one of the whole image for a high resolution screenshot, not of
a tile. A value which cannot be read is left out. There is no camera at all when it
is not found: the screenshot is still saved.

## Configuration

Press `Home` in game to open the ReShade overlay: the **ED Screenshot** tab
has every setting (click the key button, then press the new screenshot key),
a button to reset them to their defaults, and shows the last screenshot saved.

Settings are saved in `ReShade.ini`, section `[EDScreenshot]`:

| Setting | Default | Note |
| :--- | :--- | :--- |
| `ScreenshotKey` | `123` | [Virtual key code](https://learn.microsoft.com/windows/win32/inputdev/virtual-key-codes) in decimal, 123 = F12 |
| `Format` | `tiff` | `tiff` or `exr` |
| `CaptureDepth` | `1` | `0` to save the color only |
| `CaptureHD` | `1` | `0` to ignore the high resolution screenshots (Alt+F10) |
| `OutputFolder` | empty | Empty for `%USERPROFILE%\Pictures\ED Screenshot` |

The add-on writes what it does in `ReShade.log`, lines starting with `EDScreenshot:`.

## Building

Requirements: Visual Studio 2022 or newer (C++ desktop workload, with a
Windows 10/11 SDK for `fxc`) and CMake 3.20 or newer.
The dependencies (ReShade headers, tinyexr, miniz) are downloaded by CMake.

```
cmake -B build -A x64
cmake --build build --config Release
```

The add-on is `build\src\Release\EDScreenshot.addon64`.

The version comes from the last `vX.Y.Z` git tag, or from
`-DEDSCREENSHOT_VERSION=X.Y.Z` at configure time. It is written in the DLL
version resource: ReShade shows it in its add-on list, with the author.

The TIFF/EXR writers have a small test that also writes sample files in `build\tests`:

```
ctest --test-dir build -C Release
```

## Releases

Pushing a tag (e.g. `v2.0.0`) runs `.github/workflows/release_on_tag.yml`: it
builds the add-on with the tag's version, runs the tests, builds the installer
(`installer/EDScreenshot.iss`, Inno Setup 6) and attaches it with a zip of the
add-on to a GitHub pre-release.

The installer can be built locally after a Release build:

```
"%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe" /DAppVersion=2.0.0 installer\EDScreenshot.iss
```

## Source overview

| File | Role |
| :--- | :--- |
| `src/main.cpp` | Add-on entry point, forwards ReShade events to `Addon` |
| `src/Addon.cpp` | Hotkey, ties the parts together |
| `src/Config.cpp` | Settings, stored in `ReShade.ini` |
| `src/Overlay.cpp` | "ED Screenshot" tab of the ReShade overlay |
| `src/SceneTracker.cpp` | Finds the HDR scene, its depth and the capture point in the frame |
| `src/CameraTracker.cpp` | Decodes the camera constant buffer, recognizes the high resolution tiles |
| `src/capture/GpuReadback.cpp` | GPU copy to a staging texture, non-blocking read back |
| `src/capture/CaptureManager.cpp` | Follows each capture from the GPU copy to the writer |
| `src/capture/HdCapture.cpp` | Blends the high resolution tiles on the GPU, reads the result back by bands |
| `src/shaders/` | Compute shaders of the high resolution capture, compiled by CMake with `fxc` |
| `src/capture/ImageWriter.cpp` | Background thread: decoding and file writing |
| `src/io/` | Pixel decoding, TIFF and EXR writers (no Windows dependency) |

## License

MIT, see `LICENSE`. Third-party components are listed in `THIRD_PARTY_NOTICES.md`.
