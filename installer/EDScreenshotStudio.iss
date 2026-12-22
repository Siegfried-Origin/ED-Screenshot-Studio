; Installer of the application, run by the one of Setup.iss:
;
;   cmake --install <build> --component Application --prefix dist
;   ISCC /DAppVersion=1.0.0 installer\EDScreenshotStudio.iss

#ifndef AppVersion
    #define AppVersion "0.0.0"
#endif

; Files to install, relative to this script
#ifndef SourceDir
    #define SourceDir "..\dist"
#endif

#ifndef PartsDir
    #define PartsDir "..\out\installer\parts"
#endif

; Identifies the application from one version to the next: never change it,
; except to try the installer
#ifndef StudioGuid
    #define StudioGuid "6B0D0B52-2C0E-4B6E-9C39-6A5C6F1B7E14"
#endif

#define AppName "ED Screenshot Studio"
#define AppExe  "EDScreenshotStudio.exe"

[Setup]
AppId={{{#StudioGuid}}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=Siegfried Origin
AppPublisherURL=https://github.com/Siegfried-Origin/ED-Screenshot-Studio

DefaultDirName={autopf}\{#AppName}
DefaultGroupName={#AppName}
DisableProgramGroupPage=yes
UninstallDisplayIcon={app}\{#AppExe}

; For the current user, without administrator rights. /ALLUSERS installs it for
; all of them.
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=commandline

ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0

; "Open with" of the images, see [Registry]
ChangesAssociations=yes

; The language is asked first, the one of Windows is selected by default
ShowLanguageDialog=yes
LanguageDetectionMethod=uilanguage

OutputDir={#PartsDir}
OutputBaseFilename=StudioSetup
SetupIconFile=..\src\resources\icon.ico
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes

[Languages]
; Named by the language codes of src/app/Translation.cpp, see [Registry]. The
; first one is used when the language of Windows is not in the list.
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"

[CustomMessages]
en.TiffImage=TIFF Image
fr.TiffImage=Image TIFF
en.ExrImage=OpenEXR Image
fr.ExrImage=Image OpenEXR

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; Tasks: desktopicon

[Registry]
; Language of the application, until another one is chosen in its menus
Root: HKA; Subkey: "Software\{#AppName}"; ValueType: string; ValueName: "Language"; ValueData: "{language}"; Flags: uninsdeletekey

; "Open with" of the TIFF and EXR images. The application is only added to the
; list: the one which opens these files by default stays the choice of the user.
; The extensions may belong to other applications: only our value is removed.
#define ProgId "EDScreenshotStudio"

Root: HKA; Subkey: "Software\Classes\{#ProgId}.tiff"; ValueType: string; ValueData: "{cm:TiffImage}"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\{#ProgId}.tiff\DefaultIcon"; ValueType: string; ValueData: "{app}\{#AppExe},0"
Root: HKA; Subkey: "Software\Classes\{#ProgId}.tiff\shell\open\command"; ValueType: string; ValueData: """{app}\{#AppExe}"" ""%1"""
Root: HKA; Subkey: "Software\Classes\{#ProgId}.exr"; ValueType: string; ValueData: "{cm:ExrImage}"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\{#ProgId}.exr\DefaultIcon"; ValueType: string; ValueData: "{app}\{#AppExe},0"
Root: HKA; Subkey: "Software\Classes\{#ProgId}.exr\shell\open\command"; ValueType: string; ValueData: """{app}\{#AppExe}"" ""%1"""

Root: HKA; Subkey: "Software\Classes\.tif\OpenWithProgids"; ValueType: string; ValueName: "{#ProgId}.tiff"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.tiff\OpenWithProgids"; ValueType: string; ValueName: "{#ProgId}.tiff"; ValueData: ""; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\.exr\OpenWithProgids"; ValueType: string; ValueName: "{#ProgId}.exr"; ValueData: ""; Flags: uninsdeletevalue

; Name and files of the application in "Choose another app"
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExe}"; ValueType: string; ValueName: "FriendlyAppName"; ValueData: "{#AppName}"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExe}\shell\open\command"; ValueType: string; ValueData: """{app}\{#AppExe}"" ""%1"""
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExe}\SupportedTypes"; ValueType: string; ValueName: ".tif"; ValueData: ""
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExe}\SupportedTypes"; ValueType: string; ValueName: ".tiff"; ValueData: ""
Root: HKA; Subkey: "Software\Classes\Applications\{#AppExe}\SupportedTypes"; ValueType: string; ValueName: ".exr"; ValueData: ""

; Settings > Default apps of Windows
Root: HKA; Subkey: "Software\{#AppName}\Capabilities"; ValueType: string; ValueName: "ApplicationName"; ValueData: "{#AppName}"
Root: HKA; Subkey: "Software\{#AppName}\Capabilities"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "{#AppName}"
Root: HKA; Subkey: "Software\{#AppName}\Capabilities\FileAssociations"; ValueType: string; ValueName: ".tif"; ValueData: "{#ProgId}.tiff"
Root: HKA; Subkey: "Software\{#AppName}\Capabilities\FileAssociations"; ValueType: string; ValueName: ".tiff"; ValueData: "{#ProgId}.tiff"
Root: HKA; Subkey: "Software\{#AppName}\Capabilities\FileAssociations"; ValueType: string; ValueName: ".exr"; ValueData: "{#ProgId}.exr"
Root: HKA; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "{#AppName}"; ValueData: "Software\{#AppName}\Capabilities"; Flags: uninsdeletevalue

[Run]
Filename: "{app}\{#AppExe}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent
