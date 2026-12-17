; mailbridge.iss - the installer of MailBridge for Windows (plan item 103), made with Inno Setup:
; `make mailbridge-setup` publishes the bridge self-contained (.NET 10 inside: nothing else to install)
; into build/mailbridge-win and compiles this into dist/mailbridge-setup.exe.
;
; It asks for the mail service (Gmail, Outlook, Yahoo, iCloud, or the servers of another), who may use
; the bridge (this PC only, for the 1984 emulator, or the CPCs on the home network) and its two ports,
; writes them into mailbridge.conf, and makes the service MailBridge, started with Windows and again
; when it fails. Run again, it shows the answers of before and changes them; uninstalled, the service
; and its firewall rule go too.

#ifndef Src
  #define Src "..\..\build\mailbridge-win"
#endif
#ifndef Out
  #define Out "..\..\dist"
#endif
#define Name "LinCPC MailBridge"
#define Version "1.0"
#define Svc "MailBridge"

[Setup]
AppId={{0EC7E49E-2F57-4266-8FE5-3C02D1098B1E}
AppName={#Name}
AppVersion={#Version}
AppVerName={#Name} {#Version}
AppPublisher=LinCPC
AppComments=Plain IMAP and SMTP for LinCPC's mail on an Amstrad CPC, TLS to the mail service
DefaultDirName={autopf}\{#Name}
DisableProgramGroupPage=yes
DisableDirPage=auto
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir={#Out}
OutputBaseFilename=mailbridge-setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName={#Name}
UninstallDisplayIcon={app}\mailbridge.exe
VersionInfoVersion={#Version}

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"

[Files]
Source: "{#Src}\mailbridge.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "README.txt"; DestDir: "{app}"; Flags: ignoreversion isreadme

[Registry]
; (the source of its messages in the Event Viewer, Windows Logs > Application)
Root: HKLM; Subkey: "SYSTEM\CurrentControlSet\Services\EventLog\Application\{#Svc}"; ValueType: expandsz; ValueName: "EventMessageFile"; ValueData: "%SystemRoot%\Microsoft.NET\Framework64\v4.0.30319\EventLogMessages.dll"; Flags: uninsdeletekey

[UninstallRun]
Filename: "{sys}\net.exe"; Parameters: "stop {#Svc}"; Flags: runhidden waituntilterminated; RunOnceId: "StopService"
Filename: "{sys}\sc.exe"; Parameters: "delete {#Svc}"; Flags: runhidden waituntilterminated; RunOnceId: "DeleteService"
Filename: "{sys}\netsh.exe"; Parameters: "advfirewall firewall delete rule name=""{#Name}"""; Flags: runhidden waituntilterminated; RunOnceId: "DeleteFirewallRule"

[UninstallDelete]
Type: files; Name: "{app}\mailbridge.conf"

[Code]
var
  ServicePage, WhoPage: TInputOptionWizardPage;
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
  ServicePage := CreateInputOptionPage(wpSelectDir, 'Your mail service',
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
    'On the home network the bridge takes connections from any machine that can reach this PC, and ' +
    'the password goes in the clear between the CPC and this PC, as on any plain connection: keep it ' +
    'to a home network.',
    True, False);
  WhoPage.Add('On this PC: the 1984 emulator (the bridge listens on 127.0.0.1 only)');
  WhoPage.Add('On my home network: a real CPC with an M4 Board (the ports opened in Windows Firewall)');
  WhoPage.SelectedValueIndex := StrToIntDef(GetPreviousData('Who', '0'), 0);

  PortsPage := CreateInputQueryPage(WhoPage.ID, 'The ports',
    'The ports the CPC connects to',
    'In LinCPC''s mail (the key a, or ~/.mailrc) the bridge''s PC is this one, with these ports.');
  PortsPage.Add('IMAP port:', False);
  PortsPage.Add('SMTP port:', False);
  PortsPage.Values[0] := GetPreviousData('ImapPort', '1143');
  PortsPage.Values[1] := GetPreviousData('SmtpPort', '1025');
end;

function ShouldSkipPage(PageID: Integer): Boolean;
begin
  Result := (PageID = ServersPage.ID) and (ServicePage.SelectedValueIndex < NPresets);
end;

function GoodPort(s: String): Boolean;
var
  n: Integer;
begin
  n := StrToIntDef(Trim(s), -1);
  Result := (n >= 1) and (n <= 65535);
end;

function NextButtonClick(CurPageID: Integer): Boolean;
begin
  Result := True;
  if CurPageID = ServersPage.ID then begin
    if (Trim(ServersPage.Values[0]) = '') or (Trim(ServersPage.Values[1]) = '') or
       (Pos(' ', Trim(ServersPage.Values[0])) > 0) or (Pos(' ', Trim(ServersPage.Values[1])) > 0) then begin
      MsgBox('Both servers are needed, each a name (and a port after a colon) with no spaces.', mbError, MB_OK);
      Result := False;
    end;
  end else if CurPageID = PortsPage.ID then begin
    if not GoodPort(PortsPage.Values[0]) or not GoodPort(PortsPage.Values[1]) or
       (Trim(PortsPage.Values[0]) = Trim(PortsPage.Values[1])) then begin
      MsgBox('The ports are numbers from 1 to 65535, and not the same one.', mbError, MB_OK);
      Result := False;
    end;
  end;
end;

procedure RegisterPreviousData(PreviousDataKey: Integer);
begin
  SetPreviousData(PreviousDataKey, 'Service', IntToStr(ServicePage.SelectedValueIndex));
  SetPreviousData(PreviousDataKey, 'Imap', Trim(ServersPage.Values[0]));
  SetPreviousData(PreviousDataKey, 'Smtp', Trim(ServersPage.Values[1]));
  SetPreviousData(PreviousDataKey, 'Who', IntToStr(WhoPage.SelectedValueIndex));
  SetPreviousData(PreviousDataKey, 'ImapPort', Trim(PortsPage.Values[0]));
  SetPreviousData(PreviousDataKey, 'SmtpPort', Trim(PortsPage.Values[1]));
end;

function Servers: String;
begin
  if ServicePage.SelectedValueIndex < NPresets then
    Result := PresetName(ServicePage.SelectedValueIndex)
  else
    Result := Trim(ServersPage.Values[0]) + ' ' + Trim(ServersPage.Values[1]);
end;

function Listen: String;
begin
  if WhoPage.SelectedValueIndex = 1 then
    Result := '0.0.0.0'
  else
    Result := '127.0.0.1';
end;

function UpdateReadyMemo(Space, NewLine, MemoUserInfoInfo, MemoDirInfo, MemoTypeInfo,
  MemoComponentsInfo, MemoGroupInfo, MemoTasksInfo: String): String;
begin
  Result := MemoDirInfo + NewLine + NewLine +
    'The service MailBridge, started with Windows:' + NewLine +
    Space + 'mail service: ' + Servers + NewLine +
    Space + 'listening on ' + Listen + ', IMAP port ' + Trim(PortsPage.Values[0]) +
    ', SMTP port ' + Trim(PortsPage.Values[1]);
  if WhoPage.SelectedValueIndex = 1 then
    Result := Result + NewLine + Space + 'the two ports opened in Windows Firewall (private networks)';
end;

function Run(const Prog, Params: String): Integer;
begin
  if not Exec(ExpandConstant('{sys}\') + Prog, Params, '', SW_HIDE, ewWaitUntilTerminated, Result) then
    Result := -1;
end;

// (a bridge of before stopped, so that its program can be replaced)
function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Run('net.exe', 'stop {#Svc}');
  Result := '';
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  exe, conf: String;
begin
  if CurStep <> ssPostInstall then
    exit;
  exe := ExpandConstant('{app}\mailbridge.exe');
  conf := '# MailBridge''s settings, as its command line (mailbridge --help): written by the installer.' + #13#10 +
    '# After a change: net stop MailBridge, net start MailBridge (or run the installer again).' + #13#10 +
    Servers + #13#10 +
    '--listen ' + Listen + #13#10 +
    '--imap-port ' + Trim(PortsPage.Values[0]) + #13#10 +
    '--smtp-port ' + Trim(PortsPage.Values[1]) + #13#10;
  SaveStringToFile(ExpandConstant('{app}\mailbridge.conf'), conf, False);

  if Run('sc.exe', 'query {#Svc}') = 0 then
    Run('sc.exe', 'config {#Svc} binPath= "\"' + exe + '\"" start= auto')
  else
    Run('sc.exe', 'create {#Svc} binPath= "\"' + exe + '\"" start= auto DisplayName= "{#Name}"');
  Run('sc.exe', 'description {#Svc} "Plain IMAP and SMTP for LinCPC''s mail, TLS to the mail service. Settings: ' +
      ExpandConstant('{app}') + '\mailbridge.conf"');
  Run('sc.exe', 'failure {#Svc} reset= 86400 actions= restart/5000/restart/5000/restart/60000');

  Run('netsh.exe', 'advfirewall firewall delete rule name="{#Name}"');
  if WhoPage.SelectedValueIndex = 1 then
    Run('netsh.exe', 'advfirewall firewall add rule name="{#Name}" dir=in action=allow protocol=TCP localport=' +
        Trim(PortsPage.Values[0]) + ',' + Trim(PortsPage.Values[1]) + ' program="' + exe + '" profile=private');

  if Run('net.exe', 'start {#Svc}') <> 0 then
    MsgBox('The service MailBridge did not start. Its reason is in the Event Viewer (Windows Logs > ' +
           'Application, source MailBridge): a port taken by another program, say. Run the installer ' +
           'again to change the ports.', mbError, MB_OK);
end;
