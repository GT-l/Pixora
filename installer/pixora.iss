; Pixora Windows installer (Inno Setup 6)
; Per-user install: {localappdata}\Programs\Pixora
; No admin required. This is REQUIRED for the in-app hot update:
; the app replaces its own files at runtime, which needs write access
; to the install directory without elevation.
;
; Build (CI):
;   ISCC.exe /DAPP_VERSION=1.2.0 installer\pixora.iss

#define MyAppName "城淵镜"
#define MyAppPublisher "Pixora"
#define MyAppExeName "Pixora.exe"

; CI passes: ISCC.exe /DAPP_VERSION=1.2.0 installer\pixora.iss
#ifndef APP_VERSION
#define APP_VERSION "1.0.0"
#endif

[Setup]
Unicode=True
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
; 安装器自身图标（相对 .iss 所在目录）
SetupIconFile=..\resources\windows\AppIcon.ico
ArchitecturesInstallIn64BitMode=x64compatible
UninstallDisplayIcon={app}\Pixora.exe
; 覆盖安装关键：旧版本仍在运行时文件被锁定，会导致「装完启动还是旧版」。
; 安装器主动关闭所有 Pixora 进程，并在解压前清空安装目录，确保不留旧文件。
CloseApplications=yes
CloseApplicationsFilter=*.exe,*.dll
RestartApplications=no
UsePreviousAppDir=yes
SetupLogging=yes

[InstallDelete]
; 清除上一版本残留文件：否则旧 DLL / QML 插件会覆盖新版行为
Type: filesandordirs; Name: "{app}\*"

[Languages]
; Choco 版 Inno Setup 不带 unofficial 语言包，只用内置英文
Name: "english"; MessagesFile: "compiler:Default.isl"

[Code]
// 安装前结束所有运行中的 Pixora 进程（含托盘/后台实例），
// 否则 exe 与 Qt DLL 处于锁定状态，安装器只能跳过覆盖 → 启动仍是旧版本。
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  ResultCode: Integer;
begin
  Exec('taskkill.exe', '/F /IM Pixora.exe /T', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  Sleep(800);
  Result := '';
end;

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"
Name: "quicklaunchicon"; Description: "{cm:CreateQuickLaunchIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
; Deploy the windeployqt output tree (repo-root release\Pixora; path relative to this .iss).
; "ignoreversion" keeps DLL versions updated in place, which is exactly what the hot updater does later.
Source: "..\release\Pixora\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion createallsubdirs

[Icons]
Name: "{autoprograms}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\{#MyAppExeName}"
Name: "{userdesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; IconFilename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#MyAppName}}"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
; Remove hot-update leftovers created at runtime
Type: filesandordirs; Name: "{localappdata}\Pixora\hotupdate"
