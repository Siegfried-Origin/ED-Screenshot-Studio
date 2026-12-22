; Installer of the ED Screenshot mod, run by the one of Setup.iss:
;
;   ISCC /DAppVersion=1.0.0 installer\EDScreenshot.iss
;
; It only adds EDScreenshot.addon64 to the folder of the game, given by /DIR, and
; the uninstaller only removes it. The other files of this folder may belong to
; EDHM, 3Dmigoto or ReShade: they are never changed, d3d11.dll and dxgi.dll
; included.

#ifndef AppVersion
    #define AppVersion "0.0.0"
#endif

; Folder of EDScreenshot.addon64, relative to this script
#ifndef ModDir
    #define ModDir "..\dist-mod"
#endif

#ifndef PartsDir
    #define PartsDir "..\out\installer\parts"
#endif

; Identifies the mod from one version to the next: never change it, except to
; try the installer. It is the one of the installers of EDScreenshot_v2.
#ifndef ModGuid
    #define ModGuid "D382BDD7-549E-4DF0-ABC1-0613AD916384"
#endif

; The folder of the game already has an uninstaller, the one of Frontier
#ifndef ModSupportDir
    #define ModSupportDir "{autopf}\ED Screenshot"
#endif

#define AppName "ED Screenshot"

[Setup]
AppId={{{#ModGuid}}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=Siegfried Origin
AppPublisherURL=https://github.com/Siegfried-Origin/ED-Screenshot-Studio
UninstallDisplayName={#AppName} - {cm:ModDescription}

DefaultDirName={code:DefaultGameFolder}
AppendDefaultDirName=no
UsePreviousAppDir=no
DirExistsWarning=no
DisableProgramGroupPage=yes
UninstallFilesDir={#ModSupportDir}

; Setup.iss asks for the administrator rights when the folder needs them
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=commandline

ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0

ShowLanguageDialog=yes
LanguageDetectionMethod=uilanguage

OutputDir={#PartsDir}
OutputBaseFilename=ModSetup
SetupIconFile=..\src\resources\icon.ico
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes

; The game is not closed by the installer
CloseApplications=no

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"

[CustomMessages]
en.ModDescription=HDR captures for Elite Dangerous
fr.ModDescription=captures HDR pour Elite Dangerous
en.NotGameFolder=This folder does not contain EliteDangerous64.exe:%n%1
fr.NotGameFolder=Ce dossier ne contient pas EliteDangerous64.exe :%n%1
en.GameRunning=Elite Dangerous is running. Close it, then try again.
fr.GameRunning=Elite Dangerous est en cours d'exécution. Fermez-le, puis réessayez.

[Files]
Source: "{#ModDir}\EDScreenshot.addon64"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\mod\LICENSE"; DestDir: "{#ModSupportDir}"; DestName: "LICENSE.txt"; Flags: ignoreversion
Source: "..\THIRD-PARTY-NOTICES.txt"; DestDir: "{#ModSupportDir}"; Flags: ignoreversion

[Code]
#include "GameFolder.iss"


function DefaultGameFolder(Param: String): String;
begin
  if GetArrayLength(GameFolders) = 0 then
    FindGame();

  if GetArrayLength(GameFolders) > 0 then
    Result := GameFolders[0]
  else
    Result := ExpandConstant('{sd}\');
end;


// Also called without the pages of the wizard
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Folder: String;
begin
  Folder := WizardDirValue();

  if not IsGameFolder(Folder) then
    Result := FmtMessage(CustomMessage('NotGameFolder'), [Folder])
  else if IsRunning(AddBackslash(Folder) + GameExe) then
    Result := CustomMessage('GameRunning')
  else
    Result := '';
end;


function InitializeUninstall(): Boolean;
begin
  Result := not IsRunning(ExpandConstant('{app}\') + GameExe);

  if not Result then
    SuppressibleMsgBox(CustomMessage('GameRunning'), mbError, MB_OK, IDOK);
end;
