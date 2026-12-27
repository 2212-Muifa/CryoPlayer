#ifndef AppVersion
  #define AppVersion "0.2.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\outputs\CryoPlayer-0.2.0-win64"
#endif
#ifndef OutputDir
  #define OutputDir "..\outputs"
#endif

[Setup]
AppId={{9B3D7106-7D58-4B8F-8F03-5D57B74023A2}
AppName=CryoPlayer
AppVersion={#AppVersion}
AppVerName=CryoPlayer {#AppVersion}
AppPublisher=2212-Muifa
AppPublisherURL=https://github.com/2212-Muifa/CryoPlayer
AppSupportURL=https://github.com/2212-Muifa/CryoPlayer/issues
AppUpdatesURL=https://github.com/2212-Muifa/CryoPlayer/releases
DefaultDirName={localappdata}\Programs\CryoPlayer
DefaultGroupName=CryoPlayer
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
UsePreviousAppDir=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputDir={#OutputDir}
OutputBaseFilename=CryoPlayer-{#AppVersion}-win64-Setup
SetupIconFile={#SourceDir}\CryoPlayer-Mono.ico
UninstallDisplayIcon={app}\CryoPlayer.exe
LicenseFile={#SourceDir}\LICENSE
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
CloseApplications=yes
RestartApplications=no
SetupLogging=yes
ChangesAssociations=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Additional tasks:"; Flags: unchecked

[Files]
Source: "{#SourceDir}\CryoPlayer.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\CryoEngine.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\avcodec-*.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\avformat-*.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\avutil-*.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\swresample-*.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\libwinpthread-1.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\CryoPlayer-Mono.ico"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\THIRD_PARTY_NOTICES.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#SourceDir}\licenses\*"; DestDir: "{app}\licenses"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#SourceDir}\build-info\*"; DestDir: "{app}\build-info"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#SourceDir}\docs\*"; DestDir: "{app}\docs"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\CryoPlayer"; Filename: "{app}\CryoPlayer.exe"; IconFilename: "{app}\CryoPlayer-Mono.ico"
Name: "{autodesktop}\CryoPlayer"; Filename: "{app}\CryoPlayer.exe"; IconFilename: "{app}\CryoPlayer-Mono.ico"; Tasks: desktopicon

[Run]
Filename: "{app}\CryoPlayer.exe"; Description: "Launch CryoPlayer"; Flags: nowait postinstall skipifsilent
Filename: "ms-settings:defaultapps?registeredAppUser=CryoPlayer"; Description: "Open Windows default-app settings"; Flags: shellexec nowait postinstall skipifsilent

[Registry]
Root: HKCU; Subkey: "Software\Classes\CryoPlayer.Media"; ValueType: string; ValueName: ""; ValueData: "Cryo Player"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\CryoPlayer.Media"; ValueType: string; ValueName: "FriendlyTypeName"; ValueData: "Cryo Player media"
Root: HKCU; Subkey: "Software\Classes\CryoPlayer.Media\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\CryoPlayer.exe,0"
Root: HKCU; Subkey: "Software\Classes\CryoPlayer.Media\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\CryoPlayer.exe"" ""%1"""

Root: HKCU; Subkey: "Software\Classes\Applications\CryoPlayer.exe"; ValueType: string; ValueName: ""; ValueData: "Cryo Player"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\Applications\CryoPlayer.exe"; ValueType: string; ValueName: "FriendlyAppName"; ValueData: "Cryo Player"
Root: HKCU; Subkey: "Software\Classes\Applications\CryoPlayer.exe"; ValueType: string; ValueName: "ApplicationName"; ValueData: "Cryo Player"
Root: HKCU; Subkey: "Software\Classes\Applications\CryoPlayer.exe\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\CryoPlayer.exe,0"
Root: HKCU; Subkey: "Software\Classes\Applications\CryoPlayer.exe\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\CryoPlayer.exe"" ""%1"""

Root: HKCU; Subkey: "Software\CryoPlayer\Capabilities"; ValueType: string; ValueName: "ApplicationName"; ValueData: "Cryo Player"
Root: HKCU; Subkey: "Software\CryoPlayer\Capabilities"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "Minimal native Windows audio player"
Root: HKCU; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "CryoPlayer"; ValueData: "Software\CryoPlayer\Capabilities"; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\App Paths\CryoPlayer.exe"; ValueType: string; ValueName: ""; ValueData: "{app}\CryoPlayer.exe"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\App Paths\CryoPlayer.exe"; ValueType: string; ValueName: "Path"; ValueData: "{app}"

Root: HKCU; Subkey: "Software\Classes\.mp3\OpenWithProgids"; ValueType: string; ValueName: "CryoPlayer.Media"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\.wav\OpenWithProgids"; ValueType: string; ValueName: "CryoPlayer.Media"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\.flac\OpenWithProgids"; ValueType: string; ValueName: "CryoPlayer.Media"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\.aac\OpenWithProgids"; ValueType: string; ValueName: "CryoPlayer.Media"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\.m4a\OpenWithProgids"; ValueType: string; ValueName: "CryoPlayer.Media"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\.wma\OpenWithProgids"; ValueType: string; ValueName: "CryoPlayer.Media"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\.ogg\OpenWithProgids"; ValueType: string; ValueName: "CryoPlayer.Media"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\.oga\OpenWithProgids"; ValueType: string; ValueName: "CryoPlayer.Media"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\.opus\OpenWithProgids"; ValueType: string; ValueName: "CryoPlayer.Media"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\.ape\OpenWithProgids"; ValueType: string; ValueName: "CryoPlayer.Media"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\.ac3\OpenWithProgids"; ValueType: string; ValueName: "CryoPlayer.Media"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\.aif\OpenWithProgids"; ValueType: string; ValueName: "CryoPlayer.Media"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\.aiff\OpenWithProgids"; ValueType: string; ValueName: "CryoPlayer.Media"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\.aifc\OpenWithProgids"; ValueType: string; ValueName: "CryoPlayer.Media"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\.mp4\OpenWithProgids"; ValueType: string; ValueName: "CryoPlayer.Media"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\.m4v\OpenWithProgids"; ValueType: string; ValueName: "CryoPlayer.Media"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\.mkv\OpenWithProgids"; ValueType: string; ValueName: "CryoPlayer.Media"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\.mov\OpenWithProgids"; ValueType: string; ValueName: "CryoPlayer.Media"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\.mka\OpenWithProgids"; ValueType: string; ValueName: "CryoPlayer.Media"; ValueData: ""
Root: HKCU; Subkey: "Software\Classes\.webm\OpenWithProgids"; ValueType: string; ValueName: "CryoPlayer.Media"; ValueData: ""

Root: HKCU; Subkey: "Software\CryoPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".mp3"; ValueData: "CryoPlayer.Media"
Root: HKCU; Subkey: "Software\CryoPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".wav"; ValueData: "CryoPlayer.Media"
Root: HKCU; Subkey: "Software\CryoPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".flac"; ValueData: "CryoPlayer.Media"
Root: HKCU; Subkey: "Software\CryoPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".aac"; ValueData: "CryoPlayer.Media"
Root: HKCU; Subkey: "Software\CryoPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".m4a"; ValueData: "CryoPlayer.Media"
Root: HKCU; Subkey: "Software\CryoPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".wma"; ValueData: "CryoPlayer.Media"
Root: HKCU; Subkey: "Software\CryoPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".ogg"; ValueData: "CryoPlayer.Media"
Root: HKCU; Subkey: "Software\CryoPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".oga"; ValueData: "CryoPlayer.Media"
Root: HKCU; Subkey: "Software\CryoPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".opus"; ValueData: "CryoPlayer.Media"
Root: HKCU; Subkey: "Software\CryoPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".ape"; ValueData: "CryoPlayer.Media"
Root: HKCU; Subkey: "Software\CryoPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".ac3"; ValueData: "CryoPlayer.Media"
Root: HKCU; Subkey: "Software\CryoPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".aif"; ValueData: "CryoPlayer.Media"
Root: HKCU; Subkey: "Software\CryoPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".aiff"; ValueData: "CryoPlayer.Media"
Root: HKCU; Subkey: "Software\CryoPlayer\Capabilities\FileAssociations"; ValueType: string; ValueName: ".aifc"; ValueData: "CryoPlayer.Media"
