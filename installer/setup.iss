#define MyAppName "Mark 1 FTP"
#define MyAppVersion "1.0.0"
#define MyAppPublisher "Mark LaForest"
#define MyAppExeName "Mark1Ftp.exe"

[Setup]
AppId={{0322B800-59D0-440E-B1AE-8196313F4EA1}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
OutputDir=output
OutputBaseFilename=Mark1FTP-Setup-{#MyAppVersion}
Compression=lzma
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
UninstallDisplayIcon={app}\{#MyAppExeName}
SetupIconFile=..\assets\icon.ico
WizardStyle=modern

[Tasks]
Name: "desktopicon"; Description: "Create a &desktop icon"; GroupDescription: "Additional icons:"; Flags: unchecked

[Files]
; Pulls the whole windeployqt+vcpkg-applocal build output (exe, Qt/curl/libssh2/openssl
; DLLs, platform/style/imageformat plugin folders) straight from the dev build directory -
; Excludes strips out everything that's CMake/Ninja bookkeeping rather than a runtime file.
Source: "..\build\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs; \
    Excludes: "CMakeFiles\*,Mark1Ftp_autogen\*,.qt\*,.ninja_deps,.ninja_log,build.ninja,CMakeCache.txt,cmake_install.cmake,*.pdb,*.ilk,*.obj"

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\Uninstall {#MyAppName}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "Launch {#MyAppName}"; Flags: nowait postinstall skipifsilent
