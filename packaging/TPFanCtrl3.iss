; TPFanCtrl3 Inno Setup Installer Script
; Produces a silent-capable machine-wide installer compatible with winget.
; Silent switches: /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP-

#ifndef Version
  #define Version "3.1.0"
#endif

#ifndef Arch
  #define Arch "x64"
#endif

#ifndef SourceExe
  #define SourceExe "..\build\" + Arch + "\Release\TPFanCtrl3.exe"
#endif

#if Arch == "arm64"
  #define OutBase "TPFanCtrl3-" + Version + "-setup-arm64"
  #define AllowedArch "arm64"
#else
  #define OutBase "TPFanCtrl3-" + Version + "-setup"
  #define AllowedArch "x64compatible"
#endif

[Setup]
AppId={{7A4D8B91-3F52-491E-9A2B-1E3C5D7F8091}
AppName=TPFanCtrl3
AppVersion={#Version}
AppVerName=TPFanCtrl3 {#Version}
AppPublisher=TAHIR SIDDIQUE
AppPublisherURL=https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3
AppSupportURL=https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/issues
AppUpdatesURL=https://github.com/TAHIRSIDDIKI98/ThinkPad-Fan-Control-3/releases
DefaultDirName={autopf}\TPFanCtrl3
DefaultGroupName=TPFanCtrl3
AllowNoIcons=yes
LicenseFile=..\LICENSE
OutputDir=..\dist
OutputBaseFilename={#OutBase}
SetupIconFile=..\res\app.ico
UninstallDisplayIcon={app}\TPFanCtrl3.exe
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
PrivilegesRequired=admin
ArchitecturesAllowed={#AllowedArch}
ArchitecturesInstallIn64BitMode=x64compatible arm64
CloseApplications=yes
CloseApplicationsFilter=TPFanCtrl3.exe
RestartApplications=no
DisableWelcomePage=no
VersionInfoVersion={#Version}.0

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a &Desktop shortcut"; Flags: unchecked
Name: "autostart"; Description: "Start TPFanCtrl3 &automatically at Windows sign-in (Task Scheduler, no UAC prompt)"; Flags: unchecked
Name: "service"; Description: "Install headless &Windows Service (Session-0 background fan control)"; Flags: unchecked

[Files]
Source: "{#SourceExe}"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion
Source: "..\release-notes.md"; DestDir: "{app}"; DestName: "RELEASE-NOTES.md"; Flags: ignoreversion
Source: "..\packaging\Uninstall-TPFanCtrl3.ps1"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\TPFanCtrl3"; Filename: "{app}\TPFanCtrl3.exe"
Name: "{group}\Uninstall TPFanCtrl3"; Filename: "{uninstallexe}"
Name: "{autodesktop}\TPFanCtrl3"; Filename: "{app}\TPFanCtrl3.exe"; Tasks: desktopicon

[Run]
Filename: "schtasks.exe"; Parameters: "/Create /F /TN ""TPFanCtrl3"" /SC ONLOGON /RL HIGHEST /TR ""\""{app}\TPFanCtrl3.exe\"""""; StatusMsg: "Registering Windows sign-in auto-start task..."; Flags: runhidden waituntilterminated; Tasks: autostart
Filename: "{app}\TPFanCtrl3.exe"; Parameters: "-i -q"; StatusMsg: "Installing TPFanCtrl3 Windows service..."; Flags: runhidden waituntilterminated; Tasks: service
Filename: "{app}\TPFanCtrl3.exe"; Description: "Launch TPFanCtrl3 now"; Flags: nowait postinstall skipifsilent unchecked

[UninstallRun]
Filename: "{app}\TPFanCtrl3.exe"; Parameters: "-u -q"; Flags: runhidden waituntilterminated; RunOnceId: "RemoveService"
Filename: "schtasks.exe"; Parameters: "/Delete /F /TN ""TPFanCtrl3"""; Flags: runhidden waituntilterminated; RunOnceId: "RemoveAutoStart"

[Code]
procedure CurStepChanged(CurStep: TSetupStep);
var
  ResultCode: Integer;
begin
  if CurStep = ssInstall then
  begin
    // Stop active service cleanly so BIOS 0x80 control restores before overwriting TPFanCtrl3.exe.
    Exec('sc.exe', 'stop TPFanCtrl3', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
    Sleep(500);
  end;
end;

function InitializeUninstall(): Boolean;
var
  ResultCode: Integer;
begin
  Exec('sc.exe', 'stop TPFanCtrl3', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  Result := True;
end;
