; Zone Studios - Windows installer (Inno Setup 6)
#define AppName "Zone Studios"
#ifndef AppVersion
  #define AppVersion "3.3.0"
#endif
#define AppExe "Zone Studios.exe"

[Setup]
AppId={{6B1E2C4A-5D7F-4E8B-9A3C-2F1D0E9B7A65}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher=Zone
DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
OutputDir=..\dist
OutputBaseFilename=ZoneStudios-{#AppVersion}-Windows-Setup
SetupIconFile=..\build\ZoneStudios_artefacts\JuceLibraryCode\icon.ico
UninstallDisplayIcon={app}\{#AppExe}
Compression=lzma2/max
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequiredOverridesAllowed=dialog
WizardStyle=modern

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Shortcuts:"

[Files]
Source: "..\build\ZoneStudios_artefacts\Release\{#AppExe}"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; DestName: "README.txt"; Flags: ignoreversion isreadme

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppExe}"; Description: "Open Zone Studios now"; Flags: nowait postinstall skipifsilent
