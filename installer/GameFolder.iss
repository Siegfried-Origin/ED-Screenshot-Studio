// Folder of Elite Dangerous, for the installers of the mod: included in their
// [Code] section.
//
// TestStores replaces the stores of this computer by a folder, to try the
// installers without the game: Steam, Epic and Frontier are its subfolders.

const
  GameExe = 'EliteDangerous64.exe';
  ProductFolder = '\Products\elite-dangerous-odyssey-64';
  SteamGame = '359320';

  GENERIC_WRITE = $40000000;
  FILE_ADD_FILE = $2;
  FILE_SHARE_ALL = $7;
  OPEN_EXISTING = 3;
  FILE_FLAG_BACKUP_SEMANTICS = $02000000;
  INVALID_HANDLE = -1;
  ERROR_SHARING_VIOLATION = 32;

var
  GameFolders: TArrayOfString;


function CreateFile(FileName: String; Access, Share, Security, Creation, Flags, Template: Integer): Integer;
  external 'CreateFileW@kernel32.dll stdcall';

function CloseHandle(Handle: Integer): Boolean;
  external 'CloseHandle@kernel32.dll stdcall';


// The file of a running program cannot be opened to be written. It is not changed.
function IsRunning(FileName: String): Boolean;
var
  Handle: Integer;
begin
  Result := False;

  if FileExists(FileName) then begin
    Handle := CreateFile(FileName, GENERIC_WRITE, FILE_SHARE_ALL, 0, OPEN_EXISTING, 0, 0);

    if Handle = INVALID_HANDLE then
      Result := DLLGetLastError = ERROR_SHARING_VIOLATION
    else
      CloseHandle(Handle);
  end;
end;


// Right to add files to a folder, asked without adding any
function IsWritable(Folder: String): Boolean;
var
  Handle: Integer;
begin
  Handle := CreateFile(RemoveBackslashUnlessRoot(Folder), FILE_ADD_FILE, FILE_SHARE_ALL, 0, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, 0);
  Result := Handle <> INVALID_HANDLE;

  if Result then
    CloseHandle(Handle);
end;


function IsGameFolder(Folder: String): Boolean;
begin
  Result := (Folder <> '') and FileExists(AddBackslash(Folder) + GameExe);
end;


procedure AddGameFolder(Folder: String);
var
  I: Integer;
begin
  StringChangeEx(Folder, '/', '\', True);
  Folder := RemoveBackslashUnlessRoot(Folder);

  if not IsGameFolder(Folder) then
    Exit;

  for I := 0 to GetArrayLength(GameFolders) - 1 do
    if CompareText(GameFolders[I], Folder) = 0 then
      Exit;

  SetArrayLength(GameFolders, GetArrayLength(GameFolders) + 1);
  GameFolders[GetArrayLength(GameFolders) - 1] := Folder;
end;


// The stores write their files in UTF-8
function LoadText(FileName: String): String;
var
  Data: AnsiString;
begin
  Result := '';

  if LoadStringFromFile(FileName, Data) then
    Result := UTF8Decode(Data);
end;


// Next value of a key, "key" "value" (VDF) or "key": "value" (JSON), removed
// from the text with what comes before. Empty at the end.
function TakeValue(var Text: String; Key: String): String;
var
  Position: Integer;
begin
  Result := '';
  Position := Pos('"' + Key + '"', Text);

  if Position = 0 then begin
    Text := '';
    Exit;
  end;

  Delete(Text, 1, Position + Length(Key) + 1);
  Delete(Text, 1, Pos('"', Text));
  Position := Pos('"', Text);
  Result := Copy(Text, 1, Position - 1);
  Delete(Text, 1, Position);
  StringChangeEx(Result, '\\', '\', True);
end;


procedure FindSteamLibrary(Library: String);
var
  Manifest, Folder: String;
begin
  Manifest := LoadText(Library + '\steamapps\appmanifest_' + SteamGame + '.acf');
  Folder := TakeValue(Manifest, 'installdir');

  if Folder = '' then
    Folder := 'Elite Dangerous';

  AddGameFolder(Library + '\steamapps\common\' + Folder + ProductFolder);
end;


procedure FindSteam();
var
  Steam, Libraries, Library: String;
begin
#ifdef TestStores
  Steam := '{#TestStores}\Steam';
#else
  if not RegQueryStringValue(HKCU, 'Software\Valve\Steam', 'SteamPath', Steam) then
    if not RegQueryStringValue(HKLM32, 'Software\Valve\Steam', 'InstallPath', Steam) then
      Exit;
#endif

  FindSteamLibrary(Steam);
  Libraries := LoadText(Steam + '\steamapps\libraryfolders.vdf');
  Library := TakeValue(Libraries, 'path');

  while Library <> '' do begin
    FindSteamLibrary(Library);
    Library := TakeValue(Libraries, 'path');
  end;
end;


procedure FindEpic();
var
  Manifests, Manifest, Folder: String;
  FindRec: TFindRec;
begin
#ifdef TestStores
  Manifests := '{#TestStores}\Epic\';
#else
  Manifests := ExpandConstant('{commonappdata}\Epic\EpicGamesLauncher\Data\Manifests\');
#endif

  if FindFirst(Manifests + '*.item', FindRec) then
    try
      repeat
        Manifest := LoadText(Manifests + FindRec.Name);

        if Pos('Elite Dangerous', Manifest) > 0 then begin
          Folder := TakeValue(Manifest, 'InstallLocation');
          AddGameFolder(Folder + ProductFolder);
          AddGameFolder(Folder);
        end;
      until not FindNext(FindRec);
    finally
      FindClose(FindRec);
    end;
end;


// The launcher has the game in its folder, or the user chose another one
procedure FindFrontier();
#ifdef TestStores
begin
  AddGameFolder('{#TestStores}\Frontier' + ProductFolder);
end;
#else
var
  Key, Name, Folder: String;
  Keys: TArrayOfString;
  I: Integer;
begin
  AddGameFolder(ExpandConstant('{commonpf32}\Frontier\EDLaunch') + ProductFolder);
  AddGameFolder(ExpandConstant('{commonpf32}\Frontier') + ProductFolder);
  AddGameFolder(ExpandConstant('{localappdata}\Frontier_Developments') + ProductFolder);

  Key := 'Software\Microsoft\Windows\CurrentVersion\Uninstall';

  if RegGetSubkeyNames(HKLM32, Key, Keys) then
    for I := 0 to GetArrayLength(Keys) - 1 do
      if RegQueryStringValue(HKLM32, Key + '\' + Keys[I], 'DisplayName', Name) and
        (Pos('Elite Dangerous', Name) > 0) and
        RegQueryStringValue(HKLM32, Key + '\' + Keys[I], 'InstallLocation', Folder) then begin
        AddGameFolder(RemoveBackslash(Folder) + ProductFolder);
        AddGameFolder(RemoveBackslash(Folder) + '\EDLaunch' + ProductFolder);
      end;
end;
#endif


// Fills GameFolders
procedure FindGame();
begin
  FindSteam();
  FindEpic();
  FindFrontier();
end;
