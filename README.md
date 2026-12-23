# ED Screenshot Studio

Photo editor for the high dynamic range screenshots of Elite Dangerous. It opens
TIFF and OpenEXR captures and, when they contain the depth of the scene, uses it
for effects that a usual photo editor cannot do.

[Web site](https://siegfried-origin.github.io/ED-Screenshot-Studio/) and
[guide](https://siegfried-origin.github.io/ED-Screenshot-Studio/guide.html), in
English and in French.

[![Watch the presentation video on YouTube](site/media/video-en.jpg)](https://www.youtube.com/watch?v=Kko7HG9eRh4)

## Features

- **Adjustments**: exposure, white balance, tone curve, color mixer, clarity,
  texture, tone mapping (AgX, ACES), with a histogram that can be dragged.
- **Effects**: depth of field, depth fog, bloom, star spikes, halation,
  vignette, grain, antialiasing.
- **Masks**: brush, linear and radial gradients, and masks made from the depth:
  a range of distances, the space, or the ships and planets.
- **Cutout**: isolates a subject on a transparent background, with an outline,
  for a sticker or a thumbnail.
- **Crop and retouch**: composition grids, straighten tool, heal and clone.
- **Library**: thumbnails and ratings of the captures, with the place where they
  were taken, found in the journal of the game. Its folder is detected, on
  Windows and with Steam on Linux; *Edit > Preferences > Commander's Journal*
  chooses another one.
- **Presets**, for one image or for a batch export.
- **Export** to JPEG, PNG, TIFF, OpenEXR, BMP and TGA.

Editing is non-destructive: the settings are stored in the metadata of the TIFF
or OpenEXR file, and its pixels stay the original ones. Other applications show
the original image; use *File > Export* to get the edited one.

The settings are saved automatically, after a pause and when the image is
closed. *Edit > Reset Image* goes back to the original image. To save them only
with `Ctrl+S`, turn off *Edit > Preferences > Save Automatically*.

The interface is in English and in French.

The application looks for a new version once a day at most, by asking GitHub for
the latest release. It downloads nothing by itself. *Edit > Preferences* turns
this off.

## Installation

The installer of the [releases](https://github.com/Siegfried-Origin/ED-Screenshot-Studio/releases)
has two programs, installed together or not:

- **ED Screenshot**, the [mod](mod/README.md) which takes the captures in the game.
- **ED Screenshot Studio**, this application. It does not need the game: the
  captures can come from another computer.

The mod runs inside [ReShade](https://reshade.me) 6.8.0 or later, with full add-on
support. ReShade is not included: when the game does not have it, the installer
offers to download it from its web site. It never changes a ReShade already there,
nor the files of the other mods, such as the `d3d11.dll` of EDHM.

Each program has its own entry in the installed applications of Windows.

The installer is not signed: Windows shows *Windows protected your PC* when it is
started. *More info*, then *Run anyway*, starts it. Download it only from the
releases of this repository.

### Linux

The releases also have an AppImage, with ED Screenshot Studio only: one file,
which runs without being installed.

```
chmod +x ED-Screenshot-Studio-*-x86_64.AppImage
./ED-Screenshot-Studio-*-x86_64.AppImage
```

## Requirements

- Windows 10 or 11, or Linux with glibc 2.35 or later, 64-bit
- A graphics card and a driver compatible with Vulkan 1.4: on Linux, Mesa 25.0 or
  later, or the driver of NVIDIA 570 or later

## Images

| Format  | Colors       | Depth (optional)              |
|---------|--------------|-------------------------------|
| TIFF    | First page   | Second page, named `ZBuffer`  |
| OpenEXR | `R`, `G`, `B`| Channel `Z`                   |

The depth is the raw one of the game: reversed, 0 for the sky. Without it, the
depth of field, the depth fog and the depth masks are disabled.

## Shortcuts

| Key                  | Action                                      |
|----------------------|---------------------------------------------|
| `Ctrl+O`             | Open                                        |
| `Ctrl+S`             | Save the settings in the image right away   |
| `Ctrl+E`             | Export                                      |
| `Ctrl+Z`, `Ctrl+Y`   | Undo, redo                                  |
| `Ctrl+Shift+C`, `V`  | Copy, paste the settings                    |
| `Left`, `Right`      | Previous, next image of the library         |
| `0` to `5`           | Rating of the image                         |
| `B`                  | Show the original image                     |
| `R`                  | Crop and rotate                             |
| `Q`                  | Retouch                                     |
| `F`                  | Pick the focus of the depth of field        |
| `O`                  | Mask overlay, or next grid while cropping   |
| `Ctrl+0`, `Ctrl+1`   | Fit on screen, actual pixels                |

## Build

Requirements: Visual Studio with the C++ tools, CMake 3.15 or later, and the
[Vulkan SDK](https://vulkan.lunarg.com/sdk/home) 1.4.313.0 with its GLM headers.

```
git clone --recurse-submodules https://github.com/Siegfried-Origin/ED-Screenshot-Studio.git
cd ED-Screenshot-Studio
cmake -S . -B out/build/release -A x64
cmake --build out/build/release --config Release --target EDScreenshotStudio
```

The mod is a separate project, in the `mod` folder:

```
cmake -S mod -B out/build/mod -A x64
cmake --build out/build/mod --config Release
```

The installer needs both, and [Inno Setup 6](https://jrsoftware.org/isinfo.php):

```
cmake --install out/build/release --config Release --component Application --prefix dist
cmake --install out/build/mod --config Release --prefix dist-mod
ISCC /DAppVersion=1.0.0 installer\EDScreenshot.iss
ISCC /DAppVersion=1.0.0 installer\EDScreenshotStudio.iss
ISCC /DAppVersion=1.0.0 installer\Setup.iss
```

It is written in `out\installer`.

On Linux, the AppImage is built on Ubuntu 22.04, for example in a container. The
first script installs what is needed, as root:

```
installer/linux/install-dependencies.sh
installer/linux/build-appimage.sh 1.0.0
```

GitHub Actions builds the installer and the AppImage, and adds them to each
published release, see [release.yml](.github/workflows/release.yml).

## License

ED Screenshot Studio is under the [BSD 3-Clause License](LICENSE), and the mod under
the [MIT License](mod/LICENSE).

It uses SDL, Dear ImGui, LibTIFF, zlib, stb, TinyEXR, SMAA, GLM, and the Inter
and Material Icons fonts. Their licenses are in
[THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt). This product includes software
developed by the University of California, Berkeley and its contributors.

ED Screenshot Studio is an unofficial tool, neither made nor endorsed by Frontier
Developments. Elite Dangerous is a trademark of Frontier Developments plc.
