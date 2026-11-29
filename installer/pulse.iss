; Pulse installer (Inno Setup 6), from 2.0: the C++ panel (pulse2\) and its sensors process
; Build: ISCC.exe pulse.iss
; Requires: dist\Pulse2.exe (pulse2\build.cmd) and dist\sensors\ (dotnet publish pulse2\sensors): see docs\INSTALLER.md
; MyAppVersion is a placeholder here: the release workflow writes the tag version into it
; Same AppId as Pulse 1.x: this Setup updates an installed 1.x in place (its files, tasks and autostart are taken away below)

#define MyAppName "Pulse"
; the release workflow rewrites the next line; /DMyAppVersion=... on the command line wins, for builds made by hand
#ifndef MyAppVersion
#define MyAppVersion "2.0.0"
#endif
#define MyAppPublisher "Pulse Contributors"
#define MyAppExeName "Pulse2.exe"
#define MySensorsExe "sensors\Pulse2.Sensors.exe"
; where the built files are, and where Setup is written: overridden on the command line to build outside the repository
#ifndef DistDir
  #define DistDir "..\dist"
#endif
; Only for trying the wizard next to an installed Pulse: another identity (AppId, names), no closing of the open panels, no
; look at what a Pulse 1.x left, and never a request for administrator rights (the sensors option then reports that it was
; not set up). Install it with /DIR= somewhere temporary
#ifdef SetupTest
  #define MyAppGuid "5E2C1F7A-9B1D-4C55-8F0E-0123456789AB"
  #define MyAppShown "Pulse (setup test)"
  #define AdminExtra " -NoElevate"
#else
  #define MyAppGuid "A8D7E0B0-3F4C-4D6E-9A2B-1C3D5E6F7A8B"
  #define MyAppShown MyAppName
  #define AdminExtra ""
#endif
#define MyAppId "{{" + MyAppGuid + "}"
; the autostart value: the same one the panel's tray menu sets (kRunKey in pulse2\src\main.cpp). Pulse 1.x used "Pulse"
#define MyRunValue "Pulse2"
; PawnIO, the driver LibreHardwareMonitor reads the CPU's MSRs through (temperature, power, core clocks). Not bundled: its
; releases come with no licence to redistribute them. Downloaded from its official release and checked against this SHA256,
; the one of winget's manifest (namazso.PawnIO); the setup is signed by namazso. Bump all three together
#define PawnIOVersion "2.2.0"
#define PawnIOUrl "https://github.com/namazso/PawnIO.Setup/releases/download/" + PawnIOVersion + "/PawnIO_setup.exe"
#define PawnIOSha256 "1f519a22e47187f70a1379a48ca604981c4fcf694f4e65b734aaa74a9fba3032"

