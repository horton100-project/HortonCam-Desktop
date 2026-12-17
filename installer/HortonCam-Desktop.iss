; Horton Cam Desktop – telepítő (Inno Setup 6)
; SPDX-License-Identifier: GPL-2.0-or-later
; Fordítás: telepito.bat (a kész fájlokat a ..\publish\app mappából és a ..\build\bin\Release-ből veszi)
;
; Rendszergazdai jog a kamera-DLL miatt kell: a Windows kamerakezelője (Frame Server, LocalService fiók)
; csak a Program Files-ból és a HKLM-ben regisztrált DLL-t tölti be. Maga az app sima felhasználóként fut.

#ifndef AppVersion
  #define AppVersion "0.2.0-beta"
#endif
#ifndef FileVersion
  #define FileVersion "0.2.0.0"
#endif

[Setup]
AppId={{4B1F67E0-87CF-4A54-9BB7-812F23ACA2A5}
AppName=Horton Cam Desktop
AppVersion={#AppVersion}
AppVerName=Horton Cam Desktop {#AppVersion}
AppPublisher=horton100-project
AppPublisherURL=https://github.com/horton100-project/HortonCam-Desktop
AppSupportURL=https://github.com/horton100-project/HortonCam-Desktop/issues
AppUpdatesURL=https://github.com/horton100-project/HortonCam-Desktop/releases
DefaultDirName={autopf}\Horton Cam Desktop
DisableDirPage=yes
DefaultGroupName=Horton Cam Desktop
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
; Windows 11 (a virtuális kamera API-ja: MFCreateVirtualCamera)
MinVersion=10.0.22000
LicenseFile=..\..\horton-cam\LICENSE
SetupIconFile=horton-cam.ico
UninstallDisplayIcon={app}\HortonCamDesktop.exe
UninstallDisplayName=Horton Cam Desktop
WizardStyle=modern
WizardImageFile=wizard-large.bmp
WizardSmallImageFile=wizard-small.bmp
OutputDir=..\..\release
OutputBaseFilename=HortonCam-Desktop-{#AppVersion}-setup
Compression=lzma2/max
SolidCompression=yes
VersionInfoVersion={#FileVersion}
VersionInfoProductName=Horton Cam Desktop
; a futó appot a Restart Manager zárja be (frissítéskor is)
CloseApplications=force
RestartApplications=no

[Languages]
Name: "hungarian"; MessagesFile: "compiler:Languages\Hungarian.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[InstallDelete]
; a fejlesztői próbák maradványai
Type: files; Name: "{app}\vcam-proba.exe"
Type: files; Name: "{app}\HortonCamVCam.dll.old"

[Files]
Source: "..\publish\app\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
; A kamera-DLL: regisztrálás (HKLM), cseréje akkor is, ha a kamerakezelő épp betöltve tartja
Source: "..\build\bin\Release\HortonCamVCam.dll"; DestDir: "{app}"; Flags: ignoreversion regserver restartreplace uninsrestartdelete
Source: "..\..\horton-cam\LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"; Flags: ignoreversion

[Icons]
Name: "{group}\Horton Cam Desktop"; Filename: "{app}\HortonCamDesktop.exe"
Name: "{autodesktop}\Horton Cam Desktop"; Filename: "{app}\HortonCamDesktop.exe"; Tasks: desktopicon

[Run]
; Telepítés (és csendes frissítés) után indul, a felhasználó nevében (nem rendszergazdaként)
Filename: "{app}\HortonCamDesktop.exe"; Description: "{cm:LaunchProgram,Horton Cam Desktop}"; Flags: nowait postinstall runasoriginaluser

[UninstallRun]
; A kamerák és az automatikus indítás törlése (a beállítások és a gép kulcsa megmarad). Az eltávolító a
; jóváhagyó felhasználó nevében fut (emelt joggal): az ő kameráit és indítási bejegyzését törli.
Filename: "{app}\HortonCamDesktop.exe"; Parameters: "--remove-cameras"; Flags: waituntilterminated runhidden; RunOnceId: "RemoveCameras"

[Code]
procedure Run(const Cmd: String);
var
  ResultCode: Integer;
begin
  Exec(ExpandConstant('{cmd}'), '/C ' + Cmd, '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
end;

{ A Windows kamerakezelője betöltve tarthatja a régi kamera-DLL-t: leállítjuk (magától újraindul, ha kell).
  Közben egy épp kamerát használó alkalmazás egy pillanatra elveszíti a képet. }
procedure StopFrameServer();
begin
  Run('net stop FrameServerMonitor >NUL 2>&1');
  Run('net stop FrameServer >NUL 2>&1');
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Run('taskkill /IM HortonCamDesktop.exe /F >NUL 2>&1');
  StopFrameServer();
  Result := '';
end;

function InitializeUninstall(): Boolean;
begin
  Result := True;
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then
  begin
    { az [UninstallRun] (kamerák törlése) után: az app és a kamerakezelő elengedi a fájlokat }
    Run('taskkill /IM HortonCamDesktop.exe /F >NUL 2>&1');
    StopFrameServer();
  end;
end;
