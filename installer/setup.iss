#define AppFullName "Giraffe's Wallpaper Shuffler"
#define ExeVersion GetVersionNumbersString("binaries/WallpaperShuffler.exe")
; Without the fourth number, which is always 0
#define AppVerStr Copy(ExeVersion, 1, RPos(".", ExeVersion) - 1)

[Setup]
AppVerName={#AppFullName} {#AppVerStr}
AppVersion={#AppVerStr}
; The version of the installer file itself, which does not default to AppVersion
VersionInfoVersion={#AppVerStr}
AppName={#AppFullName}
AppId=WallpaperShuffler
DefaultDirName={autopf}\Wallpaper Shuffler
DefaultGroupName={#AppFullName}
AllowNoIcons=true
OutputDir=.
OutputBaseFilename=WallpaperShuffler

ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; Windows 10 1809: Qt 6 requires it
MinVersion=10.0.17763

SetupIconFile=..\wpchanger_app\src\qt\resources\app-icon.ico
UninstallDisplayIcon={app}\WallpaperShuffler.exe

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
Source: binaries\WallpaperShuffler.exe; DestDir: {app}; Flags: ignoreversion; BeforeInstall: Uninstall32BitVersion
; Qt with its plugins
Source: binaries\*; DestDir: {app}; Flags: ignoreversion recursesubdirs createallsubdirs; Excludes: "WallpaperShuffler.exe,vc_redist.x64.exe"
Source: binaries\vc_redist.x64.exe; DestDir: {tmp}; Flags: deleteafterinstall
Source: ..\LICENSE; DestDir: {app}; Flags: ignoreversion
Source: ..\NOTICE; DestDir: {app}; Flags: ignoreversion

[Icons]
Name: {group}\{#AppFullName}; Filename: {app}\WallpaperShuffler.exe;
Name: {group}\{cm:UninstallProgram,{#AppFullName}}; Filename: {uninstallexe}
Name: {autostartup}\{#AppFullName}; Filename: {app}\WallpaperShuffler.exe; Tasks: startup

Name: {autodesktop}\{#AppFullName}; Filename: {app}\WallpaperShuffler.exe; Tasks: desktopicon;

[Run]
Filename: {tmp}\vc_redist.x64.exe; Parameters: "/install /quiet /norestart"; StatusMsg: Installing Microsoft C++ Runtime...; Flags: runhidden waituntilterminated
Filename: {app}\WallpaperShuffler.exe; Description: {cm:LaunchProgram,{#AppFullName}}; Flags: nowait postinstall skipifsilent

[Code]
// Versions up to 1.1.0 were 32-bit and named Wallpaper Switcher. Setup does not find them by itself: they have another AppId, and their uninstall entry
// is in the 32-bit part of the registry.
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

// Must run before any file is installed: the user may choose the folder of the 32-bit version, whose uninstaller deletes files there.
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