[Setup]
AppId={#MyAppId}
AppName={#MyAppShown}
AppVersion={#MyAppVersion}
AppVerName={#MyAppShown} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL=https://github.com/caste9612/Pulse
AppSupportURL=https://github.com/caste9612/Pulse/issues
DefaultDirName={userpf}\{#MyAppName}
DefaultGroupName={#MyAppShown}
DisableProgramGroupPage=yes
LicenseFile=..\LICENSE
OutputDir=Output
OutputBaseFilename=Setup-Pulse-v{#MyAppVersion}
Compression=lzma2/ultra
SolidCompression=yes
WizardStyle=modern
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
UninstallDisplayIcon={app}\{#MyAppExeName}
MinVersion=10.0.17763

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[CustomMessages]
english.StartupTask=Start with Windows
english.SensorsTask=CPU temperature, power and program colours in the core bars (a small helper that starts with administrator rights at logon; needs the .NET 9 Runtime)
english.PawnIOTask=Install the PawnIO driver, which the helper reads the CPU through (downloaded from its official release)
english.PawnIODownloadFailed=The PawnIO driver could not be downloaded:%n%1%n%nPulse is installed without it: CPU temperature and power will read n/a. You can install PawnIO later with: winget install namazso.PawnIO
english.DesktopIconTask=Create desktop shortcut
english.OptionsGroup=Installation options:
english.DotNetMissing=The helper that reads the CPU's sensors needs the .NET 9 Runtime, which does not appear to be installed.%n%nYES opens its download page: install it when you like, the helper starts working at the next logon.%nNO goes on without opening it.%n%nEverything else in Pulse works without it.
english.AdminNeededForOld=Setup needs administrator rights once, to stop the previous version of Pulse and remove its scheduled tasks.%n%nNothing has been changed. Run Setup again and accept the request.
english.SensorsNotSetUp=The helper that reads the CPU's sensors was not set up:%n%n%1%nPulse is installed without it: CPU temperature and power will read n/a. Run Setup again to add it.

[Tasks]
Name: "startup"; Description: "{cm:StartupTask}"; GroupDescription: "{cm:OptionsGroup}"; Flags: unchecked
; the only option that asks for administrator rights (one request, see PrepareToInstall). The panel itself never runs elevated
Name: "sensors"; Description: "{cm:SensorsTask}"; GroupDescription: "{cm:OptionsGroup}"; Flags: unchecked
; under the sensors option: only the helper uses the driver. Ticked with its parent, offered only when PawnIO isn't installed yet
Name: "sensors\pawnio"; Description: "{cm:PawnIOTask}"; GroupDescription: "{cm:OptionsGroup}"; Check: not IsPawnIOInstalled
Name: "desktopicon"; Description: "{cm:DesktopIconTask}"; GroupDescription: "{cm:OptionsGroup}"; Flags: unchecked

[InstallDelete]
; What Pulse 1.x left in the folder: its exe (stopped in PrepareToInstall) and the libraries next to it. Pulse 2 keeps no DLL here
Type: files; Name: "{app}\Pulse.exe"
Type: files; Name: "{app}\Pulse.pdb"
Type: files; Name: "{app}\*.dll"

[Files]
; First, so that PrepareToInstall takes them out of the archive without unpacking the rest: the administrator part and the
; template of the sensors task, used before the files are copied. Below they are also installed, for the uninstaller
Source: "admin.ps1"; Flags: dontcopy
Source: "task-sensors.xml"; Flags: dontcopy
Source: "{#DistDir}\Pulse2.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#DistDir}\sensors\*"; DestDir: "{app}\sensors"; Flags: ignoreversion recursesubdirs
Source: "..\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\licenses\*"; DestDir: "{app}\licenses"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\docs\HARDWARE-SUPPORT.md"; DestDir: "{app}\docs"; Flags: ignoreversion
Source: "admin.ps1"; DestDir: "{app}\install"; Flags: ignoreversion
Source: "task-sensors.xml"; DestDir: "{app}\install"; Flags: ignoreversion

[Icons]
Name: "{group}\{#MyAppShown}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\{cm:UninstallProgram,{#MyAppShown}}"; Filename: "{uninstallexe}"
Name: "{userdesktop}\{#MyAppShown}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Registry]
; Autostart of the panel, as a normal user. Written only when ticked and never taken away by an update: the tray menu sets the
; same value, and an update without the tick would undo the user's choice. The uninstaller removes it (CurUninstallStepChanged)
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "{#MyRunValue}"; ValueData: """{app}\{#MyAppExeName}"""; Tasks: startup
#ifndef SetupTest
; the autostart of Pulse 1.x pointed at the exe that is gone
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: none; ValueName: "Pulse"; Flags: deletevalue
#endif

[Run]
; Launch the panel at the end, as the user who installs (never elevated). Three seconds later it asks Windows to run the sensors
; task, registered before the files were copied
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#MyAppName}}"; Flags: nowait postinstall skipifsilent

[Code]
const
  UninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{' + '{#MyAppGuid}' + '}_is1';
  RunKey = 'Software\Microsoft\Windows\CurrentVersion\Run';

var
  DownloadPage: TDownloadWizardPage;
  PawnIOReady: Boolean;
  TasksPreset: Boolean;

// PawnIO is installed when its uninstall entry is there: LibreHardwareMonitor looks for it in the same place
function IsPawnIOInstalled: Boolean;
begin
  Result := RegKeyExists(HKLM64, 'SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\PawnIO');
end;

function OnDownloadProgress(const Url, FileName: String; const Progress, ProgressMax: Int64): Boolean;
begin
  Result := True;
end;

procedure InitializeWizard;
begin
  DownloadPage := CreateDownloadPage(SetupMessage(msgWizardPreparing), SetupMessage(msgPreparingDesc), @OnDownloadProgress);
end;

// The open panels are asked to close as from their own menu (they save their position and take their icon out of the tray).
// The panel never runs elevated, so Setup can always reach it. Not in the test build, which must leave the real one alone
procedure ClosePanels;
var
  Wnd: HWND;
  I: Integer;
begin
#ifndef SetupTest
  for I := 1 to 50 do
  begin
    Wnd := FindWindowByClassName('Pulse2');
    if Wnd = 0 then
      Break;
    PostMessage(Wnd, 16, 0, 0);  // WM_CLOSE
    Sleep(100);
  end;
#endif
end;

// An installed Pulse 1.x that started with administrator rights: its place is taken by the sensors option, and by the plain
// autostart for the panel
function HadOldAdminStart: Boolean;
var
  Chosen: String;
begin
  Result := False;
  if RegQueryStringValue(HKCU, UninstallKey, 'Inno Setup: Selected Tasks', Chosen) or
     RegQueryStringValue(HKLM, UninstallKey, 'Inno Setup: Selected Tasks', Chosen) then
    Result := Pos('startup_admin', Chosen) > 0;
end;

// the options given on the command line are the ones that count
function TasksGivenOnCommandLine: Boolean;
var
  Tail: String;
begin
  Tail := Uppercase(GetCmdTail);
  Result := (Pos('/TASKS=', Tail) > 0) or (Pos('/MERGETASKS=', Tail) > 0);
end;

// Shown the options page for the first time, an update of such a Pulse 1.x has the two options ticked that give back what it
// had. Not in a silent install, and not over options given on the command line: there nobody sees what gets ticked
procedure CurPageChanged(CurPageID: Integer);
begin
  if (CurPageID <> wpSelectTasks) or TasksPreset then
    Exit;
  TasksPreset := True;
  if HadOldAdminStart and not WizardSilent and not TasksGivenOnCommandLine then
  begin
    WizardSelectTasks('startup,sensors');
    if not IsPawnIOInstalled then
      WizardSelectTasks('sensors\pawnio');
  end;
end;

// the sensors helper is a .NET program; the panel is not
function IsDotNet9Installed: Boolean;
var
  ResultCode: Integer;
  TempFile: String;
  Output: AnsiString;
begin
  Result := False;
  TempFile := ExpandConstant('{tmp}\dotnet-list.txt');
  if Exec('powershell.exe', '-NoProfile -Command "& {dotnet --list-runtimes 2>$null | Out-File -Encoding ASCII ''' + TempFile + '''}"', '', SW_HIDE, ewWaitUntilTerminated, ResultCode) then
    if LoadStringFromFile(TempFile, Output) then
      Result := Pos('Microsoft.NETCore.App 9.', Output) > 0;
end;

// On the options page: the sensors helper without the .NET 9 Runtime is said at once, and nothing is refused: the panel works
// without the helper, and the helper starts working once the runtime is there.
// On the Ready page: with the PawnIO option its setup is downloaded into {tmp} and checked against its SHA256. A failed
// download doesn't stop the installation: a message says so and how to install PawnIO later. Aborted by the user, the wizard
// stays on the Ready page, where the option can be unticked
function NextButtonClick(CurPageID: Integer): Boolean;
var
  ErrorCode: Integer;
begin
  Result := True;
  if (CurPageID = wpSelectTasks) and WizardIsTaskSelected('sensors') and not IsDotNet9Installed then
    if SuppressibleMsgBox(CustomMessage('DotNetMissing'), mbConfirmation, MB_YESNO, IDNO) = IDYES then
      ShellExec('open', 'https://dotnet.microsoft.com/download/dotnet/9.0', '', '', SW_SHOW, ewNoWait, ErrorCode);
  if (CurPageID <> wpReady) or not WizardIsTaskSelected('sensors\pawnio') then
    Exit;
  DownloadPage.Clear;
  DownloadPage.Add('{#PawnIOUrl}', 'PawnIO_setup.exe', '{#PawnIOSha256}');
  DownloadPage.Show;
  try
    try
      DownloadPage.Download;
      PawnIOReady := True;
    except
      if DownloadPage.AbortedByUser then
        Result := False
      else
        SuppressibleMsgBox(FmtMessage(CustomMessage('PawnIODownloadFailed'), [GetExceptionMessage]), mbError, MB_OK, IDOK);
    end;
  finally
    DownloadPage.Hide;
  end;
end;

// Before the files are copied: the open panels are closed, then admin.ps1 does in one call, with one request for administrator
// rights (none when there is nothing for an administrator to do), what needs them: stopping a Pulse 1.x and a sensors helper
// that run elevated, removing the two scheduled tasks of Pulse 1.x, registering or removing the sensors task, installing
// PawnIO. Its log says how it went:
//   - a Pulse 1.x that is still there because the request was refused stops the installation, with nothing changed: its task
//     would go on starting the old program at logon;
//   - anything else that failed leaves Pulse installed without the sensors helper, and says so
function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Params, LogFile, Status, Old, Detail: String;
  Lines: TArrayOfString;
  ResultCode, I: Integer;
begin
  Result := '';
  ClosePanels;
  ExtractTemporaryFile('admin.ps1');
  ExtractTemporaryFile('task-sensors.xml');
  LogFile := ExpandConstant('{tmp}\admin.log');
  Params := '-NoProfile -ExecutionPolicy Bypass -File "' + ExpandConstant('{tmp}\admin.ps1') + '" -Dir "' + ExpandConstant('{app}') + '" -Log "' + LogFile + '"{#AdminExtra}';
  if WizardIsTaskSelected('sensors') then
    Params := Params + ' -Register -Template "' + ExpandConstant('{tmp}\task-sensors.xml') + '" -Exe "' + ExpandConstant('{app}\{#MySensorsExe}') + '"'
  else
    Params := Params + ' -Remove';
  if WizardIsTaskSelected('sensors\pawnio') and PawnIOReady then
    Params := Params + ' -PawnIO "' + ExpandConstant('{tmp}\PawnIO_setup.exe') + '"';
  Exec('powershell.exe', Params, '', SW_HIDE, ewWaitUntilTerminated, ResultCode);

  Status := '';
  Old := '';
  Detail := '';
  if LoadStringsFromFile(LogFile, Lines) then
  begin
    if GetArrayLength(Lines) > 0 then
      Status := Trim(Lines[0]);
    if GetArrayLength(Lines) > 1 then
      Old := Trim(Lines[1]);
    for I := 2 to GetArrayLength(Lines) - 1 do
      Detail := Detail + Lines[I] + #13#10;
  end;
  Log('admin.ps1: ' + Status + ' ' + Old + ' ' + Detail);
  if Status = 'ok' then
    Exit;
  if Old = 'v1=1' then
  begin
    Result := CustomMessage('AdminNeededForOld');
    Exit;
  end;
  if WizardIsTaskSelected('sensors') then
    SuppressibleMsgBox(FmtMessage(CustomMessage('SensorsNotSetUp'), [Detail]), mbError, MB_OK, IDOK);
end;

// Uninstalling: the panel is closed, the sensors helper stopped and its task removed (admin.ps1 again: one request for
// administrator rights, and only if the task or the helper is there), and the autostart value goes, whoever set it. Settings
// (%APPDATA%\Pulse2) stay, so a reinstall finds them, and so does PawnIO, which other programs use too
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  ResultCode: Integer;
begin
  if CurUninstallStep <> usUninstall then
    Exit;
  ClosePanels;
  Exec('powershell.exe', '-NoProfile -ExecutionPolicy Bypass -File "' + ExpandConstant('{app}\install\admin.ps1') + '" -Dir "' + ExpandConstant('{app}') + '" -Remove{#AdminExtra}',
       '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
#ifndef SetupTest
  RegDeleteValue(HKCU, RunKey, '{#MyRunValue}');
#endif
end;
