#define ExeVersion GetVersionNumbersString("binaries/WallpaperSwitcher.exe")
; Without the fourth number, which is always 0
#define AppVerStr Copy(ExeVersion, 1, RPos(".", ExeVersion) - 1)

[Setup]
AppVerName=Wallpaper Switcher {#AppVerStr}
AppVersion={#AppVerStr}
; The version of the installer file itself, which does not default to AppVersion
VersionInfoVersion={#AppVerStr}
AppName=Wallpaper Switcher
AppId=WallpaperSwitcher
DefaultDirName={autopf}\Wallpaper Switcher
DefaultGroupName=Wallpaper Switcher
AllowNoIcons=true
OutputDir=.
OutputBaseFilename=WallpaperSwitcher

ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; Windows 10 1809: Qt 6 requires it
MinVersion=10.0.17763

SetupIconFile=..\wpchanger_app\src\qt\resources\app-icon.ico
UninstallDisplayIcon={app}\WallpaperSwitcher.exe

AppCopyright=VioletGiraffe
WizardImageBackColor=clWhite
ShowTasksTreeLines=yes

SolidCompression=true
Compression=lzma2/ultra64
LZMANumBlockThreads=4
LZMAUseSeparateProcess=yes
LZMABlockSize=16384

[Tasks]
Name: desktopicon; Description: {cm:CreateDesktopIcon}; GroupDescription: {cm:AdditionalIcons}; Flags: unchecked
Name: startup; Description: "Automatically run the program when Windows starts"; GroupDescription: "{cm:AdditionalIcons}";

[Files]

; Its own entry: being a non-wildcard Source, it makes a missing exe a compile error
Source: binaries\WallpaperSwitcher.exe; DestDir: {app}; Flags: ignoreversion; BeforeInstall: Uninstall32BitVersion
; Qt with its plugins
Source: binaries\*; DestDir: {app}; Flags: ignoreversion recursesubdirs createallsubdirs; Excludes: "WallpaperSwitcher.exe,vc_redist.x64.exe"
Source: binaries\vc_redist.x64.exe; DestDir: {tmp}; Flags: deleteafterinstall
Source: ..\LICENSE; DestDir: {app}; Flags: ignoreversion
Source: ..\NOTICE; DestDir: {app}; Flags: ignoreversion

[Icons]
Name: {group}\Wallpaper Switcher; Filename: {app}\WallpaperSwitcher.exe;
Name: {group}\{cm:UninstallProgram,Wallpaper Switcher}; Filename: {uninstallexe}
Name: {autostartup}\Wallpaper Switcher; Filename: {app}\WallpaperSwitcher.exe; Tasks: startup

Name: {autodesktop}\Wallpaper Switcher; Filename: {app}\WallpaperSwitcher.exe; Tasks: desktopicon;

[Run]
Filename: {tmp}\vc_redist.x64.exe; Parameters: "/install /quiet /norestart"; StatusMsg: Installing Microsoft C++ Runtime...; Flags: runhidden waituntilterminated
Filename: {app}\WallpaperSwitcher.exe; Description: {cm:LaunchProgram,Wallpaper Switcher}; Flags: nowait postinstall skipifsilent

[Code]
// Versions up to 1.1.0 were 32-bit. Setup does not find them by itself: a 64-bit installation has its uninstall entry in another part of the registry.
// Empty if there is none.
function Path32BitUninstaller: String;
begin
  if RegQueryStringValue(HKLM32, 'Software\Microsoft\Windows\CurrentVersion\Uninstall\WallpaperSwitcher_is1', 'UninstallString', Result) then
    Result := RemoveQuotes(Result)
  else
    Result := '';
end;

// Adds the 32-bit version to the applications that Setup offers to close before it installs anything: the files of a running one cannot be deleted
procedure RegisterExtraCloseApplicationsResources;
begin
  if Path32BitUninstaller <> '' then
    RegisterExtraCloseApplicationsResource(False, ExtractFilePath(Path32BitUninstaller) + 'WallpaperSwitcher.exe');
end;

// Must run before any file is installed: the user may choose the folder of the 32-bit version again.
// Must run before the shortcuts are created: those of the 32-bit version have the same names. Its uninstaller deletes both.
procedure Uninstall32BitVersion;
var
  ResultCode: Integer;
begin
  if Path32BitUninstaller = '' then
    Exit;

  if not Exec(Path32BitUninstaller, '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART', '', SW_HIDE, ewWaitUntilTerminated, ResultCode) then
    Log('The uninstaller of the 32-bit version could not be started: ' + SysErrorMessage(ResultCode))
  else if ResultCode <> 0 then
    Log('The uninstaller of the 32-bit version failed with exit code ' + IntToStr(ResultCode));
end;
