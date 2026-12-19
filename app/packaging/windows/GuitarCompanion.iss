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
; English or Greek after the Windows UI language; the language dialog only
; when neither matches.
LanguageDetectionMethod=uilanguage
ShowLanguageDialog=auto

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
; Greek.isl: Inno Setup's unofficial Greek translation (Inno Setup 6.5.0+), copied
; byte for byte from https://github.com/jrsoftware/issrc, branch is6, file
; Files/Languages/Unofficial/Greek.isl at commit ee8ee564988a7661bb5db594050e47fd7bb7bc64.
; Greek.isl SHA-256: 39c11b8056209edee6baf8f2e9c72ba5dede63e631391b1d73f7acdd56a899b4
; Licence: distributed with Inno Setup under the Inno Setup License
; (https://jrsoftware.org/files/is/license.txt); translators are named in its header.
Name: "el"; MessagesFile: "Greek.isl"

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
