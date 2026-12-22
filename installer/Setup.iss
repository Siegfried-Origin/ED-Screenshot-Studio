; Windows installer of the releases, built with Inno Setup 6: the ED Screenshot
; mod for the game, ED Screenshot Studio, or both.
;
;   ISCC /DAppVersion=1.0.0 installer\EDScreenshot.iss
;   ISCC /DAppVersion=1.0.0 installer\EDScreenshotStudio.iss
;   ISCC /DAppVersion=1.0.0 installer\Setup.iss
;
; It is written in out\installer. The first two are the installers of each
; program: this one only holds them and runs those chosen by the user, without
; their pages. Each program is then updated and uninstalled on its own.
;
; The mod needs ReShade, which is not included: when the game does not have it,
; the user is asked to download it from its web site. A ReShade already there, or
; the dxgi.dll of another program, is never changed.
;
; Without its pages (/SILENT, /VERYSILENT), the choices are given by:
;
;   /PARTS=mod,studio     Programs to install
;   /GAMEDIR="..."        Folder of EliteDangerous64.exe, found by default
;   /STUDIODIR="..."      Folder of ED Screenshot Studio
;   /RESHADE=yes          Download and install ReShade when it is missing
;
; The exit code is then 100 when a program could not be installed.

#ifndef AppVersion
    #define AppVersion "0.0.0"
#endif

#ifndef PartsDir
    #define PartsDir "..\out\installer\parts"
#endif

#ifndef SetupDir
    #define SetupDir "..\out\installer"
#endif

; Same as in the installers of the programs
#ifndef ModGuid
    #define ModGuid "D382BDD7-549E-4DF0-ABC1-0613AD916384"
#endif

#ifndef StudioGuid
    #define StudioGuid "6B0D0B52-2C0E-4B6E-9C39-6A5C6F1B7E14"
#endif

; Version of ReShade with the full add-on support, the oldest one for the mod.
; The file is checked before it runs: change its SHA-256 with its version.
#define ReShadeVersion "6.8.0"

#ifndef ReShadeUrl
    #define ReShadeUrl "https://reshade.me/downloads/ReShade_Setup_" + ReShadeVersion + "_Addon.exe"
#endif

#ifndef ReShadeSha256
    #define ReShadeSha256 "afe4c8f13048306307983b8b3d41d5bf00a86820440b0e57dea10950e1176445"
#endif

#define AppName   "ED Screenshot Studio"
#define StudioExe "EDScreenshotStudio.exe"

[Setup]
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=Siegfried Origin
AppPublisherURL=https://github.com/Siegfried-Origin/ED-Screenshot-Studio

; Each program has its own uninstaller
Uninstallable=no
CreateAppDir=no
DisableProgramGroupPage=yes

; The rights of an administrator are only asked for the mod, when the folder of
; the game needs them
PrivilegesRequired=lowest

ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0

; The language is asked first, the one of Windows is selected by default
ShowLanguageDialog=yes
LanguageDetectionMethod=uilanguage

