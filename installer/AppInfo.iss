; Version, author and links of the installers, in their properties and in the
; installed applications of Windows. Included in the [Setup] section.

; The number of a file has no suffix: 1.2.0-beta gives 1.2.0
#define NumericVersion Pos("-", AppVersion) ? Copy(AppVersion, 1, Pos("-", AppVersion) - 1) : AppVersion
#define ProjectURL "https://github.com/Siegfried-Origin/ED-Screenshot-Studio"

AppVersion={#AppVersion}
AppPublisher=Siegfried Origin
AppPublisherURL={#ProjectURL}
AppSupportURL={#ProjectURL}/issues
AppUpdatesURL={#ProjectURL}/releases
AppCopyright=Copyright (c) 2026 Siegfried Origin
VersionInfoVersion={#NumericVersion}
VersionInfoTextVersion={#AppVersion}
VersionInfoProductTextVersion={#AppVersion}
