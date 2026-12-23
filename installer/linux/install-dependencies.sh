#!/bin/bash
# Installs what is needed to build the application on Ubuntu 22.04: packages of
# the system, and the parts of the Vulkan SDK which are too old there. To be run
# as root, once.
#
# The AppImage only runs on systems at least as recent as the one it is built
# on, hence this old version.

set -euo pipefail

VULKAN_HEADERS_VERSION=vulkan-sdk-1.4.313.0
SHADERC_VERSION=v2025.2
GLM_VERSION=1.0.1

export DEBIAN_FRONTEND=noninteractive

apt-get update
apt-get install -y --no-install-recommends \
    build-essential ca-certificates cmake curl desktop-file-utils file git ninja-build pkg-config python3 \
    libcurl4-openssl-dev libvulkan-dev

# Window, inputs and file dialogs of SDL, which loads these libraries only when
# they are there. See 3rdparty/SDL/docs/README-linux.md.
apt-get install -y --no-install-recommends \
    libdbus-1-dev libdecor-0-dev libdrm-dev libegl1-mesa-dev libgbm-dev libgl1-mesa-dev libibus-1.0-dev \
    libwayland-dev libx11-dev libxcursor-dev libxext-dev libxfixes-dev libxi-dev libxkbcommon-dev \
    libxrandr-dev libxss-dev libxtst-dev

directory=$(mktemp -d)
trap 'rm -rf "$directory"' EXIT
cd "$directory"

# Headers only: the loader of the system is recent enough, and the application
# uses the one of the computer it runs on.
git clone --quiet --depth 1 --branch "$VULKAN_HEADERS_VERSION" https://github.com/KhronosGroup/Vulkan-Headers.git
cmake -S Vulkan-Headers -B Vulkan-Headers/build -DCMAKE_INSTALL_PREFIX=/usr/local
cmake --install Vulkan-Headers/build

git clone --quiet --depth 1 --branch "$GLM_VERSION" https://github.com/g-truc/glm.git
cp -r glm/glm /usr/local/include/

# Compiler of the shaders
git clone --quiet --depth 1 --branch "$SHADERC_VERSION" https://github.com/google/shaderc.git
python3 shaderc/utils/git-sync-deps
cmake -S shaderc -B shaderc/build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DSHADERC_SKIP_TESTS=ON \
    -DSHADERC_SKIP_EXAMPLES=ON \
    -DSHADERC_SKIP_COPYRIGHT_CHECK=ON
cmake --build shaderc/build --target glslc_exe
install shaderc/build/glslc/glslc /usr/local/bin/
