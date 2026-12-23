#!/bin/bash
# Builds the application for Linux as an AppImage: a single file, which runs
# without being installed.
#
#   installer/linux/build-appimage.sh <version>
#
# It is written in out/installer. See install-dependencies.sh for what is needed.

set -euo pipefail

if [ $# -ne 1 ]; then
    echo "Usage: $0 <version>" >&2
    exit 1
fi

VERSION=$1
APPIMAGETOOL_URL=https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage
APPIMAGETOOL_SHA256=ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0
RUNTIME_URL=https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64
RUNTIME_SHA256=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d

cd "$(dirname "$0")/../.."

build=out/build/linux
appdir=$build/AppDir
identifier=siegfried.origin
output=out/installer/ED-Screenshot-Studio-$VERSION-x86_64.AppImage

# download <url> <sha256> <file>
download() {
    if ! echo "$2  $3" | sha256sum --check --status 2>/dev/null; then
        curl --fail --silent --show-error --location --retry 3 --output "$3" "$1"
        echo "$2  $3" | sha256sum --check --quiet
    fi
}

cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DAPP_VERSION="$VERSION"
cmake --build "$build" --target EDScreenshotStudio

rm -rf "$appdir"
DESTDIR=$appdir cmake --install "$build" --component Application --strip

desktop-file-validate "$appdir/usr/share/applications/$identifier.desktop"

# What an AppImage has at its root
ln -s usr/bin/EDScreenshotStudio "$appdir/AppRun"
ln -s "usr/share/applications/$identifier.desktop" "$appdir/"
ln -s "usr/share/icons/hicolor/256x256/apps/$identifier.png" "$appdir/"
ln -s "$identifier.png" "$appdir/.DirIcon"

download "$APPIMAGETOOL_URL" "$APPIMAGETOOL_SHA256" "$build/appimagetool"
download "$RUNTIME_URL" "$RUNTIME_SHA256" "$build/runtime"
chmod +x "$build/appimagetool"

# Extracted, as FUSE is not available in a container.
mkdir -p out/installer
ARCH=x86_64 "$build/appimagetool" --appimage-extract-and-run --no-appstream --runtime-file "$build/runtime" "$appdir" "$output"

echo "$output"
