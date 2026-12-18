; Diagnostic Musique Deesser — Windows installer (Inno Setup 6)
; Build:  iscc /DAppVersion=1.0.0 /DPluginsDir=..\..\out\plugins /DStandaloneDir=..\..\out\standalone installer\windows\DiagnosticDeesser.iss
;   PluginsDir must contain x64\DiagnosticDeesser.vst3 and x86\DiagnosticDeesser.vst3 (the single-file VST3 DLLs);
;   StandaloneDir must contain "Diagnostic Musique Deesser.exe" (64-bit).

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
#define PluginFile "DiagnosticDeesser.vst3"
#define AppExe "Diagnostic Musique Deesser.exe"

[Setup]
AppId={{11353657-2E2B-4BCE-ADE5-03FDB8C57423}
AppName=Diagnostic Musique Deesser
AppVersion={#AppVersion}
AppVerName=Diagnostic Musique Deesser {#AppVersion}
AppPublisher=Diagnostic Music (Khus)
DefaultDirName={autopf}\Diagnostic Music\Deesser
DefaultGroupName=Diagnostic Musique Deesser
DisableProgramGroupPage=yes
OutputDir=..\..\dist
OutputBaseFilename=Diagnostic-Musique-Deesser-{#AppVersion}-Windows-Setup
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
; installer visuals: the icon of the downloaded Setup file, and the pictures of the installation wizard
SetupIconFile=..\..\assets\installer\deesser.ico
UninstallDisplayIcon={app}\deesser.ico
WizardImageFile=..\..\assets\installer\wizard_164.bmp,..\..\assets\installer\wizard_205.bmp,..\..\assets\installer\wizard_246.bmp,..\..\assets\installer\wizard_287.bmp,..\..\assets\installer\wizard_328.bmp,..\..\assets\installer\wizard_410.bmp
WizardSmallImageFile=..\..\assets\installer\small_55.bmp,..\..\assets\installer\small_64.bmp,..\..\assets\installer\small_69.bmp,..\..\assets\installer\small_83.bmp,..\..\assets\installer\small_92.bmp,..\..\assets\installer\small_110.bmp,..\..\assets\installer\small_119.bmp,..\..\assets\installer\small_138.bmp
WizardImageStretch=no
DisableWelcomePage=no
LicenseFile=..\..\LICENSE
InfoBeforeFile=..\..\installer\windows\readme-install.txt
UninstallDisplayName=Diagnostic Musique Deesser (VST3)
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
Name: "standalone"; Description: "Application autonome Deesser (sans DAW)"; Types: full

[Files]
; 64-bit VST3 -> C:\Program Files\Common Files\VST3 (scanned by 64-bit hosts)
Source: "{#PluginsDir}\x64\{#PluginFile}"; DestDir: "{commoncf}\VST3"; Components: vst3; Check: Is64BitInstallMode; Flags: ignoreversion restartreplace
; 32-bit VST3 -> C:\Program Files (x86)\Common Files\VST3 (scanned by 32-bit hosts, e.g. Cubase 5 32 bits)
Source: "{#PluginsDir}\x86\{#PluginFile}"; DestDir: "{commoncf32}\VST3"; Components: vst3; Flags: ignoreversion restartreplace
Source: "{#StandaloneDir}\{#AppExe}"; DestDir: "{app}"; Components: standalone; Check: Is64BitInstallMode; Flags: ignoreversion
Source: "..\..\docs\GUIDE.md"; DestDir: "{app}"; DestName: "Guide Deesser.txt"; Flags: ignoreversion
Source: "..\..\LICENSE"; DestDir: "{app}"; DestName: "Licence.txt"; Flags: ignoreversion
Source: "..\..\assets\installer\deesser.ico"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\Diagnostic Musique Deesser"; Filename: "{app}\{#AppExe}"; Components: standalone; Check: Is64BitInstallMode
Name: "{group}\Guide Deesser"; Filename: "{app}\Guide Deesser.txt"
Name: "{group}\Désinstaller le Deesser"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\Guide Deesser.txt"; Description: "Lire le guide d'utilisation"; Flags: postinstall shellexec skipifsilent unchecked
