; Pixora Windows installer (Inno Setup 6)
; Per-user install: {localappdata}\Programs\Pixora
; No admin required. This is REQUIRED for the in-app hot update:
; the app replaces its own files at runtime, which needs write access
; to the install directory without elevation.
;
; Build (CI):
;   ISCC.exe /DAPP_VERSION=1.2.0 installer\pixora.iss

#define MyAppName "Pixora"
#define MyAppPublisher "Pixora"
#define MyAppExeName "Pixora.exe"

; CI passes: ISCC.exe /DAPP_VERSION=1.2.0 installer\pixora.iss
#ifndef APP_VERSION
#define APP_VERSION "1.0.0"
#endif

[Setup]
AppId={{7C1E2A54-93F1-4E4A-9C6D-1D9D2B8F5A10}}
AppName={#MyAppName}
AppVersion={#APP_VERSION}
AppPublisher={#MyAppPublisher}
DefaultDirName={localappdata}\Programs\Pixora
DisableDirPage=no
DisableProgramGroupPage=yes
; Per-user install: no admin rights, writable install dir for hot update
PrivilegesRequired=lowest
OutputDir=release-asset
OutputBaseFilename=Pixora-{#APP_VERSION}-Windows-x64-Setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesInstallIn64BitMode=x64compatible
UninstallDisplayIcon={app}\Pixora.exe
; Do not force app close silently; the running app may hold locked files
CloseApplications=no
RestartApplications=no

[Languages]
; Choco 版 Inno Setup 不带 unofficial 语言包，只用内置英文
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "quicklaunchicon"; Description: "{cm:CreateQuickLaunchIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
; Deploy the windeployqt output tree (repo-root release\Pixora; path relative to this .iss).
; "ignoreversion" keeps DLL versions updated in place, which is exactly what the hot updater does later.
Source: "..\release\Pixora\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion createallsubdirs

[Icons]
Name: "{autoprograms}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#MyAppName}}"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
; Remove hot-update leftovers created at runtime
Type: filesandordirs; Name: "{localappdata}\Pixora\hotupdate"
