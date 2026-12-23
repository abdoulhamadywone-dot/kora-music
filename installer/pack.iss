; Pack Diagnostic Music — every effect in one installer (Inno Setup 6). effects.iss is written by tools/pack.py.
; Build: iscc /DAppVersion=1.0.0 installer\pack.iss
#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif

[Setup]
AppId={{8E0B5E52-3C1F-4B7C-9D61-44474D5041434B}
AppName=Pack Diagnostic Music
AppVersion={#AppVersion}
AppVerName=Pack Diagnostic Music {#AppVersion}
AppPublisher=Diagnostic Music (Khus)
DefaultDirName={autopf}\Diagnostic Music\Pack
DisableDirPage=yes
DefaultGroupName=Diagnostic Music
DisableProgramGroupPage=yes
OutputDir=..\dist
OutputBaseFilename=Pack-Diagnostic-Music-{#AppVersion}-Windows-Setup
Compression=lzma2/ultra64
SolidCompression=yes
LZMAUseSeparateProcess=yes
ArchitecturesAllowed=x86compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
WizardStyle=modern
CloseApplications=yes
CloseApplicationsFilter=*.exe,*.dll,*.vst3
RestartApplications=no
SetupIconFile=assets\pack.ico
UninstallDisplayIcon={app}\pack.ico
UninstallDisplayName=Pack Diagnostic Music (10 effets VST3)
WizardImageFile=assets\wizard_164.bmp,assets\wizard_205.bmp,assets\wizard_246.bmp,assets\wizard_287.bmp,assets\wizard_328.bmp,assets\wizard_410.bmp
WizardSmallImageFile=assets\small_55.bmp,assets\small_64.bmp,assets\small_69.bmp,assets\small_83.bmp,assets\small_92.bmp,assets\small_110.bmp,assets\small_119.bmp,assets\small_138.bmp
WizardImageStretch=no
DisableWelcomePage=no
LicenseFile=..\LICENSE
InfoBeforeFile=readme-install.txt
VersionInfoVersion={#AppVersion}

[Languages]
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[Types]
Name: "full"; Description: "Tout installer (recommandé)"
Name: "vst3"; Description: "Les effets seulement, sans les applications autonomes"
Name: "custom"; Description: "Choisir les effets"; Flags: iscustom

[Components]
Name: "fx"; Description: "Effets VST3, 32 et 64 bits"; Types: full vst3 custom
Name: "apps"; Description: "Applications autonomes (ouvrir un effet sans logiciel de musique)"; Types: full

[InstallDelete]
; pieces left by an interrupted installation, and the old folder form of two effects
Type: files; Name: "{commoncf32}\VST3\is-*.tmp"
Type: files; Name: "{commoncf64}\VST3\is-*.tmp"; Check: Is64BitInstallMode

[Files]
Source: "assets\pack.ico"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\docs\Guide du pack.html"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "Licence.txt"; Flags: ignoreversion

[Icons]
Name: "{group}\Guide du pack"; Filename: "{app}\Guide du pack.html"
Name: "{group}\Désinstaller le pack"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\Guide du pack.html"; Description: "Ouvrir le guide du pack (chaînes d'effets pour la voix, le rap, les chœurs, le mastering)"; Flags: postinstall shellexec skipifsilent

#include "effects.iss"
#include "code.iss"
