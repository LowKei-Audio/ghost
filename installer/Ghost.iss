; Ghost Windows installer (Inno Setup 6). Same layout as the other LowKei Audio plug-ins.
; Built by CI: iscc /DAppVersion=1.10.0 /DBuildDir=..\build installer\Ghost.iss
; Installs the VST3 and CLAP plug-ins to the standard shared folders (every DAW
; scans them) and, optionally, the standalone app with a Start menu shortcut.

#ifndef AppVersion
  #define AppVersion "1.10.0"
#endif
#ifndef BuildDir
  #define BuildDir "..\build"
#endif
#define Artefacts BuildDir + "\Ghost_artefacts\Release"

[Setup]
; Unique to Ghost. Never change it: Windows uses it to find and upgrade an existing install.
AppId={{80F124F4-CFF1-453A-9E7B-4CF05D9A8F6A}
AppName=Ghost
AppVersion={#AppVersion}
AppVerName=Ghost {#AppVersion}
AppPublisher=LowKei Audio
DefaultDirName={autopf}\LowKei\Ghost
DefaultGroupName=Ghost
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir=Output
OutputBaseFilename=Ghost-{#AppVersion}-Windows-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName=Ghost {#AppVersion}
UninstallDisplayIcon={app}\Ghost.exe

[Types]
Name: "full"; Description: "VST3 and CLAP plug-ins plus the standalone app"
Name: "plugins"; Description: "Plug-ins only"
Name: "custom"; Description: "Custom"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plug-in (Serato Studio, FL Studio, Ableton Live, Cubase, Studio One)"; Types: full plugins custom
Name: "clap"; Description: "CLAP plug-in (Bitwig Studio, Reaper, FL Studio)"; Types: full plugins custom
Name: "standalone"; Description: "Standalone app with the audition player (no DAW needed)"; Types: full

; Remove the README that earlier versions installed; the User Guide replaces it
[InstallDelete]
Type: files; Name: "{app}\README.pdf"
Type: files; Name: "{app}\README.txt"
Type: files; Name: "{group}\Ghost README.lnk"

[Files]
Source: "{#Artefacts}\VST3\Ghost.vst3\*"; DestDir: "{commoncf64}\VST3\Ghost.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Artefacts}\CLAP\Ghost.clap"; DestDir: "{commoncf64}\CLAP"; Components: clap; Flags: ignoreversion
Source: "{#Artefacts}\Standalone\Ghost.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion
Source: "..\docs\Ghost_User_Guide.pdf"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\docs\Ghost_User_Guide.txt"; DestDir: "{app}"; Flags: ignoreversion isreadme

[Icons]
Name: "{group}\Ghost"; Filename: "{app}\Ghost.exe"; Components: standalone
Name: "{group}\Ghost User Guide"; Filename: "{app}\Ghost_User_Guide.pdf"
Name: "{group}\Uninstall Ghost"; Filename: "{uninstallexe}"
