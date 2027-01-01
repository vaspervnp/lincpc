; bridge.iss - the installer of LinCPC Bridge for Windows (plan items 103 and 253), made with Inno Setup:
; `make bridge-setup` publishes the program self-contained (.NET 10 inside: nothing else to install) into
; build/bridge/win-x64 and compiles this into dist/lincpc-bridge-setup.exe.
;
; It asks what the bridge is to do (web pages, maps, mail), for the mail service (Gmail, Outlook, Yahoo, iCloud, or the
; servers of another), whether places may be looked up at OpenStreetMap's public search, who may use it (this PC only, for
; an emulator, or the CPCs on the home network) and its ports, writes them into lincpc-bridge.conf, and makes the service
; LinCPCBridge, started with Windows and again when it fails. The service has an account of its own with no rights but to
; run (NT SERVICE\LinCPCBridge): it reads what strangers have written. Run again, it shows the answers of before and changes
; them; uninstalled, the service, its store of maps and its firewall rule go too. Its predecessor MailBridge, if it is
; there, is replaced, its answers kept.

#ifndef Src
  #define Src "..\build\bridge\win-x64"
#endif
#ifndef Out
  #define Out "..\dist"
#endif
#define Name "LinCPC Bridge"
#define Version "2.1"
#define Svc "LinCPCBridge"
#define OldSvc "MailBridge"
#define OldName "LinCPC MailBridge"

