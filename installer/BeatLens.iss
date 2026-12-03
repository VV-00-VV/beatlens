; BeatLens Windows installer (Inno Setup 6)
; Build the VST3 first, then run scripts/fetch_deps.py, then compile this file.

#define MyAppName "BeatLens"
#define MyAppVersion "0.1.0"
#define MyAppPublisher "BeatLens"
#define MyAppURL "https://github.com/"
#define Vst3Dir "..\build\BeatLens_artefacts\Release\VST3\BeatLens.vst3"

[Setup]
AppId={{85054B20-503F-4106-82B8-EE7AA0B3AE1C}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
DefaultDirName={autopf}\BeatLens
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
OutputDir=Output
OutputBaseFilename=BeatLens-Setup-{#MyAppVersion}
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
CloseApplications=yes
LicenseFile=..\licenses\AGPL-3.0.txt

[Languages]
Name: "russian"; MessagesFile: "compiler:Languages\Russian.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Files]
; VST3 bundle. JUCE produces a directory on Windows:
; BeatLens.vst3\Contents\x86_64-win\BeatLens.vst3
Source: "{#Vst3Dir}\*"; DestDir: "{commoncf64}\VST3\BeatLens.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
; Helper tools used by the plugin at runtime.
Source: "..\vendor\tools\*"; DestDir: "{app}\tools"; Flags: ignoreversion recursesubdirs createallsubdirs
; Licenses / notices.
Source: "..\licenses\*"; DestDir: "{app}\licenses"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\vendor\licenses\*"; DestDir: "{app}\licenses"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\THIRD_PARTY.md"; DestDir: "{app}"; Flags: ignoreversion

[Registry]
Root: HKLM64; Subkey: "Software\BeatLens"; ValueType: string; ValueName: "ToolsDir"; ValueData: "{app}\tools"; Flags: uninsdeletekey

[Icons]
Name: "{group}\Uninstall BeatLens"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\tools\yt-dlp.exe"; Parameters: "--version"; Description: "Verify yt-dlp"; Flags: runhidden postinstall skipifsilent
Filename: "{app}\tools\deno.exe"; Parameters: "--version"; Description: "Verify Deno"; Flags: runhidden postinstall skipifsilent
Filename: "{app}\tools\ffmpeg.exe"; Parameters: "-version"; Description: "Verify FFmpeg"; Flags: runhidden postinstall skipifsilent

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\BeatLens.vst3"
Type: filesandordirs; Name: "{app}"
