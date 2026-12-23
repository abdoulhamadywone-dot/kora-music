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

// -------- the effects installed one by one before the pack
function OwnEntry(AppId, Name: String): String;
var
  K: String;
begin
  Result := '';
  K := 'Software\Microsoft\Windows\CurrentVersion\Uninstall\' + AppId + '_is1';
  if IsWin64 then
    if RegQueryStringValue(HKLM64, K, Name, Result) then Exit;
  if not RegQueryStringValue(HKLM32, K, Name, Result) then Result := '';
end;

function Part(var S: String): Integer;
var
  P: Integer;
begin
  P := Pos('.', S);
  if P = 0 then P := Length(S) + 1;
  Result := StrToIntDef(Copy(S, 1, P - 1), 0);
  Delete(S, 1, P);
end;

function NewerThan(A, B: String): Boolean;
var
  I, X, Y: Integer;
begin
  Result := False;
  for I := 1 to 3 do begin
    X := Part(A);
    Y := Part(B);
    if X <> Y then begin
      Result := X > Y;
      Exit;
    end;
  end;
end;

// False: a newer version of this effect is already there (updated by itself), it is left alone
function Fresh(Wanted: String): Boolean;
var
  I: Integer;
  Id, AppId, Version, Data, Have: String;
begin
  Result := True;
  for I := 0 to EffectCount - 1 do begin
    Effect(I, Id, AppId, Version, Data);
    if Id = Wanted then begin
      Have := OwnEntry(AppId, 'DisplayVersion');
      Result := (Have = '') or not NewerThan(Have, Version);
    end;
  end;
end;

// the separate installations are removed cleanly, by their own uninstaller, before the pack puts its files
procedure CurStepChanged(CurStep: TSetupStep);
var
  I, Code, Wait: Integer;
  Id, AppId, Version, Data, Cmd, Folder: String;
begin
  if CurStep <> ssInstall then Exit;
  for I := 0 to EffectCount - 1 do begin
    Effect(I, Id, AppId, Version, Data);
    if not WizardIsComponentSelected('fx\' + Id) then Continue;
    // texts of the interface that the user may have corrected: a copy is kept
    if (Data <> '') and DirExists(ExpandConstant('{commonappdata}\') + Data) then begin
      Folder := ExpandConstant('{commonappdata}\Diagnostic Music\Sauvegarde des textes\') + Id;
      ForceDirectories(Folder);
      Exec(ExpandConstant('{sys}\xcopy.exe'), '"' + ExpandConstant('{commonappdata}\') + Data + '\*.json" "' + Folder + '\" /Y /Q', '', SW_HIDE, ewWaitUntilTerminated, Code);
    end;
    Cmd := OwnEntry(AppId, 'UninstallString');
    if (Cmd <> '') and Fresh(Id) then begin
      WizardForm.StatusLabel.Caption := 'Retrait de l''ancienne installation : ' + Id + '...';
      Log('Removing the separate installation of ' + Id);
      Exec(RemoveQuotes(Cmd), '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART', '', SW_HIDE, ewWaitUntilTerminated, Code);
      Wait := 0;
      while (OwnEntry(AppId, 'UninstallString') <> '') and (Wait < 240) do begin
        Sleep(250);
        Wait := Wait + 1;
      end;
      Sleep(400);
    end;
  end;
end;
