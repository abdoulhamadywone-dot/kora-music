; KoraVox Harmonizer — Windows installer (Inno Setup 6)
; Build:  iscc /DAppVersion=1.2.0 /DPluginsDir=..\..\out\plugins /DStandaloneDir=..\..\out\standalone installer\windows\KoraVox.iss
;   PluginsDir must contain x64\KoraVox.vst3 and x86\KoraVox.vst3 (the single-file VST3 DLLs);
;   StandaloneDir must contain "KoraVox Harmonizer.exe" (64-bit).

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef PluginsDir
  #define PluginsDir "..\..\out\plugins"
#endif
#ifndef StandaloneDir
  #define StandaloneDir "..\..\out\standalone"
#endif
; Single-file VST3 (the original VST3 layout): understood by every host, from Cubase 5 (2009) to
; today. The bundle-folder layout of versions 1.0-1.1 is not recognised by old Cubase versions.
#define PluginFile "KoraVox.vst3"
#define OldBundle "KoraVox Harmonizer.vst3"

[Setup]
AppId={{6B1E2C0A-7A51-4C7E-9E4B-4B6F7261566F}
AppName=KoraVox Harmonizer
AppVersion={#AppVersion}
AppVerName=KoraVox Harmonizer {#AppVersion}
AppPublisher=Diagnostic Music (Khus)
DefaultDirName={autopf}\KoraVox
DefaultGroupName=KoraVox
DisableProgramGroupPage=yes
OutputDir=..\..\dist
OutputBaseFilename=KoraVox-Harmonizer-{#AppVersion}-Windows-Setup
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
SetupIconFile=..\..\assets\installer\koravox.ico
UninstallDisplayIcon={app}\koravox.ico
WizardImageFile=..\..\assets\installer\wizard_164.bmp,..\..\assets\installer\wizard_205.bmp,..\..\assets\installer\wizard_246.bmp,..\..\assets\installer\wizard_287.bmp,..\..\assets\installer\wizard_328.bmp,..\..\assets\installer\wizard_410.bmp
WizardSmallImageFile=..\..\assets\installer\small_55.bmp,..\..\assets\installer\small_64.bmp,..\..\assets\installer\small_69.bmp,..\..\assets\installer\small_83.bmp,..\..\assets\installer\small_92.bmp,..\..\assets\installer\small_110.bmp,..\..\assets\installer\small_119.bmp,..\..\assets\installer\small_138.bmp
WizardImageStretch=no
DisableWelcomePage=no
LicenseFile=..\..\LICENSE
InfoBeforeFile=..\..\installer\windows\readme-install.txt
UninstallDisplayName=KoraVox Harmonizer (VST3)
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
Name: "standalone"; Description: "Application autonome KoraVox (sans DAW)"; Types: full

[Files]
; 64-bit VST3 -> C:\Program Files\Common Files\VST3 (scanned by 64-bit hosts)
Source: "{#PluginsDir}\x64\{#PluginFile}"; DestDir: "{commoncf}\VST3"; Components: vst3; Check: Is64BitInstallMode; Flags: ignoreversion restartreplace
; 32-bit VST3 -> C:\Program Files (x86)\Common Files\VST3 (scanned by 32-bit hosts, e.g. Cubase 5 32 bits)
Source: "{#PluginsDir}\x86\{#PluginFile}"; DestDir: "{commoncf32}\VST3"; Components: vst3; Flags: ignoreversion restartreplace
Source: "{#StandaloneDir}\KoraVox Harmonizer.exe"; DestDir: "{app}"; Components: standalone; Check: Is64BitInstallMode; Flags: ignoreversion
Source: "..\..\docs\GUIDE.md"; DestDir: "{app}"; DestName: "Guide KoraVox.txt"; Flags: ignoreversion
Source: "..\..\LICENSE"; DestDir: "{app}"; DestName: "Licence.txt"; Flags: ignoreversion
Source: "..\..\assets\installer\koravox.ico"; DestDir: "{app}"; Flags: ignoreversion

[InstallDelete]
; versions 1.0-1.1 installed a bundle folder; remove it so hosts do not list KoraVox twice
Type: filesandordirs; Name: "{commoncf}\VST3\{#OldBundle}"

[Dirs]
Name: "{userdocs}\KoraVox\Presets"

[Icons]
Name: "{group}\KoraVox Harmonizer"; Filename: "{app}\KoraVox Harmonizer.exe"; Components: standalone; Check: Is64BitInstallMode
Name: "{group}\Guide KoraVox"; Filename: "{app}\Guide KoraVox.txt"
Name: "{group}\Désinstaller KoraVox"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\Guide KoraVox.txt"; Description: "Lire le guide d'utilisation"; Flags: postinstall shellexec skipifsilent unchecked

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf}\VST3\{#OldBundle}"

[Code]
// Cubase (or Nuendo) still running, seen or not: a Cubase blocked in the background keeps the plug-in file
// and prevents a new Cubase from opening until the computer restarts.
function HostStillRunning(): String;
var
  Locator, Wmi, List, Item: Variant;
begin
  Result := '';
  try
    Locator := CreateOleObject('WbemScripting.SWbemLocator');
    Wmi := Locator.ConnectServer('.', 'root\CIMV2');
    List := Wmi.ExecQuery('SELECT Name FROM Win32_Process WHERE Name LIKE ''Cubase%.exe'' OR Name LIKE ''Nuendo%.exe''');
    if List.Count > 0 then begin
      Item := List.ItemIndex(0);
      Result := Item.Name;
    end;
  except
    Result := '';
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Host: String;
  Answer, Code: Integer;
begin
  Result := '';
  if WizardSilent() then Exit;
  Host := HostStillRunning();
  while Host <> '' do begin
    Answer := MsgBox(Host + ' est encore en marche.' + #13#10#13#10
      + 'S''il est ouvert : enregistrez votre projet, fermez-le, puis cliquez sur Non pour vérifier de nouveau.' + #13#10#13#10
      + 'S''il n''est plus visible à l''écran, il est resté bloqué en arrière-plan : cliquez sur Oui pour le terminer. '
      + 'Il pourra ensuite se rouvrir sans redémarrer l''ordinateur.', mbConfirmation, MB_YESNOCANCEL or MB_DEFBUTTON2);
    if Answer = IDCANCEL then begin
      Result := 'Installation arrêtée : ' + Host + ' est encore en marche.';
      Exit;
    end;
    if Answer = IDYES then begin
      Exec(ExpandConstant('{sys}\taskkill.exe'), '/F /IM "' + Host + '"', '', SW_HIDE, ewWaitUntilTerminated, Code);
      Sleep(1500);
    end;
    Host := HostStillRunning();
  end;
end;
