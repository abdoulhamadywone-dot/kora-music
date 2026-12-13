; Diagnostic Musique EQ — Windows installer (Inno Setup 6)
; Build:  iscc /DAppVersion=1.0.0 /DPluginsDir=..\..\out\plugins /DStandaloneDir=..\..\out\standalone installer\windows\DiagnosticEQ.iss
;   PluginsDir must contain x64\DiagnosticEQ.vst3 and x86\DiagnosticEQ.vst3 (the single-file VST3 DLLs);
;   StandaloneDir must contain "Diagnostic Musique EQ.exe" (64-bit).

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef PluginsDir
  #define PluginsDir "..\..\out\plugins"
#endif
#ifndef StandaloneDir
  #define StandaloneDir "..\..\out\standalone"
#endif
; Single-file VST3 (the original VST3 layout): understood by every host, from Cubase 5 (2009) to today.
#define PluginFile "DiagnosticEQ.vst3"
#define AppExe "Diagnostic Musique EQ.exe"

[Setup]
AppId={{C4D018CD-7339-486C-B3A2-575C82C06879}
AppName=Diagnostic Musique EQ
AppVersion={#AppVersion}
AppVerName=Diagnostic Musique EQ {#AppVersion}
AppPublisher=KoraVox Audio
DefaultDirName={autopf}\KoraVox\Diagnostic Musique EQ
DefaultGroupName=Diagnostic Musique EQ
DisableProgramGroupPage=yes
OutputDir=..\..\dist
OutputBaseFilename=Diagnostic-Musique-EQ-{#AppVersion}-Windows-Setup
Compression=lzma2/max
SolidCompression=yes
; runs on 32-bit and 64-bit Windows; on 64-bit Windows both plugin versions are installed
ArchitecturesAllowed=x86compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
WizardStyle=modern
; Updates: Cubase keeps the plugin file open, so let Windows' Restart Manager offer to close it
CloseApplications=yes
CloseApplicationsFilter=*.exe,*.dll,*.vst3
RestartApplications=no
LicenseFile=..\..\LICENSE
InfoBeforeFile=..\..\installer\windows\readme-install.txt
UninstallDisplayName=Diagnostic Musique EQ (VST3)
VersionInfoVersion={#AppVersion}

[Languages]
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[Types]
Name: "full"; Description: "Installation complète (VST3 32 et 64 bits + application autonome)"
Name: "vst3"; Description: "Plugin VST3 seulement (32 et 64 bits)"
Name: "custom"; Description: "Personnalisée"; Flags: iscustom

[Components]
Name: "vst3"; Description: "Plugin VST3 32 et 64 bits (Cubase 5 et plus récents, Nuendo, FL Studio, Studio One, Ableton, Reaper...)"; Types: full vst3 custom; Flags: fixed
Name: "standalone"; Description: "Application autonome (sans DAW)"; Types: full

[Files]
; 64-bit VST3 -> C:\Program Files\Common Files\VST3 (scanned by 64-bit hosts)
Source: "{#PluginsDir}\x64\{#PluginFile}"; DestDir: "{commoncf}\VST3"; Components: vst3; Check: Is64BitInstallMode; Flags: ignoreversion restartreplace
; 32-bit VST3 -> C:\Program Files (x86)\Common Files\VST3 (scanned by 32-bit hosts, e.g. Cubase 5 32 bits)
Source: "{#PluginsDir}\x86\{#PluginFile}"; DestDir: "{commoncf32}\VST3"; Components: vst3; Flags: ignoreversion restartreplace
Source: "{#StandaloneDir}\{#AppExe}"; DestDir: "{app}"; Components: standalone; Check: Is64BitInstallMode; Flags: ignoreversion
Source: "..\..\docs\GUIDE.md"; DestDir: "{app}"; DestName: "Guide Diagnostic Musique EQ.txt"; Flags: ignoreversion
Source: "..\..\LICENSE"; DestDir: "{app}"; DestName: "Licence.txt"; Flags: ignoreversion

[Icons]
Name: "{group}\Diagnostic Musique EQ"; Filename: "{app}\{#AppExe}"; Components: standalone; Check: Is64BitInstallMode
Name: "{group}\Guide Diagnostic Musique EQ"; Filename: "{app}\Guide Diagnostic Musique EQ.txt"
Name: "{group}\Désinstaller Diagnostic Musique EQ"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\Guide Diagnostic Musique EQ.txt"; Description: "Lire le guide d'utilisation"; Flags: postinstall shellexec skipifsilent unchecked
