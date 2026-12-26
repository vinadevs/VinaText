; VINATEXT INSTALLER (Inno Setup 6)
;
; Packs the portable folder made by tools/release/make_portable.py (dist\<version>\VinaText-Portable-<version>), so the
; installer and the portable zip always hold the same files. Build:
;   python tools/release/make_portable.py
;   "C:\Program Files (x86)\Inno Setup 6\ISCC.exe" installer\VinaTextInstaller.iss
; The setup program is written to dist\<version>\. tests/release/package_test.py checks this script, and installs and
; uninstalls the setup program in a temporary folder when Inno Setup is installed.

#define MyAppName "VinaText"
#ifndef MyAppVersion
  #define MyAppVersion "2.2"
#endif
#define MyAppPublisher "Vinadevs"
#define MyAppURL "https://vinatext.dev"
#ifndef SourceDir
  #define SourceDir "..\dist\" + MyAppVersion + "\VinaText-Portable-" + MyAppVersion
#endif

[Setup]
; The AppId identifies VinaText for upgrades and uninstall: never change it.
AppId={{97D8E29D-3293-406A-8BA5-B855E4880CE8}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
AppUpdatesURL={#MyAppURL}
VersionInfoVersion={#MyAppVersion}
; for everyone (Program Files, administrator) or for the current user only (no administrator): asked at start
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
; Windows 10 1607 or later, 64-bit
MinVersion=10.0.14393
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
LicenseFile=..\license\License-VinaText.txt
OutputDir=..\dist\{#MyAppVersion}
OutputBaseFilename=VinaText-Setup-x64-{#MyAppVersion}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
SetupIconFile={#SourceDir}\VinaText.ico
UninstallDisplayIcon={app}\VinaText.exe
UninstallDisplayName={#MyAppName} {#MyAppVersion}
; VinaText must not run while its files are replaced
CloseApplications=yes
RestartApplications=no

[Languages]
; the languages of VinaText. Setup proposes the language of Windows. It does not change the language of VinaText itself
; (Settings > Language), which the user keeps on an upgrade.
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "vietnamese"; MessagesFile: "compiler:Default.isl,languages\Vietnamese.isl"
Name: "chinesesimplified"; MessagesFile: "compiler:Default.isl,languages\ChineseSimplified.isl"
Name: "japanese"; MessagesFile: "compiler:Languages\Japanese.isl"
Name: "korean"; MessagesFile: "compiler:Languages\Korean.isl"
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "french"; MessagesFile: "compiler:Languages\French.isl"
Name: "german"; MessagesFile: "compiler:Languages\German.isl"
Name: "russian"; MessagesFile: "compiler:Languages\Russian.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\VinaText.exe"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\VinaText.exe"; Tasks: desktopicon

[Files]
; VinaText.exe, VinaTextCrashReporter.exe and crashpad_handler.exe stay side by side (crash reporting); the Visual C++
; and MFC runtime is in the folder (app-local). The portable folder never holds symbol files or AppData.
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs; Excludes: "*.pdb,*.ilk,*.exp,*.lib,*.iobj,*.ipdb,AppData\*"

[Run]
Filename: "{app}\VinaText.exe"; Description: "{cm:LaunchProgram,{#MyAppName}}"; Flags: nowait postinstall skipifsilent unchecked

; Settings, sessions and crash reports are kept on uninstall: they are the user's (%APPDATA%\VinaText,
; %LOCALAPPDATA%\VinaText).
