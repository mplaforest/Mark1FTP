#!/usr/bin/env bash
# Builds Mark 1 FTP and packages it as a .dmg for macOS.
#
# NOT verified - this project has only ever been built and tested on Windows (no Mac
# hardware was available). The app code itself has no Windows-specific APIs (see
# CMakeLists.txt: curl/libssh2/OpenSSL/Qt Widgets are all cross-platform), so this should
# build, but run it on a real Mac and fix whatever comes up rather than assuming it's
# correct as written.
#
# Prerequisites (via Homebrew - https://brew.sh):
#   brew install qt@6 curl libssh2 openssl@3 cmake ninja
set -euo pipefail

cd "$(dirname "$0")/../.."

BUILD_DIR="build-macos"
VERSION="1.0.0"

PREFIX_PATH="$(brew --prefix qt@6);$(brew --prefix curl);$(brew --prefix libssh2);$(brew --prefix openssl@3)"

# Built from the checked-in AppIcon.iconset (itself generated from assets/icon.svg) -
# CMakeLists.txt only wires MACOSX_BUNDLE_ICON_FILE in if this .icns already exists, so it
# has to be produced before configuring, not after.
iconutil -c icns "$(dirname "$0")/AppIcon.iconset" -o "$(dirname "$0")/AppIcon.icns"

cmake -S . -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$PREFIX_PATH"
cmake --build "$BUILD_DIR"

APP_BUNDLE="$BUILD_DIR/Mark1Ftp.app"

# -dmg embeds Qt's frameworks/plugins into the bundle AND produces the .dmg in one step.
# No Apple Developer ID is configured here, so the result is only ad-hoc signed -
# Gatekeeper will warn on another Mac unless it's properly signed/notarized separately.
"$(brew --prefix qt@6)/bin/macdeployqt" "$APP_BUNDLE" -dmg

echo "Done: $BUILD_DIR/Mark1Ftp.dmg"
