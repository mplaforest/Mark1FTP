cmake_minimum_required(VERSION 3.21)
project(Mark1Ftp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
find_package(CURL REQUIRED)
find_package(libssh2 CONFIG REQUIRED)
find_package(OpenSSL REQUIRED)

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
)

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
        MACOSX_BUNDLE_BUNDLE_VERSION "1.0.0"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "1.0.0"
    )
endif()
