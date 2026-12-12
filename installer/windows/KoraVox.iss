; KoraVox Harmonizer — Windows installer (Inno Setup 6)
; Build:  iscc /DAppVersion=1.0.0 /DBuildDir=..\..\build installer\windows\KoraVox.iss

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef BuildDir
  #define BuildDir "..\..\build"
#endif
#define Artefacts BuildDir + "\KoraVox_artefacts\Release"
#define PluginBundle "KoraVox Harmonizer.vst3"

[Setup]
AppId={{6B1E2C0A-7A51-4C7E-9E4B-4B6F7261566F}
AppName=KoraVox Harmonizer
AppVersion={#AppVersion}
AppVerName=KoraVox Harmonizer {#AppVersion}
AppPublisher=KoraVox Audio
DefaultDirName={autopf}\KoraVox
DefaultGroupName=KoraVox
DisableProgramGroupPage=yes
OutputDir=..\..\dist
OutputBaseFilename=KoraVox-Harmonizer-{#AppVersion}-Windows-Setup
Compression=lzma2/max
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
WizardStyle=modern
; Updates: Cubase keeps the plugin file open, so let Windows' Restart Manager offer to close it
CloseApplications=yes
CloseApplicationsFilter=*.exe,*.dll,*.vst3
RestartApplications=no
LicenseFile=..\..\LICENSE
InfoBeforeFile=..\..\installer\windows\readme-install.txt
UninstallDisplayName=KoraVox Harmonizer (VST3)
VersionInfoVersion={#AppVersion}

[Languages]
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[Types]
Name: "full"; Description: "Installation complète (VST3 + application autonome)"
Name: "vst3"; Description: "Plugin VST3 seulement"
Name: "custom"; Description: "Personnalisée"; Flags: iscustom

[Components]
Name: "vst3"; Description: "Plugin VST3 (Cubase, Nuendo, FL Studio, Studio One, Ableton, Reaper...)"; Types: full vst3 custom; Flags: fixed
Name: "standalone"; Description: "Application autonome KoraVox (sans DAW)"; Types: full

[Files]
; VST3 bundle -> C:\Program Files\Common Files\VST3  (the standard folder scanned by Cubase)
Source: "{#Artefacts}\VST3\{#PluginBundle}\*"; DestDir: "{commoncf64}\VST3\{#PluginBundle}"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs restartreplace
Source: "{#Artefacts}\Standalone\KoraVox Harmonizer.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion
Source: "..\..\docs\GUIDE.md"; DestDir: "{app}"; DestName: "Guide KoraVox.txt"; Flags: ignoreversion
Source: "..\..\LICENSE"; DestDir: "{app}"; DestName: "Licence.txt"; Flags: ignoreversion

[Dirs]
Name: "{userdocs}\KoraVox\Presets"

[Icons]
Name: "{group}\KoraVox Harmonizer"; Filename: "{app}\KoraVox Harmonizer.exe"; Components: standalone
Name: "{group}\Guide KoraVox"; Filename: "{app}\Guide KoraVox.txt"
Name: "{group}\Désinstaller KoraVox"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\Guide KoraVox.txt"; Description: "Lire le guide d'utilisation"; Flags: postinstall shellexec skipifsilent unchecked

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\{#PluginBundle}"
