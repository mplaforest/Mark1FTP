cmake_minimum_required(VERSION 3.21)
project(Mark1Ftp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
find_package(CURL REQUIRED)
find_package(OpenSSL REQUIRED)

# vcpkg (Windows) and Homebrew (macOS) both ship a libssh2 CMake config package, but the
# Fedora/RHEL libssh2-devel RPM only ships a pkg-config (.pc) file - fall back to that so
# this configures on a plain distro-packaged toolchain too, not just vcpkg/Homebrew. Either
# path ends up with the same Libssh2::libssh2 target so the rest of this file doesn't need
# to care which one was actually used.
find_package(libssh2 CONFIG QUIET)
if(NOT libssh2_FOUND)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(LIBSSH2 REQUIRED IMPORTED_TARGET libssh2)
    add_library(Libssh2::libssh2 ALIAS PkgConfig::LIBSSH2)
endif()

qt_standard_project_setup()

add_executable(Mark1Ftp
    src/main.cpp
    src/MainWindow.h
    src/MainWindow.cpp
    src/RemoteClient.h
    src/EntryModel.h
    src/CurlFtpClient.h
    src/CurlFtpClient.cpp
    src/Sftp2Client.h
    src/Sftp2Client.cpp
    src/LocalEntryModel.h
    src/LocalEntryModel.cpp
    src/RemoteEntryModel.h
    src/RemoteEntryModel.cpp
    src/DirectoryBrowserWidget.h
    src/DirectoryBrowserWidget.cpp
    src/LocalBrowserWidget.h
    src/LocalBrowserWidget.cpp
    src/RemoteBrowserWidget.h
    src/RemoteBrowserWidget.cpp
    src/CredentialStore.h
    src/CredentialStore.cpp
    src/TextPromptDialog.h
    src/TextPromptDialog.cpp
    src/LoginBarWidget.h
    src/LoginBarWidget.cpp
    src/TransferManager.h
    src/TransferManager.cpp
    src/TransferConflictDialog.h
    src/TransferConflictDialog.cpp
    src/FolderIcon.h
    src/FolderIcon.cpp
    src/CertificateTrustStore.h
    src/CertificateTrustStore.cpp
    src/CertificateTrustDialog.h
    src/CertificateTrustDialog.cpp
    src/ConfigureDialog.h
    src/ConfigureDialog.cpp
    src/BookMarksDialog.h
    src/BookMarksDialog.cpp
    src/AppSettings.h
    src/AppSettings.cpp
    src/SettingsDialog.h
    src/SettingsDialog.cpp
    src/SpeedLimiter.h
    src/SpeedLimiter.cpp
    src/SpeedLimitDialog.h
    src/SpeedLimitDialog.cpp
    src/ConnectionLogStore.h
    src/ConnectionLogStore.cpp
    src/LogsDialog.h
    src/LogsDialog.cpp
    src/SessionWidget.h
    src/SessionWidget.cpp
    assets/resources.qrc
)

if(WIN32)
    # Embeds assets/icon.ico as the exe's own icon (Explorer, taskbar, Alt-Tab) - separate
    # from the in-app QIcon set on the window below, which covers the title bar/taskbar
    # preview Qt draws itself.
    target_sources(Mark1Ftp PRIVATE packaging/windows/app.rc)
endif()

target_link_libraries(Mark1Ftp PRIVATE
    Qt6::Widgets
    Qt6::Network
    CURL::libcurl
    Libssh2::libssh2
    OpenSSL::Crypto
)

if(WIN32)
    target_link_libraries(Mark1Ftp PRIVATE crypt32 ws2_32)
endif()

set_target_properties(Mark1Ftp PROPERTIES
    WIN32_EXECUTABLE ON
)

if(APPLE)
    # MACOSX_BUNDLE makes this a real .app bundle instead of a bare Unix executable -
    # needed for a double-clickable Mac app and for macdeployqt (see
    # packaging/macos/build-dmg.sh) to have somewhere to embed Qt's frameworks/plugins.
    set_target_properties(Mark1Ftp PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_GUI_IDENTIFIER com.marklaforest.mark1ftp
        MACOSX_BUNDLE_BUNDLE_VERSION "2.0.0"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "2.0.0"
    )

    # build-dmg.sh runs iconutil to turn packaging/macos/AppIcon.iconset (committed, built
    # from assets/icon.svg) into this .icns before configuring - guarded with EXISTS since
    # that's a Mac-only step this CMakeLists can't run itself, so a plain Windows configure
    # just skips bundle-icon wiring entirely rather than failing.
    set(MARK1FTP_ICNS "${CMAKE_SOURCE_DIR}/packaging/macos/AppIcon.icns")
    if(EXISTS "${MARK1FTP_ICNS}")
        target_sources(Mark1Ftp PRIVATE "${MARK1FTP_ICNS}")
        set_source_files_properties("${MARK1FTP_ICNS}" PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
        set_target_properties(Mark1Ftp PROPERTIES MACOSX_BUNDLE_ICON_FILE AppIcon.icns)
    endif()
endif()
