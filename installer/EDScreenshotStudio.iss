; Windows installer, built with Inno Setup 6:
;
;   cmake --install <build> --component Application --prefix dist
;   ISCC /DAppVersion=1.0.0 installer\EDScreenshotStudio.iss
;
; The installer is written in out\installer.

#ifndef AppVersion
    #define AppVersion "0.0.0"
#endif

; Files to install, relative to this script
#ifndef SourceDir
    #define SourceDir "..\dist"
#endif

#define AppName "ED Screenshot Studio"
#define AppExe  "EDScreenshotStudio.exe"

[Setup]
; Identifies the application from one version to the next: never change it
AppId={{6B0D0B52-2C0E-4B6E-9C39-6A5C6F1B7E14}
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

; The language is asked first, the one of Windows is selected by default
ShowLanguageDialog=yes
LanguageDetectionMethod=uilanguage

OutputDir=..\out\installer
OutputBaseFilename=ED-Screenshot-Studio-{#AppVersion}-Setup
SetupIconFile=..\src\resources\icon.ico
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes

[Languages]
; Named by the language codes of src/app/Translation.cpp, see [Registry]. The
; first one is used when the language of Windows is not in the list.
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "fr"; MessagesFile: "compiler:Languages\French.isl"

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

[Run]
Filename: "{app}\{#AppExe}"; Description: "{cm:LaunchProgram,{#AppName}}"; Flags: nowait postinstall skipifsilent
