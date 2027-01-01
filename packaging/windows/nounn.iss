[Setup]
; This ID is permanent across upgrades.
AppId={{19A0FEDF-295C-4385-9E04-BA7E53BACAAC}
AppName=Nounn
AppVersion={#AppVersion}
AppPublisher=Nounn
PrivilegesRequired=lowest
DefaultDirName={localappdata}\Programs\Nounn
DisableProgramGroupPage=yes
SetupArchitecture=x64
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
UninstallFilesDir={app}\uninstall
UninstallDisplayIcon={app}\nounn.exe
SetupIconFile={#SourceDir}\nounn.ico
OutputBaseFilename=nounn-{#AppVersion}-windows-x64-setup
Compression=lzma2/ultra64
SolidCompression=yes
CloseApplications=yes
RestartApplications=no
#ifdef SignedEngineDir
SignedUninstaller=yes
SignedUninstallerDir={#SignedEngineDir}
#endif

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{userprograms}\Nounn"; Filename: "{app}\nounn.exe"; WorkingDir: "{app}"

[Code]
const
  UninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{19A0FEDF-295C-4385-9E04-BA7E53BACAAC}_is1';
  RunKey = 'Software\Microsoft\Windows\CurrentVersion\Run';

function StopNounn: Boolean;
var
  ProgramPath, Location: String;
  Code, Attempt: Integer;
  Probe: TFileStream;
begin
  ProgramPath := ExpandConstant('{app}\nounn.exe');
  Result := True;
  if not RegQueryStringValue(HKCU, UninstallKey, 'InstallLocation', Location) then Exit;
  if not SameText(RemoveBackslashUnlessRoot(Location), RemoveBackslashUnlessRoot(ExpandConstant('{app}'))) then Exit;
  if not FileExists(ProgramPath) then Exit;
  Result := False;
  if not Exec(ProgramPath, '--quit', '', SW_HIDE, ewWaitUntilTerminated, Code) then Exit;
  { Exit 1 means no resident. The executable remains locked until shutdown finishes. }
  if (Code <> 0) and (Code <> 1) then Exit;
  for Attempt := 1 to 100 do begin
    try
      Probe := TFileStream.Create(ProgramPath, fmOpenReadWrite or fmShareExclusive);
      Probe.Free;
      Result := True;
      Exit;
    except
      Sleep(100);
    end;
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';
  if not StopNounn then Result := 'Quit Nounn from the system tray and try again.';
end;

function InitializeUninstall: Boolean;
begin
  Result := StopNounn;
  if not Result and not UninstallSilent then
    MsgBox('Quit Nounn from the system tray and try again.', mbError, MB_OK);
end;

{ The Run key belongs to every program. Only the value that starts this copy goes, as login.c writes it. }
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Command: String;
begin
  if (CurUninstallStep = usUninstall) and RegQueryStringValue(HKCU, RunKey, 'Nounn', Command)
    and SameText(Command, ExpandConstant('"{app}\nounn.exe"')) then
    RegDeleteValue(HKCU, RunKey, 'Nounn');
end;
