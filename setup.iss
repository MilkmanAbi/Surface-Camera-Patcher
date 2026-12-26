; Surface Camera Patcher installer (Inno Setup 6). Build with build.bat first, then: ISCC setup.iss
#define AppVer GetStringFileInfo("build\SurfaceCameraPatcher.exe", "ProductVersion")
[Setup]
AppId={{5D0C2E7A-93B4-4F1D-8E66-2C7A1B9F4E08}
AppName=Surface Camera Patcher
AppVersion={#AppVer}
AppVerName=Surface Camera Patcher {#AppVer}
AppPublisher=MilkmanAbi
AppPublisherURL=https://github.com/MilkmanAbi/SurfaceLaptop8-Camera-Patcher
DefaultDirName={commonpf}\Surface Camera Patcher
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=arm64
ArchitecturesInstallIn64BitMode=arm64
MinVersion=10.0.22621
OutputDir=dist
OutputBaseFilename=SurfaceCameraPatcher-Setup-{#AppVer}-arm64
SetupIconFile=src\app.ico
UninstallDisplayIcon={app}\SurfaceCameraPatcher.exe
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
CloseApplications=no
RestartApplications=no
VersionInfoVersion={#AppVer}

[Tasks]
Name: autostart; Description: "Start when I sign in (recommended)"
Name: desktopicon; Description: "Put a shortcut on the desktop"; Flags: unchecked

[Files]
Source: "build\SurfaceCameraPatcher.exe"; DestName: "check.exe"; Flags: dontcopy
Source: "build\SurfaceCameraPatcher.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "assets\LICENSE-lucide.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "build\vcam.dll"; DestDir: "{app}"; Flags: ignoreversion
; last file: the [Run] entries come before ssPostInstall, so our own setup has to happen here
Source: "LICENSE"; DestDir: "{app}"; Flags: ignoreversion; AfterInstall: SetUpCamera

[Icons]
Name: "{commonprograms}\Surface Camera Patcher"; Filename: "{app}\SurfaceCameraPatcher.exe"
Name: "{commondesktop}\Surface Camera Patcher"; Filename: "{app}\SurfaceCameraPatcher.exe"; Tasks: desktopicon

[Run]
; as the signed-in user, never as administrator
Filename: "{app}\SurfaceCameraPatcher.exe"; Parameters: "/autostart"; Flags: runasoriginaluser waituntilterminated; Tasks: autostart; Check: Worked
Filename: "{app}\SurfaceCameraPatcher.exe"; Description: "Open Surface Camera Patcher"; Flags: runasoriginaluser postinstall nowait skipifsilent; Check: Worked
Filename: "{app}\SurfaceCameraPatcher.exe"; Parameters: "/tray"; Flags: runasoriginaluser nowait; Check: Worked and WizardSilent

[Code]
var
  Ready: Boolean;

function Worked(): Boolean;
begin
  Result := Ready;
end;

function RunApp(Exe, Args: String; var Text: String): Boolean;
var
  Code: Integer;
  Lines: TArrayOfString;
  LogFile: String;
begin
  LogFile := ExpandConstant('{tmp}\result.txt');
  DeleteFile(LogFile);
  Result := Exec(Exe, Args + ' "' + LogFile + '"', '', SW_HIDE, ewWaitUntilTerminated, Code) and (Code = 0);
  Text := '';
  if LoadStringsFromFile(LogFile, Lines) and (GetArrayLength(Lines) > 0) then Text := Lines[0];
end;

// ask the running app to close, and wait until it has
procedure CloseApp();
var
  I: Integer;
begin
  if FindWindowByClassName('SurfaceCameraPatcherTray') = 0 then Exit;
  PostMessage(FindWindowByClassName('SurfaceCameraPatcherTray'), $0010, 0, 0);
  for I := 1 to 80 do begin
    Sleep(100);
    if FindWindowByClassName('SurfaceCameraPatcherTray') = 0 then Break;
  end;
  Sleep(1200);
end;

function InitializeSetup(): Boolean;
var
  Why: String;
begin
  ExtractTemporaryFile('check.exe');
  Result := RunApp(ExpandConstant('{tmp}\check.exe'), '/check', Why);
  if not Result then begin
    if Why = '' then Why := 'This laptop could not be checked.';
    SuppressibleMsgBox(Why + #13#10#13#10 + 'Nothing was installed.', mbCriticalError, MB_OK, IDOK);
  end;
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
var
  Code: Integer;
begin
  CloseApp();
  Exec(ExpandConstant('{sys}\net.exe'), 'stop SurfaceCameraPatcher', '', SW_HIDE, ewWaitUntilTerminated, Code);
  Exec(ExpandConstant('{sys}\net.exe'), 'stop FrameServer /y', '', SW_HIDE, ewWaitUntilTerminated, Code);
  Result := '';
end;

procedure SetUpCamera();
var
  Why: String;
begin
  Ready := RunApp(ExpandConstant('{app}\SurfaceCameraPatcher.exe'), '/setup', Why);
  if Ready then Log('Camera set up') else begin
    Log('Camera setup failed: ' + Why);
    SuppressibleMsgBox('The camera was left as it was.' + #13#10#13#10 + Why, mbError, MB_OK, IDOK);
  end;
end;

function InitializeUninstall(): Boolean;
begin
  CloseApp();
  Result := True;
end;

procedure CurUninstallStepChanged(Step: TUninstallStep);
var
  Why: String;
  Code: Integer;
begin
  if Step = usPostUninstall then RemoveDir(ExpandConstant('{app}'));
  if Step = usUninstall then begin
    if RunApp(ExpandConstant('{app}\SurfaceCameraPatcher.exe'), '/remove', Why) then
      DelTree(ExpandConstant('{app}\camera'), True, True, True)
    else   // Windows may still use the copy in there, so leave it
      SuppressibleMsgBox('The original camera setup could not be put back: ' + Why + #13#10#13#10 + 'The files the camera needs were kept, so it still works. Install the app again and then remove it to retry.', mbError, MB_OK, IDOK);
    Exec(ExpandConstant('{sys}\net.exe'), 'stop FrameServer /y', '', SW_HIDE, ewWaitUntilTerminated, Code);
    RegDeleteValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Run', 'SurfaceCameraPatcher');
    RegDeleteKeyIncludingSubkeys(HKCU, 'Software\SurfaceCameraPatcher');
  end;
end;