OutputDir={#SetupDir}
OutputBaseFilename=ED-Screenshot-Studio-{#AppVersion}-Setup
SetupIconFile=..\src\resources\icon.ico
WizardStyle=modern

[Languages]
; Same names as in the installers of the programs
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"

[CustomMessages]
en.PartsTitle=Programs
fr.PartsTitle=Programmes
en.PartsDescription=What do you want to install?
fr.PartsDescription=Que voulez-vous installer ?
en.PartsText=Each program works without the other one, and is uninstalled on its own.
fr.PartsText=Chaque programme fonctionne sans l'autre et se désinstalle séparément.
en.ModPart=ED Screenshot, the mod which takes the HDR captures in Elite Dangerous
fr.ModPart=ED Screenshot, le mod qui prend les captures HDR dans Elite Dangerous
en.StudioPart=ED Screenshot Studio, the application which edits the captures
fr.StudioPart=ED Screenshot Studio, l'application qui retouche les captures
en.NoPart=Select at least one program.
fr.NoPart=Choisissez au moins un programme.

en.GameTitle=Elite Dangerous
fr.GameTitle=Elite Dangerous
en.GameDescription=Where is the game installed?
fr.GameDescription=Où le jeu est-il installé ?
en.GameFound=The mod is added to the folder of the game, which contains EliteDangerous64.exe:
fr.GameFound=Le mod est ajouté au dossier du jeu, qui contient EliteDangerous64.exe :
en.GameNotFound=Elite Dangerous was not found. Select the folder which contains EliteDangerous64.exe, for example ...\Elite Dangerous\Products\elite-dangerous-odyssey-64:
fr.GameNotFound=Elite Dangerous n'a pas été trouvé. Choisissez le dossier qui contient EliteDangerous64.exe, par exemple ...\Elite Dangerous\Products\elite-dangerous-odyssey-64 :
en.NotGameFolder=This folder does not contain EliteDangerous64.exe:%n%1
fr.NotGameFolder=Ce dossier ne contient pas EliteDangerous64.exe :%n%1
en.GameRunning=Elite Dangerous is running. Close it, then try again.
fr.GameRunning=Elite Dangerous est en cours d'exécution. Fermez-le, puis réessayez.
en.StudioRunning=ED Screenshot Studio is running. Close it, then try again.
fr.StudioRunning=ED Screenshot Studio est en cours d'exécution. Fermez-le, puis réessayez.

en.ReShadeDescription=The mod runs inside ReShade, a separate program.
fr.ReShadeDescription=Le mod fonctionne dans ReShade, un programme distinct.
en.ReShadeMissing=The game does not have ReShade yet. This installer can download ReShade {#ReShadeVersion} with full add-on support from its web site, reshade.me, and install it for Elite Dangerous.%n%nAccording to its author, this version of ReShade is meant for single-player games: the anti-cheat software of some multiplayer games may not accept it.
fr.ReShadeMissing=Le jeu n'a pas encore ReShade. Cet installeur peut télécharger ReShade {#ReShadeVersion}, avec la prise en charge complète des add-ons, depuis son site reshade.me, et l'installer pour Elite Dangerous.%n%nSelon son auteur, cette version de ReShade est destinée aux jeux solo : l'anti-triche de certains jeux multijoueurs peut la refuser.
en.ReShadeDownload=Download and install ReShade
fr.ReShadeDownload=Télécharger et installer ReShade
en.ReShadeLater=Do not install ReShade: the mod will not work until I do it myself
fr.ReShadeLater=Ne pas installer ReShade : le mod ne fonctionnera pas tant que je ne l'aurai pas fait
en.ReShadeOld=The ReShade of the game is older than the version {#ReShadeVersion} which the mod needs. It will not be changed: update it from its web site, with full add-on support.
fr.ReShadeOld=Le ReShade du jeu est plus ancien que la version {#ReShadeVersion} dont le mod a besoin. Il ne sera pas modifié : mettez-le à jour depuis son site, avec la prise en charge complète des add-ons.
en.ReShadeLimited=The ReShade of the game has a limited add-on support, which is not enough for the mod. It will not be changed: install the version with full add-on support from its web site.
fr.ReShadeLimited=Le ReShade du jeu ne prend en charge les add-ons que de façon limitée, ce qui ne suffit pas au mod. Il ne sera pas modifié : installez la version avec la prise en charge complète des add-ons depuis son site.
en.ReShadeForeign=The folder of the game has a dxgi.dll which is not the one of ReShade, probably from another mod. It will not be changed, and the mod will not work without ReShade.
fr.ReShadeForeign=Le dossier du jeu contient un dxgi.dll qui n'est pas celui de ReShade, sans doute d'un autre mod. Il ne sera pas modifié, et le mod ne fonctionnera pas sans ReShade.
en.ReShadeSite=Open reshade.me
fr.ReShadeSite=Ouvrir reshade.me
en.ReShadeDownloading=Downloading ReShade from reshade.me...
fr.ReShadeDownloading=Téléchargement de ReShade depuis reshade.me...
en.ReShadeAbsent=ReShade is not installed for the game: the mod needs the version {#ReShadeVersion} or later, with full add-on support, from https://reshade.me
fr.ReShadeAbsent=ReShade n'est pas installé pour le jeu : le mod a besoin de la version {#ReShadeVersion} ou plus récente, avec la prise en charge complète des add-ons, à télécharger sur https://reshade.me

en.StudioDirDescription=Where should ED Screenshot Studio be installed?
fr.StudioDirDescription=Où ED Screenshot Studio doit-il être installé ?
en.StudioDirText=The application is installed in this folder:
fr.StudioDirText=L'application est installée dans ce dossier :

en.Installing=Installing %1...
fr.Installing=Installation de %1...
en.Installed=%1 is installed.
fr.Installed=%1 est installé.
en.NotInstalled=%1 could not be installed (code %2).
fr.NotInstalled=%1 n'a pas pu être installé (code %2).
en.ModUsage=In the game, press F12 to take a capture, or Alt+F10 for a high resolution one. They are saved in the folder "ED Screenshot" of your pictures.
fr.ModUsage=Dans le jeu, appuyez sur F12 pour prendre une capture, ou sur Alt+F10 pour une capture en haute résolution. Elles sont enregistrées dans le dossier « ED Screenshot » de vos images.

[Files]
; Already compressed
Source: "{#PartsDir}\ModSetup.exe"; Flags: dontcopy nocompression
Source: "{#PartsDir}\StudioSetup.exe"; Flags: dontcopy nocompression

[Run]
Filename: "{code:StudioProgram}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent; Check: IsStudioInstalled

[Code]
#include "GameFolder.iss"

type
  TReShade = (rsFull, rsMissing, rsOld, rsLimited, rsForeign);

const
  PART_MOD = 0;
  PART_STUDIO = 1;

  EXIT_CODE_FAILURE = 100;
  EXIT_CODE_NOT_STARTED = -1;

  UninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\';

var
  PartsPage: TInputOptionWizardPage;
  GamePage: TWizardPage;
  GameText: TNewStaticText;
  GameCombo: TNewComboBox;
  ReShadePage: TInputOptionWizardPage;
  ReShadeWarningPage: TOutputMsgWizardPage;
  ReShadeSiteButton: TNewButton;
  StudioPage: TInputDirWizardPage;
  DesktopIconCheck: TNewCheckBox;
  DownloadPage: TDownloadWizardPage;

  ReShadeSetup: String;          // Downloaded file, empty without it
  ModCode, StudioCode: Integer;  // Exit codes of the installers, 0 when installed


// ---------- Choices ----------

function IsModChosen(): Boolean;
begin
  Result := PartsPage.Values[PART_MOD];
end;


function IsStudioChosen(): Boolean;
begin
  Result := PartsPage.Values[PART_STUDIO];
end;


function GameFolder(): String;
begin
  Result := RemoveBackslashUnlessRoot(Trim(GameCombo.Text));
end;


function StudioProgram(Param: String): String;
begin
  Result := AddBackslash(StudioPage.Values[0]) + '{#StudioExe}';
end;


function IsStudioInstalled(): Boolean;
begin
  Result := IsStudioChosen() and (StudioCode = 0);
end;


// ---------- ReShade ----------

// Text in UTF-16, as in the version of a DLL
function Wide(Text: String): String;
var
  I: Integer;
begin
  Result := '';

  for I := 1 to Length(Text) do
    Result := Result + Text[I] + #0;
end;


// Other programs may contain the name of ReShade: only the product name of the
// version of the DLL is looked at.
function ReadReShade(FileName: String; var Data: AnsiString): Boolean;
begin
  Result := LoadStringFromFile(FileName, Data) and
    (Pos(Wide('ProductName') + #0#0#0#0 + Wide('ReShade') + #0#0, Data) > 0);
end;


function FindReShade(): TReShade;
var
  FileName: String;
  Data: AnsiString;
  Version, NeededVersion: Int64;
begin
  FileName := AddBackslash(GameFolder()) + 'dxgi.dll';

  if not FileExists(FileName) then begin
    // ReShade also works under this name, which is more often the one of EDHM
    FileName := AddBackslash(GameFolder()) + 'd3d11.dll';

    if not ReadReShade(FileName, Data) then begin
      Result := rsMissing;
      Exit;
    end;
  end
  else if not ReadReShade(FileName, Data) then begin
    Result := rsForeign;
    Exit;
  end;

  // Message of its log, only in the version with the limited support
  if Pos('limited add-on functionality', Data) > 0 then
    Result := rsLimited
  else if not GetPackedVersion(FileName, Version) or not StrToVersion('{#ReShadeVersion}', NeededVersion) or
    (ComparePackedVersion(Version, NeededVersion) < 0) then
    Result := rsOld
  else
    Result := rsFull;
end;


function ReShadeWarning(ReShade: TReShade): String;
begin
  case ReShade of
    rsMissing: Result := CustomMessage('ReShadeAbsent');
    rsOld:     Result := CustomMessage('ReShadeOld');
    rsLimited: Result := CustomMessage('ReShadeLimited');
    rsForeign: Result := CustomMessage('ReShadeForeign');
  else
    Result := '';
  end;
end;


procedure OpenReShadeSite(Sender: TObject);
var
  Code: Integer;
begin
  ShellExec('open', 'https://reshade.me', '', '', SW_SHOWNORMAL, ewNoWait, Code);
end;


// ---------- Pages ----------

procedure BrowseGame(Sender: TObject);
var
  Folder: String;
begin
  Folder := GameFolder();

  if BrowseForFolder(CustomMessage('GameDescription'), Folder, False) then
    GameCombo.Text := Folder;
end;


procedure CreateGamePage();
var
  Button: TNewButton;
  I: Integer;
begin
  GamePage := CreateCustomPage(PartsPage.ID, CustomMessage('GameTitle'), CustomMessage('GameDescription'));

  GameText := TNewStaticText.Create(GamePage);
  GameText.Parent := GamePage.Surface;
  GameText.Width := GamePage.SurfaceWidth;
  GameText.Anchors := [akLeft, akTop, akRight];
  GameText.WordWrap := True;

  if GetArrayLength(GameFolders) > 0 then
    GameText.Caption := CustomMessage('GameFound')
  else
    GameText.Caption := CustomMessage('GameNotFound');

  GameText.AdjustHeight();

  Button := TNewButton.Create(GamePage);
  Button.Parent := GamePage.Surface;
  Button.Caption := SetupMessage(msgButtonWizardBrowse);
  Button.Width := WizardForm.CalculateButtonWidth([Button.Caption]);
  Button.Height := WizardForm.NextButton.Height;
  Button.Top := GameText.Top + GameText.Height + ScaleY(12);
  Button.Left := GamePage.SurfaceWidth - Button.Width;
  Button.Anchors := [akTop, akRight];
  Button.OnClick := @BrowseGame;

  GameCombo := TNewComboBox.Create(GamePage);
  GameCombo.Parent := GamePage.Surface;
  GameCombo.Style := csDropDown;
  GameCombo.Width := Button.Left - ScaleX(8);
  GameCombo.Top := Button.Top + (Button.Height - GameCombo.Height) div 2;
  GameCombo.Anchors := [akLeft, akTop, akRight];

  for I := 0 to GetArrayLength(GameFolders) - 1 do
    GameCombo.Items.Add(GameFolders[I]);

  if GetArrayLength(GameFolders) > 0 then
    GameCombo.ItemIndex := 0;
end;


procedure CreateReShadePages();
begin
  ReShadePage := CreateInputOptionPage(GamePage.ID, 'ReShade', CustomMessage('ReShadeDescription'),
    CustomMessage('ReShadeMissing'), True, False);
  ReShadePage.Add(CustomMessage('ReShadeDownload'));
  ReShadePage.Add(CustomMessage('ReShadeLater'));
  ReShadePage.SelectedValueIndex := 0;

  ReShadeWarningPage := CreateOutputMsgPage(ReShadePage.ID, 'ReShade', CustomMessage('ReShadeDescription'), ' ');

  ReShadeSiteButton := TNewButton.Create(ReShadeWarningPage);
  ReShadeSiteButton.Parent := ReShadeWarningPage.Surface;
  ReShadeSiteButton.Caption := CustomMessage('ReShadeSite');
  ReShadeSiteButton.Width := WizardForm.CalculateButtonWidth([ReShadeSiteButton.Caption]);
  ReShadeSiteButton.Height := WizardForm.NextButton.Height;
  ReShadeSiteButton.OnClick := @OpenReShadeSite;
end;


procedure CreateStudioPage();
var
  Folder: String;
begin
  StudioPage := CreateInputDirPage(ReShadeWarningPage.ID, '{#AppName}', CustomMessage('StudioDirDescription'),
    CustomMessage('StudioDirText'), False, '{#AppName}');
  StudioPage.Add('');

  // Updated where it is
  if not RegQueryStringValue(HKCU, UninstallKey + '{{#StudioGuid}}_is1', 'Inno Setup: App Path', Folder) then
    Folder := ExpandConstant('{autopf}\{#AppName}');

  StudioPage.Values[0] := Folder;

  DesktopIconCheck := TNewCheckBox.Create(StudioPage);
  DesktopIconCheck.Parent := StudioPage.Surface;
  DesktopIconCheck.Caption := CustomMessage('CreateDesktopIcon');
  DesktopIconCheck.Width := StudioPage.SurfaceWidth;
  DesktopIconCheck.Height := ScaleY(DesktopIconCheck.Height);
  DesktopIconCheck.Top := StudioPage.Edits[0].Top + StudioPage.Edits[0].Height + ScaleY(16);
end;


// Choices of the command line, see the top of this file
procedure ReadParameters();
var
  Parts: String;
begin
  Parts := Lowercase(ExpandConstant('{param:PARTS}'));

  if Parts <> '' then begin
    PartsPage.Values[PART_MOD] := Pos('mod', Parts) > 0;
    PartsPage.Values[PART_STUDIO] := Pos('studio', Parts) > 0;
  end;

  if ExpandConstant('{param:GAMEDIR}') <> '' then
    GameCombo.Text := ExpandConstant('{param:GAMEDIR}');

  if ExpandConstant('{param:STUDIODIR}') <> '' then
    StudioPage.Values[0] := ExpandConstant('{param:STUDIODIR}');

  // Nothing is downloaded without asking
  if WizardSilent() and (CompareText(ExpandConstant('{param:RESHADE}'), 'yes') <> 0) then
    ReShadePage.SelectedValueIndex := 1;
end;


procedure InitializeWizard();
begin
  ModCode := EXIT_CODE_NOT_STARTED;
  StudioCode := EXIT_CODE_NOT_STARTED;
  FindGame();

  PartsPage := CreateInputOptionPage(wpWelcome, CustomMessage('PartsTitle'), CustomMessage('PartsDescription'),
    CustomMessage('PartsText'), False, False);
  PartsPage.Add(CustomMessage('ModPart'));
  PartsPage.Add(CustomMessage('StudioPart'));
  PartsPage.Values[PART_MOD] := GetArrayLength(GameFolders) > 0;
  PartsPage.Values[PART_STUDIO] := True;

  CreateGamePage();
  CreateReShadePages();
  CreateStudioPage();
  DownloadPage := CreateDownloadPage('ReShade', CustomMessage('ReShadeDownloading'), nil);

  ReadParameters();
end;


function ShouldSkipPage(PageID: Integer): Boolean;
begin
  Result := False;

  if PageID = GamePage.ID then
    Result := not IsModChosen()
  else if PageID = ReShadePage.ID then
    Result := not IsModChosen() or (FindReShade() <> rsMissing)
  else if PageID = ReShadeWarningPage.ID then
    Result := not IsModChosen() or (FindReShade() in [rsMissing, rsFull])
  else if PageID = StudioPage.ID then
    Result := not IsStudioChosen();
end;


procedure CurPageChanged(CurPageID: Integer);
var
  Text: String;
begin
  if CurPageID = ReShadeWarningPage.ID then begin
    ReShadeWarningPage.MsgLabel.Caption := ReShadeWarning(FindReShade());
    ReShadeWarningPage.MsgLabel.AdjustHeight();
    ReShadeSiteButton.Top := ReShadeWarningPage.MsgLabel.Top + ReShadeWarningPage.MsgLabel.Height + ScaleY(12);
  end
  else if CurPageID = wpFinished then begin
    Text := '';

    if IsModChosen() then begin
      if ModCode = 0 then begin
        Text := FmtMessage(CustomMessage('Installed'), ['ED Screenshot']) + #13#10;

        if FindReShade() = rsFull then
          Text := Text + CustomMessage('ModUsage') + #13#10#13#10
        else
          Text := Text + ReShadeWarning(FindReShade()) + #13#10#13#10;
      end
      else
        Text := FmtMessage(CustomMessage('NotInstalled'), ['ED Screenshot', IntToStr(ModCode)]) + #13#10#13#10;
    end;

    if IsStudioChosen() then begin
      if StudioCode = 0 then
        Text := Text + FmtMessage(CustomMessage('Installed'), ['{#AppName}'])
      else
        Text := Text + FmtMessage(CustomMessage('NotInstalled'), ['{#AppName}', IntToStr(StudioCode)]);
    end;

    WizardForm.FinishedLabel.Caption := Text;
    WizardForm.FinishedLabel.AdjustHeight();

    // Below the text, which may be longer than the usual one
    if WizardForm.RunList.Visible then
      WizardForm.RunList.Top := WizardForm.FinishedLabel.Top + WizardForm.FinishedLabel.Height + ScaleY(12);
  end;
end;


function NextButtonClick(CurPageID: Integer): Boolean;
var
  Error: String;
begin
  Error := '';

  if (CurPageID = PartsPage.ID) and not IsModChosen() and not IsStudioChosen() then
    Error := CustomMessage('NoPart')
  else if (CurPageID = GamePage.ID) and not IsGameFolder(GameFolder()) then
    Error := FmtMessage(CustomMessage('NotGameFolder'), [GameFolder()]);

  Result := Error = '';

  if not Result then
    SuppressibleMsgBox(Error, mbError, MB_OK, IDOK);
end;


function UpdateReadyMemo(Space, NewLine, MemoUserInfoInfo, MemoDirInfo, MemoTypeInfo,
  MemoComponentsInfo, MemoGroupInfo, MemoTasksInfo: String): String;
begin
  Result := '';

  if IsModChosen() then begin
    Result := 'ED Screenshot' + NewLine + Space + GameFolder() + NewLine + NewLine;

    if FindReShade() = rsMissing then
      if ReShadePage.SelectedValueIndex = 0 then
        Result := Result + 'ReShade {#ReShadeVersion}' + NewLine + Space + '{#ReShadeUrl}' + NewLine + NewLine;
  end;

  if IsStudioChosen() then
    Result := Result + '{#AppName}' + NewLine + Space + StudioPage.Values[0];
end;


// ---------- Installation ----------

// The mod is installed anyway after a failure: ReShade may be added later.
procedure DownloadReShade();
begin
  DownloadPage.Clear;
  DownloadPage.Add('{#ReShadeUrl}', 'ReShade_Setup.exe', '{#ReShadeSha256}');
  DownloadPage.Show;

  try
    try
      DownloadPage.Download;
      ReShadeSetup := ExpandConstant('{tmp}\ReShade_Setup.exe');
    except
      Log('ReShade is not downloaded: ' + GetExceptionMessage());

      if not DownloadPage.AbortedByUser then
        SuppressibleMsgBox(GetExceptionMessage() + #13#10#13#10 + CustomMessage('ReShadeAbsent'), mbError, MB_OK, IDOK);
    end;
  finally
    DownloadPage.Hide;
  end;
end;


// Also called without the pages of the wizard
function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';

  if not IsModChosen() and not IsStudioChosen() then
    Result := CustomMessage('NoPart')
  else if IsModChosen() and not IsGameFolder(GameFolder()) then
    Result := FmtMessage(CustomMessage('NotGameFolder'), [GameFolder()])
  else if IsModChosen() and IsRunning(AddBackslash(GameFolder()) + GameExe) then
    Result := CustomMessage('GameRunning')
  else if IsStudioChosen() and IsRunning(StudioProgram('')) then
    Result := CustomMessage('StudioRunning')
  else if IsModChosen() and (ReShadeSetup = '') and (ReShadePage.SelectedValueIndex = 0) and (FindReShade() = rsMissing) then
    DownloadReShade();
end;


// Runs a program and waits for its end. Returns its exit code.
function RunProgram(FileName, Parameters: String; AsAdministrator: Boolean): Integer;
var
  Started: Boolean;
begin
  Log('Run ' + FileName + ' ' + Parameters);

  if AsAdministrator then
    Started := ShellExec('runas', FileName, Parameters, '', SW_SHOW, ewWaitUntilTerminated, Result)
  else
    Started := Exec(FileName, Parameters, '', SW_SHOW, ewWaitUntilTerminated, Result);

  // Result is then the error of Windows
  if not Started and (Result = 0) then
    Result := EXIT_CODE_NOT_STARTED;

  Log('Exit code ' + IntToStr(Result));
end;


function RunSetup(Name, SetupName, Folder, Parameters: String; AsAdministrator: Boolean): Integer;
begin
  WizardForm.StatusLabel.Caption := FmtMessage(CustomMessage('Installing'), [Name]);
  ExtractTemporaryFile(SetupName);

  Result := RunProgram(ExpandConstant('{tmp}\') + SetupName,
    '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /LANG=' + ActiveLanguage() + ' /DIR="' + Folder + '" ' + Parameters,
    AsAdministrator);
end;


procedure InstallMod();
var
  NeedsRights: Boolean;
  Parameters: String;
begin
  NeedsRights := not IsWritable(GameFolder());

  // A mod already installed for all the users is updated the same way
  if NeedsRights or RegKeyExists(HKLM64, UninstallKey + '{{#ModGuid}}_is1') then
    Parameters := '/ALLUSERS'
  else
    Parameters := '/CURRENTUSER';

  ModCode := RunSetup('ED Screenshot', 'ModSetup.exe', GameFolder(), Parameters, Parameters = '/ALLUSERS');

  // The setup of ReShade does not change a ReShade or another dxgi.dll either
  if (ModCode = 0) and (ReShadeSetup <> '') and (FindReShade() = rsMissing) then begin
    WizardForm.StatusLabel.Caption := FmtMessage(CustomMessage('Installing'), ['ReShade {#ReShadeVersion}']);
    RunProgram(ReShadeSetup, '--headless --api dxgi "' + AddBackslash(GameFolder()) + GameExe + '"', NeedsRights);
  end;
end;


procedure InstallStudio();
var
  Parameters: String;
begin
  Parameters := '/CURRENTUSER';

  if DesktopIconCheck.Checked then
    Parameters := Parameters + ' /MERGETASKS=desktopicon';

  StudioCode := RunSetup('{#AppName}', 'StudioSetup.exe', StudioPage.Values[0], Parameters, False);
end;


procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then begin
    if IsModChosen() then
      InstallMod();

    if IsStudioChosen() then
      InstallStudio();
  end;
end;


function GetCustomSetupExitCode(): Integer;
begin
  if (IsModChosen() and (ModCode <> 0)) or (IsStudioChosen() and (StudioCode <> 0)) then
    Result := EXIT_CODE_FAILURE
  else
    Result := 0;
end;
