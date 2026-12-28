; Harvest Moon: Back to Nature - PC native: installer
; Build: sh build.sh release, then ISCC installer\harvest-moon.iss -> installer\Output\Harvest-Moon-Back-to-Nature-PC-Native-Setup.exe
; The player supplies their own copy of the game: the PlayStation disc image of Harvest Moon: Back to Nature (USA), .bin or .cue.
; Setup has the game copy it into its folder (hmbtn.exe --import, src/port/import.c).
; Silent install: ...-Setup.exe /VERYSILENT /GAMECOPY="C:\path\Harvest Moon - Back to Nature (USA).bin"

#define AppName "Harvest Moon Back to Nature - PC native"
#define AppVersion "1.0"

[Setup]
AppId={{8C0E5B0B-52F1-4C41-9A57-0B1C6E3C7D21}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=kingzmanh
DefaultDirName={autopf}\Harvest Moon Back to Nature - PC native
DefaultGroupName=Harvest Moon Back to Nature - PC native
; the game keeps its saves and settings in its own folder, so it is installed for the current user (a folder it can write to)
PrivilegesRequired=lowest
; a disc image behind a folder junction must be readable (setup runs without administrator rights)
RedirectionGuard=no
OutputBaseFilename=Harvest-Moon-Back-to-Nature-PC-Native-Setup
SetupIconFile=..\src\port\hmbtn.ico
UninstallDisplayIcon={app}\hmbtn.exe
Compression=lzma2/max
SolidCompression=yes
LZMANumBlockThreads=4
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
DisableProgramGroupPage=yes
; the disc is copied into the game folder
ExtraDiskSpaceRequired=213954384

[Tasks]
Name: desktopicon; Description: "Create a desktop shortcut"; GroupDescription: "Shortcuts:"

[Files]
Source: "..\build\release\hmbtn.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\release\SDL2.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\assets\*.hmc"; DestDir: "{app}\assets"; Flags: ignoreversion
Source: "..\assets\*.hml"; DestDir: "{app}\assets"; Flags: ignoreversion
Source: "..\assets\thunder.wav"; DestDir: "{app}\assets"; Flags: ignoreversion
Source: "..\assets\trees\*.hmt"; DestDir: "{app}\assets\trees"; Flags: ignoreversion
Source: "..\assets\trees\places.dat"; DestDir: "{app}\assets\trees"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\docs\SETTINGS.md"; DestDir: "{app}\docs"; Flags: ignoreversion

[Icons]
Name: "{group}\Harvest Moon Back to Nature"; Filename: "{app}\hmbtn.exe"
Name: "{group}\Read me"; Filename: "{app}\README.md"
Name: "{group}\Uninstall"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Harvest Moon Back to Nature"; Filename: "{app}\hmbtn.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\hmbtn.exe"; Description: "Play Harvest Moon: Back to Nature now"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
; copied from your disc; the saves (memcards) and settings (hmbtn.ini) are the player's and stay
Type: filesandordirs; Name: "{app}\disc"
Type: files; Name: "{app}\hmbtn.log"
Type: files; Name: "{app}\online_report.txt"
; the second window of co-op on one computer writes only its log and a copy of the settings there
Type: files; Name: "{app}\player2\hmbtn.log"
Type: files; Name: "{app}\player2\hmbtn.ini"
Type: dirifempty; Name: "{app}\player2\memcards"
Type: dirifempty; Name: "{app}\player2"

[Code]
var
  CopyPage: TInputFileWizardPage;

function InitializeSetup: Boolean;
begin
  Result := True;
  { a silent install must be told where the game is, or it stops here }
  if WizardSilent and not FileExists(ExpandConstant('{param:GAMECOPY|}')) then begin
    Log('Silent install needs /GAMECOPY= (the disc image).');
    Result := False;
  end;
end;

procedure InitializeWizard;
begin
  CopyPage := CreateInputFilePage(wpSelectDir,
    'Your copy of the game',
    'The game runs from your own PlayStation disc.',
    'Pick the disc image of Harvest Moon: Back to Nature (USA): the .bin, or the .cue with its .bin next to it.' + #13#10 +
    'Setup copies it into the game folder (about 200 MB), so the image is never needed again.');
  CopyPage.Add('Disc image:', 'PlayStation disc image (*.bin;*.cue)|*.bin;*.cue|All files|*.*', '.bin');
  CopyPage.Values[0] := ExpandConstant('{param:GAMECOPY|}');
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if (CurPageID = CopyPage.ID) and not FileExists(CopyPage.Values[0]) then begin
    MsgBox('Please pick your Harvest Moon: Back to Nature (USA) disc image (.bin or .cue).', mbError, MB_OK);
    Result := False;
  end;
end;

function ImportError(Code: Integer): String;
begin
  case Code of
    2: Result := 'That file could not be read as a PlayStation disc image.';
    3: Result := 'That is not the disc of Harvest Moon: Back to Nature (USA).';
    4: Result := 'The game folder could not be written (is the disk full?).';
    5: Result := 'The .bin that this .cue names is missing. Keep the two together.';
  else
    Result := 'The game could not be copied (error ' + IntToStr(Code) + ').';
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  Code: Integer;
  App: String;
begin
  if CurStep = ssPostInstall then begin
    App := ExpandConstant('{app}');
    Log('Game copy: [' + CopyPage.Values[0] + ']');
    WizardForm.StatusLabel.Caption := 'Copying your disc into the game folder...';
    if not Exec(App + '\hmbtn.exe', '--import "' + CopyPage.Values[0] + '"',
                App, SW_HIDE, ewWaitUntilTerminated, Code) then
      Code := -1;
    Log('Import result: ' + IntToStr(Code));
    if Code <> 0 then
      SuppressibleMsgBox(ImportError(Code) + #13#10 + '(details in hmbtn.log)' + #13#10 +
             'The game will ask for your disc again when it starts.', mbError, MB_OK, IDOK);
  end;
end;
