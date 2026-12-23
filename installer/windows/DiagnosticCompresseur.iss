; Potal — Windows installer (Inno Setup 6)
; Build:  iscc /DAppVersion=2.0.0 /DPluginsDir=..\..\out\plugins /DStandaloneDir=..\..\out\standalone installer\windows\DiagnosticCompresseur.iss
;   PluginsDir must contain x64\DiagnosticCompresseur.vst3 and x86\DiagnosticCompresseur.vst3 (the single-file VST3 DLLs);
;   StandaloneDir must contain "Potal.exe" (64-bit).

#ifndef AppVersion
  #define AppVersion "2.0.0"
#endif
#ifndef PluginsDir
  #define PluginsDir "..\..\out\plugins"
#endif
#ifndef StandaloneDir
  #define StandaloneDir "..\..\out\standalone"
#endif
; Single-file VST3 (the original VST3 layout): understood by every host, from Cubase 5 (2009) to today.
#define PluginFile "DiagnosticCompresseur.vst3"
#define AppExe "Potal.exe"

[Setup]
AppId={{2CD79D7D-A3B4-4384-989F-FC61E5E6C715}
AppName=Potal
AppVersion={#AppVersion}
AppVerName=Potal {#AppVersion}
AppPublisher=Diagnostic Music (Khus)
DefaultDirName={autopf}\Diagnostic Music\Compresseur
DefaultGroupName=Potal
DisableProgramGroupPage=yes
UsePreviousGroup=no
OutputDir=..\..\dist
OutputBaseFilename=Diagnostic-Musique-Compresseur-{#AppVersion}-Windows-Setup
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
SetupIconFile=..\..\assets\installer\compresseur.ico
UninstallDisplayIcon={app}\compresseur.ico
WizardImageFile=..\..\assets\installer\wizard_164.bmp,..\..\assets\installer\wizard_205.bmp,..\..\assets\installer\wizard_246.bmp,..\..\assets\installer\wizard_287.bmp,..\..\assets\installer\wizard_328.bmp,..\..\assets\installer\wizard_410.bmp
WizardSmallImageFile=..\..\assets\installer\small_55.bmp,..\..\assets\installer\small_64.bmp,..\..\assets\installer\small_69.bmp,..\..\assets\installer\small_83.bmp,..\..\assets\installer\small_92.bmp,..\..\assets\installer\small_110.bmp,..\..\assets\installer\small_119.bmp,..\..\assets\installer\small_138.bmp
WizardImageStretch=no
DisableWelcomePage=no
LicenseFile=..\..\LICENSE
InfoBeforeFile=..\..\installer\windows\readme-install.txt
UninstallDisplayName=Potal (VST3)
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
Name: "standalone"; Description: "Application autonome Potal (sans DAW)"; Types: full

[InstallDelete]
; version 1 was called "Diagnostic Musique Compresseur": its application, guide and shortcuts are replaced
Type: files; Name: "{app}\Diagnostic Musique Compresseur.exe"
Type: files; Name: "{app}\Guide Compresseur.txt"
Type: filesandordirs; Name: "{commonprograms}\Diagnostic Musique Compresseur"

[Files]
; 64-bit VST3 -> C:\Program Files\Common Files\VST3 (scanned by 64-bit hosts)
Source: "{#PluginsDir}\x64\{#PluginFile}"; DestDir: "{commoncf}\VST3"; Components: vst3; Check: Is64BitInstallMode; Flags: ignoreversion restartreplace
; 32-bit VST3 -> C:\Program Files (x86)\Common Files\VST3 (scanned by 32-bit hosts, e.g. Cubase 5 32 bits)
Source: "{#PluginsDir}\x86\{#PluginFile}"; DestDir: "{commoncf32}\VST3"; Components: vst3; Flags: ignoreversion restartreplace
Source: "{#StandaloneDir}\{#AppExe}"; DestDir: "{app}"; Components: standalone; Check: Is64BitInstallMode; Flags: ignoreversion
Source: "..\..\docs\GUIDE.md"; DestDir: "{app}"; DestName: "Guide Potal.txt"; Flags: ignoreversion
Source: "..\..\LICENSE"; DestDir: "{app}"; DestName: "Licence.txt"; Flags: ignoreversion
Source: "..\..\assets\installer\compresseur.ico"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\Potal"; Filename: "{app}\{#AppExe}"; Components: standalone; Check: Is64BitInstallMode
Name: "{group}\Guide Potal"; Filename: "{app}\Guide Potal.txt"
Name: "{group}\Désinstaller Potal"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\Guide Potal.txt"; Description: "Lire le guide d'utilisation"; Flags: postinstall shellexec skipifsilent unchecked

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
