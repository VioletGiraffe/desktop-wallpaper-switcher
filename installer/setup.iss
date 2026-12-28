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

;SetupIconFile=icon.ico
UninstallDisplayIcon={app}\WallpaperSwitcher.exe

AppCopyright=VioletGiraffe
WizardImageBackColor=clWhite
ShowTasksTreeLines=yes

SolidCompression=true
Compression=lzma2/ultra64
LZMANumBlockThreads=4
LZMAUseSeparateProcess=yes
LZMABlockSize=8192

[Tasks]
Name: desktopicon; Description: {cm:CreateDesktopIcon}; GroupDescription: {cm:AdditionalIcons}; Flags: unchecked
Name: startup; Description: "Automatically run the program when Windows starts"; GroupDescription: "{cm:AdditionalIcons}";

[Files]

; Its own entry: being a non-wildcard Source, it makes a missing exe a compile error
Source: binaries\WallpaperSwitcher.exe; DestDir: {app}; Flags: ignoreversion;
; Qt with its plugins
Source: binaries\*; DestDir: {app}; Flags: ignoreversion recursesubdirs createallsubdirs; Excludes: "WallpaperSwitcher.exe,vc_redist.x64.exe"
Source: binaries\vc_redist.x64.exe; DestDir: {tmp}; Flags: deleteafterinstall

[Icons]
Name: {group}\Wallpaper Switcher; Filename: {app}\WallpaperSwitcher.exe;
Name: {group}\{cm:UninstallProgram,Wallpaper Switcher}; Filename: {uninstallexe}
Name: {userstartup}\Wallpaper Switcher; Filename: {app}\WallpaperSwitcher.exe; Tasks: startup

Name: {userdesktop}\Wallpaper Switcher; Filename: {app}\WallpaperSwitcher.exe; Tasks: desktopicon;

[Run]
Filename: {tmp}\vc_redist.x64.exe; Parameters: "/install /quiet /norestart"; StatusMsg: Installing Microsoft C++ Runtime...; Flags: runhidden waituntilterminated
Filename: {app}\WallpaperSwitcher.exe; Description: {cm:LaunchProgram,Wallpaper Switcher}; Flags: nowait postinstall skipifsilent