[Setup]
AppId={{0EC7E49E-2F57-4266-8FE5-3C02D1098B1E}
AppName={#Name}
AppVersion={#Version}
AppVerName={#Name} {#Version}
AppPublisher=LinCPC
AppComments=Web pages, maps and mail for LinCPC on an Amstrad CPC
DefaultDirName={autopf}\{#Name}
DisableProgramGroupPage=yes
DefaultGroupName={#Name}
DisableDirPage=auto
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#Out}
OutputBaseFilename=lincpc-bridge-setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName={#Name}
UninstallDisplayIcon={app}\lincpc-bridge.exe
VersionInfoVersion={#Version}

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"

[Files]
Source: "{#Src}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs
Source: "README.txt"; DestDir: "{app}"; Flags: ignoreversion

[InstallDelete]
Type: files; Name: "{app}\mailbridge.exe"

[Dirs]
; (its store of maps)
Name: "{commonappdata}\{#Name}"; Permissions: service-modify

[Icons]
Name: "{group}\{#Name}"; Filename: "{code:Status}"; Comment: "What the bridge does, and what to type in LinCPC"

[Run]
Filename: "{code:Status}"; Description: "See what the bridge does, and what to type in LinCPC"; Flags: postinstall shellexec nowait skipifsilent

[Registry]
; (the source of its messages in the Event Viewer, Windows Logs > Application)
Root: HKLM; Subkey: "SYSTEM\CurrentControlSet\Services\EventLog\Application\{#Svc}"; ValueType: expandsz; ValueName: "EventMessageFile"; ValueData: "%SystemRoot%\Microsoft.NET\Framework64\v4.0.30319\EventLogMessages.dll"; Flags: uninsdeletekey

[UninstallRun]
Filename: "{sys}\net.exe"; Parameters: "stop {#Svc}"; Flags: runhidden waituntilterminated; RunOnceId: "StopService"
Filename: "{sys}\sc.exe"; Parameters: "delete {#Svc}"; Flags: runhidden waituntilterminated; RunOnceId: "DeleteService"
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""{#Name}"""; Flags: runhidden waituntilterminated; RunOnceId: "DeleteFirewallRule"

[UninstallDelete]
Type: files; Name: "{app}\lincpc-bridge.conf"
Type: filesandordirs; Name: "{commonappdata}\{#Name}"

[Code]
var
  WhatPage, MapsPage, ServicePage, WhoPage: TInputOptionWizardPage;
  ServersPage, PortsPage: TInputQueryWizardPage;

const
  NPresets = 4;

function PresetName(i: Integer): String;
begin
  case i of
    0: Result := 'gmail';
    1: Result := 'outlook';
    2: Result := 'yahoo';
    3: Result := 'icloud';
  end;
end;

procedure InitializeWizard;
var
  i: Integer;
begin
  WhatPage := CreateInputOptionPage(wpSelectDir, 'What it does',
    'What is the bridge to do for your CPC?',
    'The CPC''s M4 Board speaks no TLS, which the web and mail services want today. The bridge does, and makes of ' +
    'what it fetches something that a CPC can show.',
    False, False);
  WhatPage.Add('Web pages and pictures (with Chrome or Edge on this PC also pages that JavaScript makes)');
  WhatPage.Add('Maps, from OpenStreetMap');
  WhatPage.Add('Mail, over IMAP and SMTP');
  WhatPage.Values[0] := GetPreviousData('Pages', '1') = '1';
  WhatPage.Values[1] := GetPreviousData('Maps', '1') = '1';
  // (MailBridge of before did nothing but mail, and had a service)
  WhatPage.Values[2] := (GetPreviousData('Service', '') <> '') and (GetPreviousData('Mail', '1') = '1');

  MapsPage := CreateInputOptionPage(WhatPage.ID, 'Places by their names',
    'May Maps look places up?',
    'The maps come without it. Finding a town or a street by its name asks the public search of OpenStreetMap, ' +
    'nominatim.openstreetmap.org: volunteers run it, and who uses it is bound by its policy, ' +
    'operations.osmfoundation.org/policies/nominatim. The bridge keeps to it (one question in a second, answers kept, ' +
    'nothing asked while one types). What you look for is told to them.',
    False, False);
  MapsPage.Add('Yes, find places there: I have read the policy');
  MapsPage.Values[0] := GetPreviousData('Search', '0') = '1';

  ServicePage := CreateInputOptionPage(MapsPage.ID, 'Your mail service',
    'Where is the mailbox that LinCPC''s mail is to reach?',
    'The bridge takes the CPC''s plain IMAP and SMTP and talks TLS to the service. Gmail, Outlook, ' +
    'Yahoo and iCloud want an app password (made in the account''s security settings), not the usual one.',
    True, False);
  ServicePage.Add('Gmail');
  ServicePage.Add('Outlook (Microsoft 365, Hotmail)');
  ServicePage.Add('Yahoo');
  ServicePage.Add('iCloud');
  ServicePage.Add('Another: its servers on the next page');
  i := StrToIntDef(GetPreviousData('Service', '0'), 0);
  if (i < 0) or (i > NPresets) then
    i := 0;
  ServicePage.SelectedValueIndex := i;

  ServersPage := CreateInputQueryPage(ServicePage.ID, 'The servers',
    'The IMAP and SMTP servers of your mail service',
    'A server with its port after a colon, if it is not the usual one: IMAP 993 (TLS) or 143 ' +
    '(STARTTLS), SMTP 465 (TLS) or 587 (STARTTLS).');
  ServersPage.Add('IMAP server:', False);
  ServersPage.Add('SMTP server:', False);
  ServersPage.Values[0] := GetPreviousData('Imap', 'imap.example.com:993');
  ServersPage.Values[1] := GetPreviousData('Smtp', 'smtp.example.com:587');

  WhoPage := CreateInputOptionPage(ServersPage.ID, 'Who may use it',
    'Where is the CPC?',
    'On the home network the bridge takes connections from the machines of that network. What you read and the ' +
    'password of the mail go in the clear between the CPC and this PC, as on any plain connection: keep it to a ' +
    'home network.',
    True, False);
  WhoPage.Add('On this PC: an emulator (the bridge listens on 127.0.0.1 only)');
  WhoPage.Add('On my home network: a real CPC with an M4 Board (the ports opened in Windows Firewall)');
  WhoPage.SelectedValueIndex := StrToIntDef(GetPreviousData('Who', '0'), 0);

  PortsPage := CreateInputQueryPage(WhoPage.ID, 'The ports',
    'The ports the CPC connects to',
    'In LinCPC, once, as root: bridge and this PC''s address; behind it, after a colon, the port for pages and maps ' +
    'if it is not 6128. Mail learns its two from there.');
  PortsPage.Add('IMAP port:', False);
  PortsPage.Add('SMTP port:', False);
  PortsPage.Add('Pages and maps:', False);
  PortsPage.Values[0] := GetPreviousData('ImapPort', '1143');
  PortsPage.Values[1] := GetPreviousData('SmtpPort', '1025');
  PortsPage.Values[2] := GetPreviousData('WebPort', '6128');
end;

function ShouldSkipPage(PageID: Integer): Boolean;
begin
  Result := ((PageID = ServersPage.ID) and ((ServicePage.SelectedValueIndex < NPresets) or not WhatPage.Values[2])) or
            ((PageID = ServicePage.ID) and not WhatPage.Values[2]) or
            ((PageID = MapsPage.ID) and not WhatPage.Values[1]);
end;

function GoodPort(s: String): Boolean;
var
  n: Integer;
begin
  n := StrToIntDef(Trim(s), -1);
  Result := (n >= 1) and (n <= 65535);
end;

function NextButtonClick(CurPageID: Integer): Boolean;
var
  a, b, c: String;
begin
  Result := True;
  if CurPageID = WhatPage.ID then begin
    if not (WhatPage.Values[0] or WhatPage.Values[1] or WhatPage.Values[2]) then begin
      MsgBox('One of the three at least.', mbError, MB_OK);
      Result := False;
    end;
  end else if CurPageID = ServersPage.ID then begin
    if (Trim(ServersPage.Values[0]) = '') or (Trim(ServersPage.Values[1]) = '') or
       (Pos(' ', Trim(ServersPage.Values[0])) > 0) or (Pos(' ', Trim(ServersPage.Values[1])) > 0) then begin
      MsgBox('Both servers are needed, each a name (and a port after a colon) with no spaces.', mbError, MB_OK);
      Result := False;
    end;
  end else if CurPageID = PortsPage.ID then begin
    a := Trim(PortsPage.Values[0]);
    b := Trim(PortsPage.Values[1]);
    c := Trim(PortsPage.Values[2]);
    if not GoodPort(a) or not GoodPort(b) or not GoodPort(c) or (a = b) or (a = c) or (b = c) then begin
      MsgBox('The ports are numbers from 1 to 65535, and no two the same.', mbError, MB_OK);
      Result := False;
    end;
  end;
end;

function Digit(b: Boolean): String;
begin
  if b then
    Result := '1'
  else
    Result := '0';
end;

procedure RegisterPreviousData(PreviousDataKey: Integer);
begin
  SetPreviousData(PreviousDataKey, 'Pages', Digit(WhatPage.Values[0]));
  SetPreviousData(PreviousDataKey, 'Maps', Digit(WhatPage.Values[1]));
  SetPreviousData(PreviousDataKey, 'Mail', Digit(WhatPage.Values[2]));
  SetPreviousData(PreviousDataKey, 'Search', Digit(MapsPage.Values[0]));
  SetPreviousData(PreviousDataKey, 'Service', IntToStr(ServicePage.SelectedValueIndex));
  SetPreviousData(PreviousDataKey, 'Imap', Trim(ServersPage.Values[0]));
  SetPreviousData(PreviousDataKey, 'Smtp', Trim(ServersPage.Values[1]));
  SetPreviousData(PreviousDataKey, 'Who', IntToStr(WhoPage.SelectedValueIndex));
  SetPreviousData(PreviousDataKey, 'ImapPort', Trim(PortsPage.Values[0]));
  SetPreviousData(PreviousDataKey, 'SmtpPort', Trim(PortsPage.Values[1]));
  SetPreviousData(PreviousDataKey, 'WebPort', Trim(PortsPage.Values[2]));
end;

function Servers: String;
begin
  if ServicePage.SelectedValueIndex < NPresets then
    Result := PresetName(ServicePage.SelectedValueIndex)
  else
    Result := Trim(ServersPage.Values[0]) + ' ' + Trim(ServersPage.Values[1]);
end;

function Status(Param: String): String;
begin
  Result := 'http://127.0.0.1:' + Trim(PortsPage.Values[2]) + '/';
end;

// the words of lincpc-bridge.conf, each setting in a line of its own, Start before it
function Words(const Start: String): String;
begin
  Result := Start + '--port ' + Trim(PortsPage.Values[2]);
  if WhoPage.SelectedValueIndex = 1 then
    Result := Result + #13#10 + Start + '--lan';
  if not WhatPage.Values[0] then
    Result := Result + #13#10 + Start + '--no-pages';
  if not WhatPage.Values[1] then
    Result := Result + #13#10 + Start + '--no-maps'
  else if MapsPage.Values[0] then
    Result := Result + #13#10 + Start + '--search osm';
  if WhatPage.Values[2] then
    Result := Result + #13#10 + Start + Servers + #13#10 + Start + '--imap-port ' + Trim(PortsPage.Values[0]) + #13#10 +
      Start + '--smtp-port ' + Trim(PortsPage.Values[1]);
end;

function UpdateReadyMemo(Space, NewLine, MemoUserInfoInfo, MemoDirInfo, MemoTypeInfo,
  MemoComponentsInfo, MemoGroupInfo, MemoTasksInfo: String): String;
begin
  Result := MemoDirInfo + NewLine + NewLine +
    'The service {#Svc}, started with Windows, with these settings:' + NewLine + Words(Space);
  if WhoPage.SelectedValueIndex = 1 then
    Result := Result + NewLine + NewLine + 'Its ports opened in Windows Firewall, for the machines of private networks';
end;

function Run(const Prog, Params: String): Integer;
begin
  if not Exec(ExpandConstant('{sys}\') + Prog, Params, '', SW_HIDE, ewWaitUntilTerminated, Result) then
    Result := -1;
end;

// (a bridge of before stopped, so that its program can be replaced; MailBridge for good)
function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Run('net.exe', 'stop {#Svc}');
  if Run('sc.exe', 'query {#OldSvc}') = 0 then begin
    Run('net.exe', 'stop {#OldSvc}');
    Run('sc.exe', 'delete {#OldSvc}');
    Run('netsh.exe', 'advfirewall firewall delete rule name="{#OldName}"');
  end;
  Result := '';
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  exe, ports: String;
begin
  if CurStep <> ssPostInstall then
    exit;
  exe := ExpandConstant('{app}\lincpc-bridge.exe');
  SaveStringToFile(ExpandConstant('{app}\lincpc-bridge.conf'),
    '# The settings of LinCPC Bridge, as its command line (lincpc-bridge --help): written by the installer.' + #13#10 +
    '# After a change: net stop {#Svc}, net start {#Svc} (or run the installer again).' + #13#10 +
    Words('') + #13#10, False);
  DeleteFile(ExpandConstant('{app}\mailbridge.conf'));

  if Run('sc.exe', 'query {#Svc}') = 0 then
    Run('sc.exe', 'config {#Svc} binPath= "\"' + exe + '\"" start= auto obj= "NT SERVICE\{#Svc}"')
  else
    Run('sc.exe', 'create {#Svc} binPath= "\"' + exe + '\"" start= auto obj= "NT SERVICE\{#Svc}" DisplayName= "{#Name}"');
  Run('sc.exe', 'description {#Svc} "Web pages, maps and mail for LinCPC on an Amstrad CPC. Settings: ' +
      ExpandConstant('{app}') + '\lincpc-bridge.conf"');
  Run('sc.exe', 'failure {#Svc} reset= 86400 actions= restart/5000/restart/5000/restart/60000');

  Run('netsh.exe', 'advfirewall firewall delete rule name="{#Name}"');
  if WhoPage.SelectedValueIndex = 1 then begin
    ports := Trim(PortsPage.Values[2]);
    if WhatPage.Values[2] then
      ports := ports + ',' + Trim(PortsPage.Values[0]) + ',' + Trim(PortsPage.Values[1]);
    Run('netsh.exe', 'advfirewall firewall add rule name="{#Name}" dir=in action=allow protocol=TCP localport=' +
        ports + ' program="' + exe + '" profile=private remoteip=localsubnet');
  end;

  if Run('net.exe', 'start {#Svc}') <> 0 then
    MsgBox('The service {#Svc} did not start. Its reason is in the Event Viewer (Windows Logs > ' +
           'Application, source {#Svc}): a port taken by another program, say. Run the installer ' +
           'again to change the ports.', mbError, MB_OK);
end;
