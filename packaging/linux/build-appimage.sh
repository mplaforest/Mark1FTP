#!/usr/bin/env bash
# Builds a portable Linux AppImage for Mark 1 FTP.
#
# Run this on the OLDEST-glibc distro you want the result to run on, not the newest -
# glibc symbol versioning is forward-compatible but not backward-compatible, so an
# AppImage built on a newer glibc baseline will refuse to run on an older one. This was
# built and verified on RHEL 9.9 (glibc 2.34) and confirmed to also run unmodified on
# Fedora 44 (glibc 2.43) - do not rebuild this on Fedora/a newer distro expecting it to
# still work on RHEL 9 or older.
#
# Dependencies (Fedora/RHEL package names): cmake, make (or ninja-build, where
# available), gcc-c++, qt6-qtbase-devel, qt6-qtbase-gui, qt6-qtsvg-devel, libcurl-devel,
# libssh2-devel, openssl-devel. RHEL 9's libssh2-devel only ships a pkg-config file, not
# a CMake config package - CMakeLists.txt already falls back to pkg-config for this.
set -euo pipefail

cd "$(dirname "$0")/../.."
ROOT="$(pwd)"
BUILD_DIR="$ROOT/build-linux"
APPDIR="$ROOT/packaging/linux/AppDir"

rm -rf "$BUILD_DIR" "$APPDIR"
cmake -B "$BUILD_DIR" -S . -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD_DIR" -j"$(nproc)"

LINUXDEPLOY="$ROOT/packaging/linux/linuxdeploy.AppImage"
LINUXDEPLOY_QT="$ROOT/packaging/linux/linuxdeploy-plugin-qt.AppImage"
if [ ! -x "$LINUXDEPLOY" ]; then
    curl -sSL -o "$LINUXDEPLOY" \
        https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage
    chmod +x "$LINUXDEPLOY"
fi
if [ ! -x "$LINUXDEPLOY_QT" ]; then
    curl -sSL -o "$LINUXDEPLOY_QT" \
        https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage
    chmod +x "$LINUXDEPLOY_QT"
fi

cp "$ROOT/assets/icon.png" "$ROOT/packaging/linux/mark1ftp.png"
# appimagetool refuses to package a .desktop file that isn't group/other-executable
# (AppImages run as whoever downloaded them, not whoever built them) - a plain git
# checkout/tar extraction doesn't guarantee that bit is set.
chmod 755 "$ROOT/packaging/linux/mark1ftp.desktop"

"$LINUXDEPLOY" \
    --appdir "$APPDIR" \
    --executable "$BUILD_DIR/Mark1Ftp" \
    --desktop-file "$ROOT/packaging/linux/mark1ftp.desktop" \
    --icon-file "$ROOT/packaging/linux/mark1ftp.png" \
    --plugin qt \
    --output appimage

mv Mark_1_FTP-x86_64.AppImage "$ROOT/packaging/linux/Mark1FTP-x86_64.AppImage"
rm -rf "$APPDIR" "$ROOT/packaging/linux/mark1ftp.png"

echo "Built: $ROOT/packaging/linux/Mark1FTP-x86_64.AppImage"
