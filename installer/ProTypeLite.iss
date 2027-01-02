#define AppName "Pro Type Lite"
#define AppVersion "1.1.0"
#define AppExe "ProTypeLite.exe"

[Setup]
AppId=ProTypeLite
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher=obayrihan
DefaultDirName={localappdata}\Programs\Pro Type Lite
DefaultGroupName={#AppName}
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible or arm64
MinVersion=10.0.17763
UninstallDisplayIcon={app}\{#AppExe}
SetupIconFile=..\build\pro-type-lite.ico
OutputDir=..\dist
#ifdef SFProFile
OutputBaseFilename=ProTypeLite-Setup-SFPro
#else
OutputBaseFilename=ProTypeLite-Setup
#endif
Compression=lzma2
SolidCompression=yes

[Files]
Source: "..\dist\arm64\{#AppExe}"; DestDir: "{app}"; Check: IsArm64; Flags: ignoreversion
Source: "..\dist\x64\{#AppExe}"; DestDir: "{app}"; Check: not IsArm64; Flags: ignoreversion
Source: "..\assets\Inter\LICENSE.txt"; DestDir: "{app}"; DestName: "Inter-LICENSE.txt"; Flags: ignoreversion
Source: "..\assets\TitilliumWeb\OFL.txt"; DestDir: "{app}"; DestName: "TitilliumWeb-OFL.txt"; Flags: ignoreversion

#ifdef SFProFile
Source: "{#SFProFile}"; DestDir: "{app}"; DestName: "SF-Pro.ttf"; Flags: ignoreversion
#endif

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; Flags: unchecked

[Icons]
Name: "{autoprograms}\{#AppName}"; Filename: "{app}\{#AppExe}"; WorkingDir: "{app}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExe}"; WorkingDir: "{app}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppExe}"; Description: "Open {#AppName}"; Flags: nowait postinstall skipifsilent unchecked

[Code]
const
  RunKey = 'Software\Microsoft\Windows\CurrentVersion\Run';
  StartupValue = 'Cosynapse';

procedure CurUninstallStepChanged(Step: TUninstallStep);
var
  Command: String;
begin
  if Step = usUninstall then
  begin
    if RegQueryStringValue(HKCU, RunKey, StartupValue, Command) and
      (CompareText(Command, '"' + ExpandConstant('{app}\{#AppExe}') + '" --minimized') = 0) then
      RegDeleteValue(HKCU, RunKey, StartupValue);
  end;
end;
