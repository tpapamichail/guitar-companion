; Inno Setup 6 script for the unsigned Windows x64 installer (WP20).
; Built by scripts/build-juce-app.sh:
;   ISCC /DAppVersion=<x.y.z> /DSourceDir=<staged app> /DOutputDir=<dir> /DOutputName=<name> GuitarCompanion.iss
; Installs per user by default (no administrator rights) into
; %LOCALAPPDATA%\Programs\Guitar Companion, so "Install GPU support" can update
; the embedded worker runtime in place. Silent install for CI:
;   setup.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /CURRENTUSER /DIR=<dir>

#ifndef AppVersion
  #define AppVersion "0.1.0"
#endif
#ifndef SourceDir
  #error SourceDir is required
#endif
#ifndef OutputDir
  #define OutputDir "."
#endif
#ifndef OutputName
  #define OutputName "GuitarCompanion-" + AppVersion + "-windows-x64-setup"
#endif

[Setup]
AppId={{6B1D2F4E-8C3A-4E59-9B7D-0F2A6C1E5D93}
AppName=Guitar Companion
AppVersion={#AppVersion}
AppPublisher=Guitar Companion
DefaultDirName={autopf}\Guitar Companion
DefaultGroupName=Guitar Companion
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog commandline
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
OutputDir={#OutputDir}
OutputBaseFilename={#OutputName}
Compression=lzma2/max
SolidCompression=yes
LZMANumBlockThreads=4
UninstallDisplayIcon={app}\Guitar Companion.exe
LicenseFile={#SourceDir}\LICENSE.txt
WizardStyle=modern

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[InstallDelete]
; A previous version's runtime must not mix with this one.
Type: filesandordirs; Name: "{app}\worker"

[UninstallDelete]
; "Install GPU support" adds packages to the runtime after installation.
Type: filesandordirs; Name: "{app}\worker"

[Icons]
Name: "{autoprograms}\Guitar Companion"; Filename: "{app}\Guitar Companion.exe"
Name: "{autodesktop}\Guitar Companion"; Filename: "{app}\Guitar Companion.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\Guitar Companion.exe"; Description: "{cm:LaunchProgram,Guitar Companion}"; Flags: nowait postinstall skipifsilent
