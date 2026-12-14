#define MyAppName "StagePlayer Pro"
#define MyAppVersion "2.0.0"
#define MyAppPublisher "StageAudio"
#define MyAppExeName "StagePlayerPro.exe"
#ifndef ExePath
  #define ExePath "..\build\StagePlayerPro_artefacts\Release\StagePlayerPro.exe"
#endif
#ifndef OutDir
  #define OutDir "..\..\StageAudio_Releases"
#endif

[Setup]
AppId={{8E7B4E20-9F5E-4A31-91A2-1C4A7F2E2002}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\{#MyAppPublisher}\StagePlayerPro
DefaultGroupName={#MyAppPublisher}\{#MyAppName}
AllowNoIcons=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
OutputDir={#OutDir}
OutputBaseFilename=StagePlayerPro_Setup_v{#MyAppVersion}
SetupIconFile=..\resources\StagePlayerPro.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
VersionInfoVersion={#MyAppVersion}.0
VersionInfoCompany={#MyAppPublisher}
VersionInfoDescription={#MyAppName} Setup

[Languages]
Name: "german"; MessagesFile: "compiler:Languages\German.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "{#ExePath}"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\docs\SCHNELLSTART.md"; DestDir: "{app}\docs"; Flags: ignoreversion
Source: "..\docs\StagePlayerPro_Handbuch.html"; DestDir: "{app}\docs"; Flags: ignoreversion
Source: "..\docs\WING_Rack_Einrichtung_Anleitung.pdf"; DestDir: "{app}\docs"; Flags: ignoreversion
Source: "..\CHANGELOG.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\Schnellstart-Anleitung"; Filename: "{app}\docs\SCHNELLSTART.md"
Name: "{group}\Handbuch (HTML)"; Filename: "{app}\docs\StagePlayerPro_Handbuch.html"
Name: "{group}\WING Rack Anleitung (PDF)"; Filename: "{app}\docs\WING_Rack_Einrichtung_Anleitung.pdf"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent
