program afcore;

{ The parts of the AntiFake library that do not depend on the system, through its exports only,
  so the same program runs on Windows and on Linux i386:
  1. settings.ini is read exactly as 2.1.1 read it: curated files, the example configurations and
     several hundred random ones give the same values and the same "out of range / unknown"
     counts in both libraries (when the library of 2.1.1 is given);
  2. the [Website] keys;
  3. the list of what a website may change (types, ranges, choices, defaults, the floor of the
     retention) and the completeness of the two lists: every key the parser knows is on exactly
     one of them, and the secrets are never shown;
  4. the hash of the file and whether it is the one in use, [Website] of the file and in use, and the
     SHA-1 of settings.ini of the release;
  5. changes of the text: CRLF, LF, a BOM, a comment behind the value, a key in two sections, a
     key or a section the file does not have, back to the built-in value, no line end at the
     end, refusals (a key not on the list, the wrong class, a range, the floor, nothing to change)
     and the warnings of the cross rules;
  6. the retention in effect of several servers;
  7. the guard of the cleanup (Engine = mysql before the first exchange);
  8. the mark of the server in a visit: a new visit, one that goes on, server 17;
  9. the demo recorder of the server: its login makes no account (a player's still does), and the
     cleanup empties the accounts older versions made of it and nothing that only looks like one.
    afcore <antifake library> <the source_dll folder> [<the library of 2.1.1>]
  Built from the library folder (source_dll) with FPC 3.2 for i386 (Windows or Linux):
    fpc -Mobjfpc -Sh -O2 -Fu. -FUbuild/test -FEbuild/test tests/afcore.pas
  and run in build/test (it writes afcore-* files there and removes them). }

{$mode objfpc}{$H+}

uses
  {$IFDEF UNIX}cthreads,{$ENDIF}
  SysUtils, Classes, dynlibs, fpjson, jsonparser,
  {$IF DEFINED(LINUX) and DEFINED(CPU386)}mwp_sha1{$ELSE}sha1{$ENDIF};

type
  TLoadIni = function(Path: PChar): Boolean; cdecl;
  TGetInt = function(Name: PChar): LongInt; cdecl;
  TGetStr = function(Name: PChar): PChar; cdecl;
  TEditPreview = function(Text, Changes: PChar; Shared: Boolean): PChar; cdecl;
  TRetPreview = function(Own, Others: PChar): PChar; cdecl;
  TReport = function: PChar; cdecl;
  TMaint = function(Force: Boolean): Boolean; cdecl;
  TPathProc = procedure(Path: PChar); cdecl;
  TFlag = function: Boolean; cdecl;
  TLogin = function(Name, Steam, Hwid, IP: PChar; IncLogin: Boolean): LongInt; cdecl;
  TVisitNote = procedure(Index: LongInt; Name, Hwid, IP: PChar; Secs: LongInt); cdecl;
  TPlain = procedure; cdecl;
  TGen = function: LongInt; cdecl;
  TNameOf = function(Index: LongInt): PChar; cdecl;
  TFind = function(S: PChar): LongInt; cdecl;
  TField = function(Field: LongInt): LongInt; cdecl;
  TAddTime = procedure(Index, Played, Spec: LongInt); cdecl;
  TRollback = procedure(Index: LongInt; Name, Hwid, IP: PChar; Flags: LongInt); cdecl;
  TSetVerdict = function(A, B, Verdict: LongInt; By: PChar): Boolean; cdecl;

  TExpected = record
    Section, Key, Kind: string;
    Lo, Hi: LongInt;
    Def, Cls: string;
    Floor: LongInt;       { -1 none, 0 the WebRetentionFloor in use, else that number }
  end;

const
  { the names Get_Setting_Int answered in 2.1.1 }
  OLD_INT_NAMES: array[0..72] of string = (
    'saveintervalminutes', 'resultsperpage', 'tasktimeoutseconds', 'locatetimeoutseconds', 'admincommands',
    'playercommands', 'chatcommands', 'geoenabled', 'maxlookups', 'retryseconds', 'timeoutms', 'refreshdays',
    'geokeepdays', 'geotextplain', 'visitkeepcount', 'visitkeepdays', 'visitcooldownminutes', 'lastvisitsrows',
    'commandcooldownseconds', 'heavycooldownseconds', 'maxlistspersecond', 'publiccommands', 'trace',
    'linespertick', 'maxqueuedlines', 'activedays', 'journalseconds', 'engine', 'mysqlminutes', 'mysqlport',
    'mysqlserverid', 'syncseconds', 'mysqlcodepage', 'sharedsearch', 'sharedlinks', 'colormain', 'colorinfo',
    'colordata', 'colorwarning', 'colorerror', 'colorgood', 'backuphours', 'backupkeep', 'playervisits',
    'playervisitstats', 'playervisitsof', 'playerstatus', 'playernames', 'playersteam', 'playerlocate',
    'playerprofiles', 'playersearch', 'playermulti', 'playerhelp', 'playerlastvisitors', 'multiaccountnotice',
    'multiaccountminlinks', 'multiaccountbyaddress', 'multiaccountmaxlinks', 'multiaccountreportscore',
    'multiaccountminsignals', 'multiaccountmaxshared', 'multiaccountmaxsharedcomputer', 'steamenabled',
    'steamrefreshdays', 'steambatchsize', 'steamtimeoutseconds', 'addressdays', 'namedays', 'hwiddays',
    'maxaddresses', 'profiledays', 'loaded');

  { the keys of 2.1.1's parser, as a file writes them }
  OLD_KEYS: array[0..78] of string = (
    'DatabaseFile', 'SaveIntervalMinutes', 'ResultsPerPage', 'TaskTimeoutSeconds', 'LocateTimeoutSeconds',
    'AdminCommands', 'PlayerCommands', 'ChatCommands', 'Enabled', 'MaxLookups', 'RetrySeconds', 'TimeoutMs',
    'RefreshDays', 'GeoKeepDays', 'GeoTextPlain', 'VisitKeepCount', 'VisitKeepDays', 'VisitCooldownMinutes',
    'LastVisitsRows', 'CommandCooldownSeconds', 'HeavyCooldownSeconds', 'MaxListsPerSecond', 'PublicCommands',
    'Trace', 'LinesPerTick', 'MaxQueuedLines', 'ActiveDays', 'JournalSeconds', 'Engine', 'MysqlHost', 'MysqlPort',
    'MysqlDatabase', 'MysqlUser', 'MysqlPassword', 'MysqlServerKey', 'MysqlServerId', 'MysqlMinutes',
    'SyncSeconds', 'MysqlCodepage', 'SharedSearch', 'SharedLinks', 'ColorMain', 'ColorInfo', 'ColorData',
    'ColorWarning', 'ColorError', 'ColorGood', 'BackupHours', 'BackupKeep', 'PlayerVisits', 'PlayerVisitStats',
    'PlayerVisitsOf', 'PlayerStatus', 'PlayerNames', 'PlayerSteam', 'PlayerLocate', 'PlayerProfiles',
    'PlayerSearch', 'PlayerMulti', 'PlayerHelp', 'PlayerLastVisitors', 'MultiAccountNotice',
    'MultiAccountMinLinks', 'MultiAccountByAddress', 'MultiAccountMaxLinks', 'MultiAccountReportScore',
    'MultiAccountMinSignals', 'MultiAccountMaxShared', 'MultiAccountMaxSharedComputer', 'SteamApiKey',
    'SteamRefreshDays', 'SteamBatchSize', 'SteamCurlPath', 'SteamTimeoutSeconds', 'AddressDays', 'NameDays',
    'HwidDays', 'MaxAddresses', 'ProfileDays');

  RANDOM_VALUES: array[0..39] of string = (
    '0', '1', '2', '3', '5', '7', '10', '30', '45', '90', '180', '200', '201', '365', '500', '1000', '1440',
    '3650', '3651', '5000', '-1', '-30', '99999999999', 'yes', 'no', 'on', 'off', 'true', 'false', 'self', 'all',
    'own', 'none', 'anybody', 'mysql', 'local', 'mirror', 'abc', '$FF8800', '16711680');

  { PLAN Appendix A }
  EXPECTED: array[0..32] of TExpected = (
    (Section: 'Retention'; Key: 'AddressDays'; Kind: 'int'; Lo: 0; Hi: 3650; Def: '180'; Cls: 'W'; Floor: 0),
    (Section: 'Retention'; Key: 'MaxAddresses'; Kind: 'int'; Lo: 0; Hi: 1000; Def: '50'; Cls: 'W'; Floor: 10),
    (Section: 'Retention'; Key: 'NameDays'; Kind: 'int'; Lo: 0; Hi: 3650; Def: '0'; Cls: 'W'; Floor: 0),
    (Section: 'Retention'; Key: 'HwidDays'; Kind: 'int'; Lo: 0; Hi: 3650; Def: '0'; Cls: 'W'; Floor: 0),
    (Section: 'Visits'; Key: 'VisitKeepDays'; Kind: 'int'; Lo: 0; Hi: 3650; Def: '365'; Cls: 'W'; Floor: 0),
    (Section: 'Visits'; Key: 'VisitKeepCount'; Kind: 'int'; Lo: 0; Hi: 200; Def: '50'; Cls: 'W'; Floor: 10),
    (Section: 'Geo'; Key: 'GeoKeepDays'; Kind: 'int'; Lo: 0; Hi: 3650; Def: '365'; Cls: 'W'; Floor: 0),
    (Section: 'Geo'; Key: 'RefreshDays'; Kind: 'int'; Lo: 1; Hi: 3650; Def: '90'; Cls: 'S'; Floor: -1),
    (Section: 'Geo'; Key: 'Enabled'; Kind: 'bool'; Lo: 0; Hi: 1; Def: '1'; Cls: 'S'; Floor: -1),
    (Section: 'Visits'; Key: 'VisitCooldownMinutes'; Kind: 'int'; Lo: 0; Hi: 1440; Def: '10'; Cls: 'S'; Floor: -1),
    (Section: 'Visits'; Key: 'LastVisitsRows'; Kind: 'int'; Lo: 10; Hi: 5000; Def: '500'; Cls: 'S'; Floor: -1),
    (Section: 'Retention'; Key: 'ActiveDays'; Kind: 'int'; Lo: 0; Hi: 3650; Def: '30'; Cls: 'S'; Floor: -1),
    (Section: 'MultiAccounts'; Key: 'MultiAccountNotice'; Kind: 'bool'; Lo: 0; Hi: 1; Def: '1'; Cls: 'S'; Floor: -1),
    (Section: 'MultiAccounts'; Key: 'MultiAccountReportScore'; Kind: 'int'; Lo: 1; Hi: 100; Def: '55'; Cls: 'S'; Floor: -1),
    (Section: 'MultiAccounts'; Key: 'MultiAccountMinSignals'; Kind: 'int'; Lo: 1; Hi: 4; Def: '1'; Cls: 'S'; Floor: -1),
    (Section: 'MultiAccounts'; Key: 'MultiAccountMinLinks'; Kind: 'int'; Lo: 1; Hi: 100; Def: '1'; Cls: 'S'; Floor: -1),
    (Section: 'MultiAccounts'; Key: 'MultiAccountByAddress'; Kind: 'bool'; Lo: 0; Hi: 1; Def: '1'; Cls: 'S'; Floor: -1),
    (Section: 'MultiAccounts'; Key: 'MultiAccountMaxShared'; Kind: 'int'; Lo: 2; Hi: 1000; Def: '20'; Cls: 'S'; Floor: -1),
    (Section: 'MultiAccounts'; Key: 'MultiAccountMaxSharedComputer'; Kind: 'int'; Lo: 2; Hi: 5000; Def: '200'; Cls: 'S'; Floor: -1),
    (Section: 'MultiAccounts'; Key: 'MultiAccountMaxLinks'; Kind: 'int'; Lo: 1; Hi: 500; Def: '25'; Cls: 'S'; Floor: -1),
    (Section: 'PlayerCommands'; Key: 'PlayerLastVisitors'; Kind: 'choice'; Lo: 0; Hi: 2; Def: 'all'; Cls: 'S'; Floor: -1),
    (Section: 'PlayerCommands'; Key: 'PlayerVisitStats'; Kind: 'choice'; Lo: 0; Hi: 2; Def: 'all'; Cls: 'S'; Floor: -1),
    (Section: 'PlayerCommands'; Key: 'PlayerVisits'; Kind: 'choice'; Lo: 0; Hi: 2; Def: 'self'; Cls: 'S'; Floor: -1),
    (Section: 'PlayerCommands'; Key: 'PlayerStatus'; Kind: 'choice'; Lo: 0; Hi: 2; Def: 'self'; Cls: 'S'; Floor: -1),
    (Section: 'PlayerCommands'; Key: 'PlayerNames'; Kind: 'choice'; Lo: 0; Hi: 2; Def: 'self'; Cls: 'S'; Floor: -1),
    (Section: 'PlayerCommands'; Key: 'PlayerSteam'; Kind: 'choice'; Lo: 0; Hi: 2; Def: 'self'; Cls: 'S'; Floor: -1),
    (Section: 'PlayerCommands'; Key: 'PlayerLocate'; Kind: 'choice'; Lo: 0; Hi: 2; Def: 'self'; Cls: 'S'; Floor: -1),
    (Section: 'PlayerCommands'; Key: 'PlayerVisitsOf'; Kind: 'choice'; Lo: 0; Hi: 2; Def: 'off'; Cls: 'S'; Floor: -1),
    (Section: 'PlayerCommands'; Key: 'PlayerProfiles'; Kind: 'choice'; Lo: 0; Hi: 2; Def: 'off'; Cls: 'S'; Floor: -1),
    (Section: 'PlayerCommands'; Key: 'PlayerSearch'; Kind: 'choice'; Lo: 0; Hi: 2; Def: 'off'; Cls: 'S'; Floor: -1),
    (Section: 'PlayerCommands'; Key: 'PlayerMulti'; Kind: 'choice'; Lo: 0; Hi: 2; Def: 'off'; Cls: 'S'; Floor: -1),
    (Section: 'PlayerCommands'; Key: 'PlayerHelp'; Kind: 'choice'; Lo: 0; Hi: 2; Def: 'all'; Cls: 'S'; Floor: -1),
    (Section: 'Steam'; Key: 'SteamRefreshDays'; Kind: 'int'; Lo: 1; Hi: 365; Def: '7'; Cls: 'S'; Floor: -1));

  RET_DEFAULT = 'AddressDays=180;MaxAddresses=50;NameDays=0;HwidDays=0;VisitKeepDays=365;VisitKeepCount=50;GeoKeepDays=365';

var
  Failures: LongInt = 0;
  NewLib, OldLib: TLibHandle;
  NLoad, OLoad: TLoadIni;
  NInt, OInt: TGetInt;
  NStr, OStr: TGetStr;
  EditPreview: TEditPreview;
  RetPreview: TRetPreview;
  SettingsJson, MaintReport: TReport;
  RunMaint: TMaint;
  StartLoad, StartSave: TPathProc;
  LoadDone, SaveBusy: TFlag;
  Login: TLogin;
  VisitNote: TVisitNote;
  CleanupLib: TPlain;
  SettingsGen: TGen;
  ProfileCount: TGen;
  NameOf: TNameOf;
  BySteam: TFind;
  LoginResult: TField;
  AddTime: TAddTime;
  Rollback: TRollback;
  SetVerdict: TSetVerdict;
  SrcDir, RootDir, WorkDir: string;

procedure Check(const Name: string; Ok: Boolean);
begin
  if Ok then
    WriteLn('[ OK ] ', Name)
  else
  begin
    WriteLn('[FAIL] ', Name);
    Inc(Failures);
  end;
end;

procedure Note(const S: string);
begin
  WriteLn('       ', S);
end;

procedure WriteBytes(const Path: string; const S: AnsiString);
var
  F: TFileStream;
begin
  F := TFileStream.Create(Path, fmCreate);
  try
    if S <> '' then F.WriteBuffer(S[1], Length(S));
  finally F.Free; end;
end;

function ReadBytes(const Path: string): AnsiString;
var
  F: TFileStream;
begin
  Result := '';
  F := TFileStream.Create(Path, fmOpenRead or fmShareDenyNone);
  try
    SetLength(Result, F.Size);
    if F.Size > 0 then F.ReadBuffer(Result[1], F.Size);
  finally F.Free; end;
end;

function Sha1Hex(const S: AnsiString): string;
var
  D: TSHA1Digest;
  i: LongInt;
begin
  D := SHA1String(S);
  Result := '';
  for i := 0 to High(D) do Result := Result + LowerCase(IntToHex(D[i], 2));
end;

function NI(const Name: string): LongInt;
begin
  Result := NInt(PChar(Name));
end;

function NS(const Name: string): string;
begin
  Result := StrPas(NStr(PChar(Name)));
end;

{ a settings file in WorkDir, read by the new library }
procedure LoadNew(const Text: AnsiString);
var
  P: string;
begin
  P := WorkDir + 'afcore-settings.ini';
  WriteBytes(P, Text);
  NLoad(PChar(P));
end;

{ ---------------- 1. the same reading as 2.1.1 ---------------- }

{ what the two libraries read from one file; '' when they agree }
function Differences(const Text: AnsiString): string;
var
  P, NM, OM: string;
  k: LongInt;
  A, B: LongInt;
begin
  Result := '';
  P := WorkDir + 'afcore-eq.ini';
  WriteBytes(P, Text);
  NLoad(PChar(P));
  OLoad(PChar(P));
  NM := StrPas(NStr(PChar('message')));
  for k := 0 to High(OLD_INT_NAMES) do
  begin
    A := NInt(PChar(OLD_INT_NAMES[k]));
    B := OInt(PChar(OLD_INT_NAMES[k]));
    { a MysqlServerId that is no number was server 1, now the run works on the file alone }
    if (OLD_INT_NAMES[k] = 'engine') and (A = 0) and (Pos('; MysqlServerId = ', NM) > 0) then B := 0;
    if A <> B then
    begin
      Result := Format('%s: 2.3.0 %d, 2.1.1 %d', [OLD_INT_NAMES[k], A, B]);
      Exit;
    end;
  end;
  OM := StrPas(OStr(PChar('message')));
  { behind the counts 2.1.1 gives come the reasons nothing is cut and the names that are no keys }
  if (NM <> OM) and not ((Copy(NM, 1, Length(OM)) = OM) and (Copy(NM, Length(OM) + 1, 2) = '; ')) then
    Result := 'message: "' + NM + '" / "' + OM + '"'
  else if StrPas(NStr(PChar('databasefile'))) <> StrPas(OStr(PChar('databasefile'))) then
    Result := 'databasefile: "' + StrPas(NStr(PChar('databasefile'))) + '" / "' + StrPas(OStr(PChar('databasefile'))) + '"';
end;

{ the text without the lines that set a key 2.1.1 does not know (those of [Website], which start
  with "Web", and LogKeepDays); every other byte as it was }
function WithoutNewKeys(const Text: AnsiString): AnsiString;
var
  p, q: LongInt;
  Line, Key: string;
begin
  Result := '';
  p := 1;
  while p <= Length(Text) do
  begin
    q := p;
    while (q <= Length(Text)) and (Text[q] <> #10) and (Text[q] <> #13) do Inc(q);
    if (q < Length(Text)) and (Text[q] = #13) and (Text[q + 1] = #10) then Inc(q);
    Line := Copy(Text, p, q - p + 1);
    Key := LowerCase(Trim(Copy(Line, 1, Pos('=', Line) - 1)));
    if (Copy(Key, 1, 3) = 'web') or (Key = 'logkeepdays') then Line := '';
    Result := Result + Line;
    p := q + 1;
  end;
end;

function Pick(const Arr: array of string): string;
begin
  Result := Arr[Random(Length(Arr))];
end;

function RandomEol: string;
begin
  case Random(10) of
    0: Result := #13;
    1, 2, 3: Result := #10;
  else
    Result := #13#10;
  end;
end;

function RandomValue: string;
begin
  case Random(12) of
    0: Result := '';
    1: Result := '"' + Pick(RANDOM_VALUES) + ';x"';
    2: Result := '"' + Pick(RANDOM_VALUES);
    3: Result := Pick(RANDOM_VALUES) + ' ; a comment';
    4: Result := Pick(RANDOM_VALUES) + '; no space before';
    5: Result := Pick(RANDOM_VALUES) + #9 + '; a tab';
    6: Result := 'nickreg/baza' + #$B9#$9C + '.dat';
    7: Result := 'nickreg/' + #$C5#$BC#$C3#$B3#$C5#$82#$77 + '.dat';
    8: Result := '; only a comment';
  else
    Result := Pick(RANDOM_VALUES);
  end;
end;

function RandomKey: string;
begin
  Result := Pick(OLD_KEYS);
  case Random(6) of
    0: Result := LowerCase(Result);
    1: Result := UpperCase(Result);
    2: Result := 'Unknown' + Result;
  end;
end;

function RandomFile: AnsiString;
var
  n, k: LongInt;
  Line: string;
begin
  Result := '';
  if Random(5) = 0 then Result := #$EF#$BB#$BF;
  n := 1 + Random(40);
  for k := 1 to n do
  begin
    case Random(14) of
      0: Line := '[' + Pick(['General', 'Geo', 'Visits', 'MySQL', 'Retention', 'PlayerCommands', 'X']) + ']';
      1: Line := '; ' + RandomKey + ' = ' + RandomValue;
      2: Line := '# a comment ' + #$B9#$EA;
      3: Line := '';
      4: Line := '= ' + RandomValue;
      5: Line := 'a line without the sign';
      6: Line := '   ' + RandomKey + '   =   ' + RandomValue + '   ';
      7: Line := RandomKey + '=' + RandomValue;
      8: Line := #9 + RandomKey + #9 + '=' + #9 + RandomValue;
    else
      Line := RandomKey + ' = ' + RandomValue;
    end;
    Result := Result + Line;
    if (k < n) or (Random(3) > 0) then Result := Result + RandomEol;
  end;
end;

{ the files written by hand: every key with a valid value, and the cases of the format }
function CuratedFiles: TStringList;
var
  S: AnsiString;
  k: LongInt;
begin
  Result := TStringList.Create;
  Result.Add('');
  S := '';
  for k := 0 to High(OLD_KEYS) do S := S + OLD_KEYS[k] + ' = ' + RANDOM_VALUES[k mod 18] + #13#10;
  Result.Add(S);
  Result.Add(StringReplace(S, #13#10, #10, [rfReplaceAll]));
  Result.Add(StringReplace(S, #13#10, #13, [rfReplaceAll]));
  Result.Add(#$EF#$BB#$BF + '; zażółć gęślą jaźń' + #13#10 + 'DatabaseFile = nickreg/' + #$C5#$BC#$C3#$B3#$C5#$82#$77 +
    '.dat' + #13#10 + 'Engine = mirror ; local | mirror | mysql' + #13#10);
  Result.Add('DatabaseFile = nickreg/baza' + #$B9#$9C + '.dat' + #13#10 + 'Engine = MYSQL' + #13#10);
  Result.Add('[Geo]' + #13#10 + 'RefreshDays = 120' + #13#10 + '[Steam]' + #13#10 + 'RefreshDays = 7' + #13#10);
  Result.Add('MysqlPassword = "a;b c"' + #13#10 + 'SteamApiKey = ; empty = no Steam' + #13#10 +
    'PlayerVisits = anybody' + #13#10 + 'PlayerNames = own' + #13#10 + 'PlayerHelp = bad' + #13#10);
  Result.Add('VisitKeepCount = 201' + #13#10 + 'AddressDays = -1' + #13#10 + 'MultiAccountMinSignals = 6' + #13#10 +
    'MultiAccountMinSignals = 7' + #13#10 + 'SaveIntervalMinutes = 0' + #13#10 + 'NoSuchKey = 1' + #13#10);
  Result.Add('AddressDays = 30' + #0 + 'junk' + #13#10 + 'NameDays = 5');
  Result.Add('ColorMain = $FF0000' + #13#10 + 'ColorInfo = 255' + #13#10 + 'ColorData = red' + #13#10);
end;

procedure TestSameReading;
var
  Files: TStringList;
  Info: TSearchRec;
  k, n, Bad: LongInt;
  D, First: string;
begin
  if OldLib = NilHandle then
  begin
    Note('no library of 2.1.1 given: the comparison with it is left out');
    Exit;
  end;
  Files := CuratedFiles;
  try
    { the example configurations and the settings.ini of the release }
    if FindFirst(RootDir + 'Example-configs' + PathDelim + '*.ini', faAnyFile, Info) = 0 then
    begin
      repeat
        Files.Add(ReadBytes(RootDir + 'Example-configs' + PathDelim + Info.Name));
      until FindNext(Info) <> 0;
      FindClose(Info);
    end;
    if FileExists(RootDir + 'settings.ini') then Files.Add(ReadBytes(RootDir + 'settings.ini'));
    RandSeed := 2026121;
    for k := 1 to 600 do Files.Add(RandomFile);
    n := 0;
    Bad := 0;
    First := '';
    for k := 0 to Files.Count - 1 do
    begin
      { 2.1.1 counts the keys that came after it as unknown, so their lines are left out }
      D := Differences(WithoutNewKeys(Files[k]));
      Inc(n);
      if D <> '' then
      begin
        Inc(Bad);
        if First = '' then First := Format('file %d: %s', [k, D]);
      end;
    end;
    if First <> '' then Note(First);
    Check(Format('%d files are read by 2.3.0 exactly as by 2.1.1 (values, out of range, unknown)', [n]),
      (Bad = 0) and (n > 600));
  finally Files.Free; end;
end;

{ ---------------- 2. [Website] ---------------- }

procedure TestWebsiteKeys;
begin
  LoadNew('');
  Check('[Website] defaults: WebCommands 1, WebState 1, WebSettings 0, WebVerdicts 0, WebRetentionFloor 30',
    (NI('webcommands') = 1) and (NI('webstate') = 1) and (NI('websettings') = 0) and (NI('webverdicts') = 0) and (NI('webretentionfloor') = 30));
  LoadNew('[Website]' + #13#10 + 'WebCommands = 2' + #13#10 + 'WebState = 0' + #13#10 + 'WebSettings = 1' + #13#10 + 'WebVerdicts = yes' + #13#10 +
    'WebRetentionFloor = 60' + #13#10);
  Check('[Website] read from the file', (NI('webcommands') = 2) and (NI('webstate') = 0) and (NI('websettings') = 1) and (NI('webverdicts') = 1) and
    (NI('webretentionfloor') = 60) and (Pos('(0 out of range, 0 unknown)', NS('message')) > 0));
  LoadNew('WebRetentionFloor = 0' + #13#10 + 'WebCommands = 3' + #13#10 + 'WebSettings = maybe' + #13#10);
  Check('[Website] out of range: the built-in value, and counted', (NI('webretentionfloor') = 30) and
    (NI('webcommands') = 1) and (NI('websettings') = 0) and (Pos('(3 out of range, 0 unknown)', NS('message')) > 0));
end;

{ ---------------- 3. the lists ---------------- }

function JsonOf(const Text: AnsiString): TJSONObject;
var
  D: TJSONData;
begin
  LoadNew(Text);
  D := GetJSON(StrPas(SettingsJson()));
  if D is TJSONObject then Result := TJSONObject(D)
  else
  begin
    D.Free;
    Result := nil;
  end;
end;

{ the keys of ApplySettingTo in af_settings.inc, lower case }
function ParserKeys: TStringList;
var
  L: TStringList;
  k, p, q: LongInt;
  Inside: Boolean;
  Line: string;
begin
  Result := TStringList.Create;
  Result.Sorted := True;
  Result.Duplicates := dupAccept;
  L := TStringList.Create;
  try
    L.LoadFromFile(SrcDir + 'af_settings.inc');
    Inside := False;
    for k := 0 to L.Count - 1 do
    begin
      Line := L[k];
      if Copy(Line, 1, 24) = 'procedure ApplySettingTo' then Inside := True
      else if Inside and (Line = 'end;') then Break;
      if not Inside then Continue;
      p := Pos('K = ''', Line);
      while p > 0 do
      begin
        q := Pos('''', Copy(Line, p + 5, MaxInt));
        if q = 0 then Break;
        Result.Add(Copy(Line, p + 5, q - 1));
        Line := Copy(Line, p + 5 + q, MaxInt);
        p := Pos('K = ''', Line);
      end;
    end;
  finally L.Free; end;
end;

procedure TestLists;
var
  O, Item: TJSONObject;
  Keys, Ro: TJSONArray;
  k, j, Found, Wrong: LongInt;
  E: TExpected;
  Parser, Listed: TStringList;
  Txt, Name, Why: string;
  Secrets: Boolean;
begin
  O := JsonOf('[MySQL]' + #13#10 + 'MysqlUser = tester-user' + #13#10 + 'MysqlPassword = "Secr3t;Pass"' + #13#10 +
    'SteamApiKey = 0123456789ABCDEF0123456789ABCDEF' + #13#10 + 'MysqlHost = db.example.test' + #13#10 +
    '[Website]' + #13#10 + 'WebRetentionFloor = 45' + #13#10);
  if O = nil then
  begin
    Check('Get_Settings_Json gives JSON', False);
    Exit;
  end;
  try
    Txt := O.AsJSON;
    Keys := O.Arrays['keys'];
    Ro := O.Arrays['readonly'];
    Check(Format('the list of a website has 33 keys (%d), the list it never changes 56 (%d)', [Keys.Count, Ro.Count]),
      (Keys.Count = 33) and (Ro.Count = 56));
    Wrong := 0;
    Why := '';
    for k := 0 to High(EXPECTED) do
    begin
      E := EXPECTED[k];
      Found := -1;
      for j := 0 to Keys.Count - 1 do
        if (TJSONObject(Keys[j]).Strings['section'] = E.Section) and (TJSONObject(Keys[j]).Strings['key'] = E.Key) then
          Found := j;
      if Found < 0 then
      begin
        Inc(Wrong);
        if Why = '' then Why := E.Section + '.' + E.Key + ' is missing';
        Continue;
      end;
      Item := TJSONObject(Keys[Found]);
      if (Item.Strings['type'] <> E.Kind) or (Item.Strings['def'] <> E.Def) or (Item.Strings['class'] <> E.Cls) or
         (Item.Strings['value'] <> E.Def) or Item.Booleans['set'] then
      begin
        Inc(Wrong);
        if Why = '' then Why := E.Key + ': ' + Item.AsJSON;
        Continue;
      end;
      if (E.Kind = 'int') and ((Item.Integers['min'] <> E.Lo) or (Item.Integers['max'] <> E.Hi)) then
      begin
        Inc(Wrong);
        if Why = '' then Why := E.Key + ' range: ' + Item.AsJSON;
        Continue;
      end;
      if (E.Kind = 'choice') and (Item.Arrays['choices'].AsJSON <> '["off", "self", "all"]') then
      begin
        Inc(Wrong);
        if Why = '' then Why := E.Key + ' choices: ' + Item.AsJSON;
        Continue;
      end;
      if ((E.Floor = -1) and (Item.Find('floor') <> nil)) or ((E.Floor = 0) and (Item.Integers['floor'] <> 45)) or
         ((E.Floor > 0) and (Item.Integers['floor'] <> E.Floor)) then
      begin
        Inc(Wrong);
        if Why = '' then Why := E.Key + ' floor: ' + Item.AsJSON;
      end;
    end;
    if Why <> '' then Note(Why);
    Check('every key of the list has its section, type, range, choices, default, class and floor (Appendix A)',
      Wrong = 0);

    { completeness: every key of the parser on exactly one of the two lists }
    Parser := ParserKeys;
    Listed := TStringList.Create;
    try
      Listed.Sorted := True;
      Listed.Duplicates := dupAccept;
      for j := 0 to Keys.Count - 1 do Listed.Add(LowerCase(TJSONObject(Keys[j]).Strings['key']));
      for j := 0 to Ro.Count - 1 do Listed.Add(LowerCase(TJSONObject(Ro[j]).Strings['key']));
      Wrong := 0;
      Why := '';
      for k := 0 to Parser.Count - 1 do
      begin
        Found := 0;
        for j := 0 to Listed.Count - 1 do
          if Listed[j] = Parser[k] then Inc(Found);
        if Found <> 1 then
        begin
          Inc(Wrong);
          if Why = '' then Why := Format('%s is on %d lists', [Parser[k], Found]);
        end;
      end;
      for j := 0 to Listed.Count - 1 do
        if Parser.IndexOf(Listed[j]) < 0 then
        begin
          Inc(Wrong);
          if Why = '' then Why := Listed[j] + ' is listed but the parser does not know it';
        end;
      if Why <> '' then Note(Why);
      Check(Format('completeness: each of the %d keys of the parser is on exactly one of the two lists', [Parser.Count]),
        (Wrong = 0) and (Parser.Count = 89) and (Listed.Count = 89));
    finally
      Parser.Free;
      Listed.Free;
    end;

    { the secrets: only whether they are set }
    Secrets := True;
    for j := 0 to Ro.Count - 1 do
    begin
      Item := TJSONObject(Ro[j]);
      Name := Item.Strings['key'];
      if (Name = 'MysqlUser') or (Name = 'MysqlPassword') or (Name = 'SteamApiKey') then
        Secrets := Secrets and (Item.Find('value') = nil) and Item.Booleans['secret'] and Item.Booleans['set'];
    end;
    Check('the database user, its password and the Steam key are shown only as "set"', Secrets and
      (Pos('Secr3t', Txt) = 0) and (Pos('0123456789ABCDEF', Txt) = 0) and (Pos('tester-user', Txt) = 0));
    Check('a value that is not secret is shown (MysqlHost)', Pos('db.example.test', Txt) > 0);
    Check('the switches of [Website] are in the JSON', (O.Objects['website'].Integers['WebRetentionFloor'] = 45) and
      (O.Objects['website'].Integers['WebSettings'] = 0));
  finally O.Free; end;
end;

{ ---------------- 4. the hash ---------------- }

procedure TestHash;
var
  O: TJSONObject;
  Text: AnsiString;
  P, H1: string;
  D: TJSONData;
  Ok: Boolean;
  k, Floor: LongInt;
begin
  Text := '; a file' + #13#10 + 'LastVisitsRows = 300' + #13#10;
  O := JsonOf(Text);
  try
    H1 := O.Strings['hash'];
    Check('the hash is the SHA-1 of the bytes of the file, and the file is the one in use',
      (H1 = Sha1Hex(Text)) and O.Booleans['active'] and (O.Integers['warnings'] = 0));
  finally O.Free; end;
  { changed on the disk after it was read }
  P := WorkDir + 'afcore-settings.ini';
  WriteBytes(P, Text + 'LastVisitsRows = 400' + #13#10);
  D := GetJSON(StrPas(SettingsJson()));
  try
    O := TJSONObject(D);
    Check('a file changed after the start has another hash and is not the one in use',
      (O.Strings['hash'] <> H1) and (O.Strings['hash'] = Sha1Hex(ReadBytes(P))) and not O.Booleans['active']);
  finally D.Free; end;
  O := JsonOf(#$EF#$BB#$BF + 'Nonsense = 1' + #13#10 + 'LastVisitsRows = 3' + #13#10);
  try
    Check('the lines the parser did not take are counted (warnings 2)', O.Integers['warnings'] = 2);
  finally O.Free; end;

  { [Website] as the file says it and as this server uses it since its start (a change of
    [Website] needs a new start), and the floor a request is held to: the one in use }
  O := JsonOf('[Website]' + #13#10 + 'WebSettings = 0' + #13#10 + 'WebRetentionFloor = 30' + #13#10);
  O.Free;
  WriteBytes(P, '[Website]' + #13#10 + 'WebSettings = 1' + #13#10 + 'WebRetentionFloor = 90' + #13#10);
  Ok := False;
  Floor := -1;
  D := GetJSON(StrPas(SettingsJson()));
  try
    try
      O := TJSONObject(D);
      for k := 0 to O.Arrays['keys'].Count - 1 do
        if TJSONObject(O.Arrays['keys'].Items[k]).Strings['key'] = 'AddressDays' then
          Floor := TJSONObject(O.Arrays['keys'].Items[k]).Integers['floor'];
      Ok := (O.Objects['website'].Integers['WebSettings'] = 1) and
        (O.Objects['website'].Integers['WebRetentionFloor'] = 90) and
        (O.Objects['website_in_use'].Integers['WebSettings'] = 0) and
        (O.Objects['website_in_use'].Integers['WebRetentionFloor'] = 30) and (Floor = 30);
    except
      Ok := False;
    end;
  finally D.Free; end;
  Check(Format('[Website] of the file (1, 90) and in use (0, 30); the floor of AddressDays in use (%d)', [Floor]), Ok);

  { the SHA-1 of settings.ini of the release, as the library has it: compare it with sha1sum, since
    on Linux this test computes it with the library's own unit }
  if FileExists(RootDir + 'settings.ini') then
  begin
    NLoad(PChar(RootDir + 'settings.ini'));
    D := GetJSON(StrPas(SettingsJson()));
    try
      Note('sha1 ' + TJSONObject(D).Strings['hash'] + ' ' + RootDir + 'settings.ini');
      Check('the hash of settings.ini of the release is its SHA-1', TJSONObject(D).Strings['hash'] =
        Sha1Hex(ReadBytes(RootDir + 'settings.ini')));
    finally D.Free; end;
  end;
  LoadNew('');
end;

{ ---------------- 5. changes of the text ---------------- }

{ True when the change is made; NewText the file afterwards }
function Edit(const Text, Changes: AnsiString; Shared: Boolean; out Res, Ch, Warn, NewText: string): Boolean;
var
  S: string;
  p: LongInt;
begin
  S := StrPas(EditPreview(PChar(Text), PChar(Changes), Shared));
  Ch := '';
  Warn := '';
  NewText := '';
  p := Pos(#10, S);
  if p = 0 then
  begin
    Res := S;
    Result := False;
    Exit;
  end;
  Res := Copy(S, 1, p - 1);
  S := Copy(S, p + 1, MaxInt);
  p := Pos(#10, S);
  Ch := Copy(S, 1, p - 1);
  S := Copy(S, p + 1, MaxInt);
  p := Pos(#10, S);
  Warn := Copy(S, 1, p - 1);
  NewText := Copy(S, p + 1, MaxInt);
  Result := Copy(Res, 1, 5) = 'done:';
end;

function Refused(const Text, Changes: AnsiString; Shared: Boolean; const Words: string): Boolean;
var
  Res, Ch, Warn, NewText: string;
begin
  Result := not Edit(Text, Changes, Shared, Res, Ch, Warn, NewText) and (Copy(Res, 1, 8) = 'refused:') and
    (Pos(Words, Res) > 0);
  if not Result then Note('answer: ' + Res);
end;

procedure TestEdits;
const
  CRLF_FILE = '; AntiFake settings' + #13#10 + '[Visits]' + #13#10 + 'VisitKeepDays = 365' + #13#10 +
    'LastVisitsRows = 500   ; rows of /lastvisits' + #13#10 + #13#10 + '[Geo]' + #13#10 + 'Enabled = 1' + #13#10 +
    'RefreshDays = 90' + #13#10 + 'GeoKeepDays = 365' + #13#10 + #13#10 + '[PlayerCommands]' + #13#10 +
    'PlayerVisits = self' + #13#10;
var
  Res, Ch, Warn, NewText, Want, LfFile, Two: string;
  Ok: Boolean;
begin
  LoadNew('');   { the floor of the edits: the built-in 30 }
  Ok := Edit(CRLF_FILE, 'Visits.LastVisitsRows=600', False, Res, Ch, Warn, NewText);
  Want := StringReplace(CRLF_FILE, 'LastVisitsRows = 500   ;', 'LastVisitsRows = 600   ;', []);
  Check('CRLF: one value changes, the comment behind it and every other byte stay', Ok and (NewText = Want));
  Check('the changes are told (old, new, set)', Pos('"Visits.LastVisitsRows": {"old": "500", "old_set": true, "new": "600", ' +
    '"new_set": true}', Ch) > 0);
  LfFile := StringReplace(CRLF_FILE, #13#10, #10, [rfReplaceAll]);
  Ok := Edit(LfFile, 'Visits.LastVisitsRows=600', False, Res, Ch, Warn, NewText);
  Check('LF stays LF', Ok and (NewText = StringReplace(Want, #13#10, #10, [rfReplaceAll])));
  Ok := Edit(#$EF#$BB#$BF + CRLF_FILE, 'Visits.LastVisitsRows=600', False, Res, Ch, Warn, NewText);
  Check('a BOM stays', Ok and (NewText = #$EF#$BB#$BF + Want));
  Ok := Edit(CRLF_FILE + 'RefreshDays = 120' + #13#10, 'Geo.RefreshDays=200', False, Res, Ch, Warn, NewText);
  Check('a key in two places: the last one (the one the parser keeps) changes, the first stays',
    Ok and (Pos('RefreshDays = 90' + #13#10, NewText) > 0) and (Pos('RefreshDays = 200' + #13#10, NewText) > 0) and
    (Pos('RefreshDays = 120', NewText) = 0));
  Ok := Edit(CRLF_FILE, 'Visits.VisitCooldownMinutes=5', False, Res, Ch, Warn, NewText);
  Check('a key the file does not have goes to the end of its section',
    Ok and (Pos('LastVisitsRows = 500   ; rows of /lastvisits' + #13#10 + 'VisitCooldownMinutes = 5' + #13#10 + #13#10 +
    '[Geo]', NewText) > 0));
  Check('and the change says it was not set before', Pos('"old": "10", "old_set": false, "new": "5", "new_set": true', Ch) > 0);
  Ok := Edit(CRLF_FILE, 'Steam.SteamRefreshDays=14', False, Res, Ch, Warn, NewText);
  Check('a section the file does not have is added at the end',
    Ok and (NewText = CRLF_FILE + #13#10 + '[Steam]' + #13#10 + 'SteamRefreshDays = 14' + #13#10));
  Ok := Edit('LastVisitsRows = 500', 'Visits.LastVisitsRows=700', False, Res, Ch, Warn, NewText);
  Check('a file without a line end at the end keeps it so', Ok and (NewText = 'LastVisitsRows = 700'));
  Ok := Edit('[Visits]' + #13#10 + 'LastVisitsRows = 500', 'Visits.VisitCooldownMinutes=3', False, Res, Ch, Warn, NewText);
  Check('a line added after the last line of such a file', Ok and
    (NewText = '[Visits]' + #13#10 + 'LastVisitsRows = 500' + #13#10 + 'VisitCooldownMinutes = 3'));
  Two := CRLF_FILE + 'LastVisitsRows = 800' + #13#10;
  Ok := Edit(Two, 'Visits.LastVisitsRows', False, Res, Ch, Warn, NewText);
  Check('back to the built-in value: every line of the key becomes a comment',
    Ok and (Pos('; LastVisitsRows = 500   ;', NewText) > 0) and (Pos('; LastVisitsRows = 800', NewText) > 0) and
    (Pos('"new": "500", "new_set": false', Ch) > 0));
  Ok := Edit(CRLF_FILE, 'PlayerCommands.PlayerVisits=all' + #10 + 'Geo.Enabled=no', False, Res, Ch, Warn, NewText);
  Check('a reach is written as a word, a switch as 0 or 1', Ok and (Pos('PlayerVisits = all' + #13#10, NewText) > 0) and
    (Pos('Enabled = 0' + #13#10, NewText) > 0));
  Ok := Edit('LastVisitsRows = ; the rows' + #13#10, 'Visits.LastVisitsRows=50', False, Res, Ch, Warn, NewText);
  Check('an empty value in front of a comment', Ok and (NewText = 'LastVisitsRows = 50 ; the rows' + #13#10));
  Ok := Edit(CRLF_FILE, 'Geo.RefreshDays=400', False, Res, Ch, Warn, NewText);
  Check('a cross rule gives a warning (GeoKeepDays not longer than RefreshDays)', Ok and (Pos('GeoKeepDays 365', Warn) > 0) and
    (Pos('RefreshDays 400', Warn) > 0));
  Ok := Edit(CRLF_FILE, 'Retention.AddressDays=400', True, Res, Ch, Warn, NewText);
  Check('a shared value is added to its section (a new one here), with the warning of GeoKeepDays < AddressDays',
    Ok and (Pos('[Retention]' + #13#10 + 'AddressDays = 400', NewText) > 0) and (Pos('shorter than AddressDays 400', Warn) > 0));

  Check('refused: a key that is not on the list', Refused(CRLF_FILE, 'MySQL.MysqlHost=evil.example', False, 'not a setting'));
  Check('refused: a key the parser does not know at all', Refused(CRLF_FILE, 'Geo.NoSuchKey=1', False, 'not a setting'));
  Check('refused: a value of every server sent as a value of one server', Refused(CRLF_FILE, 'Retention.AddressDays=400', False,
    'one value for every server'));
  Check('refused: a value of one server sent as a value of every server', Refused(CRLF_FILE, 'Visits.LastVisitsRows=600', True,
    'belongs to one server'));
  Check('refused: out of range', Refused(CRLF_FILE, 'Visits.LastVisitsRows=5', False, 'is not a whole number from 10 to 5000'));
  Check('refused: not a number', Refused(CRLF_FILE, 'Visits.LastVisitsRows=many', False, 'is not a whole number'));
  Check('refused: a reach that is not off, self or all', Refused(CRLF_FILE, 'PlayerCommands.PlayerVisits=anybody', False,
    'off, self or all'));
  Check('refused: MultiAccountMinSignals 5 (the file takes it, a website not)', Refused(CRLF_FILE,
    'MultiAccounts.MultiAccountMinSignals=5', False, 'from 1 to 4'));
  Check('refused: days under the floor (5 < 30)', Refused(CRLF_FILE, 'Retention.AddressDays=5', True, 'under the floor'));
  Check('refused: a counter under 10', Refused(CRLF_FILE, 'Visits.VisitKeepCount=5', True, 'too few'));
  Check('allowed: 0 days (for ever) and the floor itself', Edit(CRLF_FILE, 'Retention.NameDays=0' + #10 +
    'Retention.HwidDays=30', True, Res, Ch, Warn, NewText));
  Check('refused: a shared value without a value', Refused(CRLF_FILE, 'Retention.AddressDays', True, 'needs a value'));
  Check('refused: a key named twice', Refused(CRLF_FILE, 'Visits.LastVisitsRows=600' + #10 + 'visits.lastvisitsrows=700', False,
    'named twice'));
  Check('refused: nothing to change', Refused(CRLF_FILE, 'Visits.LastVisitsRows=500', False, 'nothing to change'));
  Check('refused: no setting named', Refused(CRLF_FILE, '   ' + #10, False, 'names no setting'));
  LoadNew('WebRetentionFloor = 90' + #13#10);
  Check('the floor is the WebRetentionFloor of the server (60 < 90)', Refused(CRLF_FILE, 'Retention.AddressDays=60', True,
    'WebRetentionFloor = 90'));
  LoadNew('');
end;

{ ---------------- 6. the retention in effect ---------------- }

function Ret(const Own, Others: string): string;
begin
  Result := StrPas(RetPreview(PChar(Own), PChar(Others)));
end;

procedure TestRetention;
begin
  Check('alone: the own limits (VisitKeepCount 0 is 200)', (Ret(RET_DEFAULT, '') = RET_DEFAULT) and
    (Ret(StringReplace(RET_DEFAULT, 'VisitKeepCount=50', 'VisitKeepCount=0', []), '') =
     StringReplace(RET_DEFAULT, 'VisitKeepCount=50', 'VisitKeepCount=200', [])));
  Check('a longer limit of another server wins',
    Ret(RET_DEFAULT, 'AddressDays=365;MaxAddresses=40;NameDays=0;HwidDays=0;VisitKeepDays=30;VisitKeepCount=100;GeoKeepDays=400') =
    'AddressDays=365;MaxAddresses=50;NameDays=0;HwidDays=0;VisitKeepDays=365;VisitKeepCount=100;GeoKeepDays=400');
  Check('0 (for ever) of another server wins over any number',
    Ret('AddressDays=180;MaxAddresses=50;NameDays=30;HwidDays=30;VisitKeepDays=365;VisitKeepCount=50;GeoKeepDays=365',
      'AddressDays=0;MaxAddresses=0;NameDays=0;HwidDays=60;VisitKeepDays=0;VisitKeepCount=0;GeoKeepDays=0') =
    'AddressDays=0;MaxAddresses=0;NameDays=0;HwidDays=60;VisitKeepDays=0;VisitKeepCount=200;GeoKeepDays=0');
  Check('three servers: the most of all of them',
    Ret('AddressDays=30;MaxAddresses=10;NameDays=30;HwidDays=30;VisitKeepDays=30;VisitKeepCount=10;GeoKeepDays=30',
      'AddressDays=60;MaxAddresses=20;NameDays=60;HwidDays=60;VisitKeepDays=60;VisitKeepCount=20;GeoKeepDays=60|' +
      'AddressDays=90;MaxAddresses=15;NameDays=45;HwidDays=90;VisitKeepDays=45;VisitKeepCount=30;GeoKeepDays=90') =
    'AddressDays=90;MaxAddresses=20;NameDays=60;HwidDays=90;VisitKeepDays=60;VisitKeepCount=30;GeoKeepDays=90');
  Check('a server that published nothing holds the cutting', (Ret(RET_DEFAULT, 'none') = 'hold') and
    (Ret(RET_DEFAULT, RET_DEFAULT + '|AddressDays=1') = 'hold'));
  Check('own limits that cannot be read: bad', Ret('AddressDays=x', '') = 'bad');
end;

{ ---------------- 7. the guard of the cleanup ---------------- }

{ why it is not known how a server with these lines should work, as the cleanup says it; '' when it is }
function SetupOf(const Lines: string): string;
var
  p: LongInt;
begin
  LoadNew(Lines + #13#10);
  RunMaint(True);
  Result := StrPas(MaintReport());
  p := Pos('trimming paused: ', Result);
  if p = 0 then Exit('');
  Delete(Result, 1, p + 16);
  Result := Copy(Result, 1, Pos(' - nothing is cut', Result) - 1);
end;

procedure TestGuard;
var
  R: string;
  Done: Boolean;
  {$IFDEF WINDOWS}F: TFileStream;{$ENDIF}
begin
  LoadNew('[MySQL]' + #13#10 + 'Engine = mysql' + #13#10 + 'MysqlHost = 127.0.0.1' + #13#10 + 'MysqlPort = 1' + #13#10 +
    'MysqlServerId = 3' + #13#10);
  Done := RunMaint(False);
  R := StrPas(MaintReport());
  Check('Engine = mysql: the first cleanup of a run waits for the first exchange',
    (not Done) and (R = 'cleanup: waits for the first exchange with the shared database'));
  RunMaint(True);
  R := StrPas(MaintReport());
  Check('and one forced before it trims nothing (' + R + ')',
    Pos('cleanup: nothing trimmed - trimming waits for the first exchange', R) = 1);
  LoadNew('');
  RunMaint(True);
  R := StrPas(MaintReport());
  Check('Engine = local: the cleanup runs as before', Pos('cleanup: 0 addresses, 0 names', R) = 1);
  Check('and counts the visits it cuts', Pos(' computers, 0 visits, ', R) > 0);
  { a limit of keeping data that is no number, or empty, holds the cutting and is named }
  LoadNew('VisitKeepCount = 10O' + #13#10 + 'AddressDays =' + #13#10);
  RunMaint(True);
  R := StrPas(MaintReport());
  Check('a typo in VisitKeepCount and an empty AddressDays: nothing is cut, both named (' + R + ')',
    Pos('cleanup: nothing trimmed - trimming paused: settings.ini has no valid value for AddressDays, VisitKeepCount', R) = 1);
  LoadNew('VisitKeepCount = 10O' + #13#10 + 'VisitKeepCount = 100' + #13#10);
  RunMaint(True);
  R := StrPas(MaintReport());
  Check('a later valid line of the key ends the hold', Pos('cleanup: 0 addresses, 0 names', R) = 1);
  { a limit mistyped by a letter or two is that limit without a valid value; any other name is only told }
  LoadNew('AdressDays = 0' + #13#10 + 'Colour = 1' + #13#10);
  RunMaint(True);
  R := StrPas(MaintReport());
  Check('AdressDays: nothing is cut, both names told (' + R + ')', Pos('cleanup: nothing trimmed - trimming paused: ' +
    'settings.ini has no valid value for AddressDays (AdressDays is not a key) - ', R) = 1);
  R := StrPas(NStr(PChar('message')));
  Check('the start names the keys it does not know (' + R + ')',
    (Pos('settings read (0 out of range, 2 unknown)', R) = 1) and (Pos('; not a key: AdressDays, Colour', R) > 0));
  LoadNew('AdressDays = 0' + #13#10 + 'AddressDays = 90' + #13#10 + 'a=1' + #13#10 + 'b=1' + #13#10 + 'c=1' + #13#10);
  RunMaint(True);
  Check('a limit that is there holds nothing, nor does a name like no limit',
    Pos('cleanup: 0 addresses, 0 names', StrPas(MaintReport())) = 1);
  Check('three names at most', Pos('; not a key: AdressDays, a, b, ...', StrPas(NStr(PChar('message')))) > 0);
  { it is not known how this server should work: the file alone, and nothing is cut }
  Check('an Engine that is none (' + SetupOf('Engine = mysq') + ')',
    SetupOf('Engine = mysq') = 'Engine = mysq is none of local, mirror, mysql');
  Check('Engine = mysql with a MysqlServerId that is no number, before or behind it',
    (SetupOf('Engine = mysql' + #13#10 + 'MysqlHost = 127.0.0.1' + #13#10 + 'MysqlServerId = 2x') =
     'MysqlServerId = 2x is not a number from 1 to 100000') and
    (SetupOf('MysqlServerId = 2x' + #13#10 + 'Engine = mysql') = 'MysqlServerId = 2x is not a number from 1 to 100000') and
    (NInt(PChar('engine')) = 0));
  Check('the same with Engine = mirror, and with nothing behind the =',
    (SetupOf('Engine = mirror' + #13#10 + 'MysqlServerId = 2x') = 'MysqlServerId = 2x is not a number from 1 to 100000') and
    (Pos('MysqlServerId = ', SetupOf('Engine = mirror' + #13#10 + 'MysqlServerId =')) = 1));
  Check('not with Engine = local, nor when a later line is right, nor without the lines',
    (SetupOf('Engine = local' + #13#10 + 'MysqlServerId = 2x') = '') and
    (SetupOf('Engine = mysq' + #13#10 + 'Engine = local') = '') and
    (SetupOf('Engine = mirror' + #13#10 + 'MysqlServerId = 2x' + #13#10 + 'MysqlServerId = 2') = '') and (SetupOf('') = ''));
  R := StrPas(NStr(PChar('message')));
  {$IFDEF WINDOWS}
  WriteBytes(WorkDir + 'afcore-settings.ini', 'AddressDays = 1');
  F := TFileStream.Create(WorkDir + 'afcore-settings.ini', fmOpenReadWrite or fmShareExclusive);
  try
    Done := NLoad(PChar(WorkDir + 'afcore-settings.ini'));
  finally F.Free; end;
  RunMaint(True);
  Check('a settings.ini that cannot be read: said, and nothing is cut', (not Done) and
    (Pos('settings.ini cannot be read: the built-in values are used, nothing is cut', StrPas(NStr(PChar('message')))) = 1) and
    (Pos('cleanup: nothing trimmed - trimming paused: settings.ini cannot be read', StrPas(MaintReport())) = 1));
  {$ENDIF}
  LoadNew('');
end;

{ ---------------- 8. the mark of the server in a visit ---------------- }

type
  TVisitMark = record
    IP: string;
    Servers: Word;
    Seconds: LongInt;
  end;

{ every visit of the saved file, in the order of the accounts }
function SavedVisits(const Path: string): TStringList;
var
  Buf: AnsiString;
  P, Count, i, k, n, VCount: LongInt;
  W: Word;
  Magic: LongWord;
  IP: string;
  Secs: LongInt;
begin
  Result := TStringList.Create;
  Buf := ReadBytes(Path);
  if Length(Buf) < 12 then Exit;
  Move(Buf[9], Count, 4);
  P := 13;
  for i := 0 to Count - 1 do
  begin
    n := 0;
    for k := 0 to 3 do
    begin
      Move(Buf[P + 192 + k * 2], W, 2);
      Inc(n, W);
    end;
    Inc(P, 200 + n * 109);
  end;
  Move(Buf[P], n, 4);
  Inc(P, 4 + n * 515);
  Move(Buf[P], Magic, 4);
  if Magic <> $53545356 then Exit;
  Move(Buf[P + 4], n, 4);
  Inc(P, 8);
  for i := 0 to n - 1 do
  begin
    Move(Buf[P], VCount, 4);
    Inc(P, 4);
    for k := 0 to VCount - 1 do
    begin
      IP := StrPas(PChar(@Buf[P + 12]));
      Move(Buf[P + 8], Secs, 4);
      Move(Buf[P + 90], W, 2);
      Result.Add(Format('%d|%s|%d|%d', [i, IP, Secs, W]));
      Inc(P, 92);
    end;
  end;
end;

procedure LoadLocal(Id: LongInt);
begin
  LoadNew('DatabaseFile = ' + WorkDir + 'afcore.dat' + #13#10 + 'Engine = local' + #13#10 + 'MysqlServerId = ' +
    IntToStr(Id) + #13#10 + 'VisitCooldownMinutes = 10' + #13#10 + 'JournalSeconds = 0' + #13#10);
end;

function SaveAndRead(const Db: string): TStringList;
var
  T: LongInt;
begin
  StartSave(PChar(Db));
  Sleep(50);
  T := 0;
  while (T < 600) and SaveBusy() do begin Sleep(20); Inc(T); end;
  Result := SavedVisits(Db);
end;

procedure TestServerMark;
var
  T, Idx: LongInt;
  V: TStringList;
  Db: string;
begin
  Db := WorkDir + 'afcore.dat';
  DeleteFile(Db);
  LoadLocal(3);
  StartLoad(PChar(Db));
  T := 0;
  while (T < 600) and not LoadDone() do begin Sleep(20); Inc(T); end;
  Idx := Login(PChar('MarkPlayer'), PChar(''), PChar('HWMARK01'), PChar('10.9.9.1'), True);
  VisitNote(Idx, PChar('MarkPlayer'), PChar('HWMARK01'), PChar('10.9.9.1'), 60);
  V := SaveAndRead(Db);
  try
    Check('a new visit carries the bit of its server (server 3: 4)', (V.Count = 1) and
      (V[0] = Format('%d|10.9.9.1|60|4', [Idx])));
  finally V.Free; end;
  LoadLocal(5);
  VisitNote(Idx, PChar('MarkPlayer'), PChar('HWMARK01'), PChar('10.9.9.1'), 30);
  LoadLocal(17);
  VisitNote(Idx, PChar('MarkPlayer'), PChar('HWMARK01'), PChar('10.9.9.2'), 20);
  VisitNote(Idx, PChar('MarkPlayer'), PChar('HWMARK01'), PChar('10.9.9.2'), 5);
  LoadLocal(16);
  VisitNote(Idx, PChar('MarkPlayer'), PChar('HWMARK01'), PChar('10.9.9.2'), 5);
  LoadLocal(1);
  VisitNote(Idx, PChar('MarkPlayer'), PChar('HWMARK01'), PChar('10.9.9.3'), 1);
  V := SaveAndRead(Db);
  try
    Note('visits (account|address|seconds|servers): ' + StringReplace(Trim(V.Text), LineEnding, '  ', [rfReplaceAll]));
    Check('a visit that goes on on another server gets its bit too (servers 3 and 5: 4 + 16)', (V.Count >= 1) and
      (V[0] = Format('%d|10.9.9.1|90|20', [Idx])));
    Check('server 17 marks nothing, server 16 is the last bit (32768)', (V.Count >= 2) and
      (V[1] = Format('%d|10.9.9.2|30|32768', [Idx])));
    Check('server 1 is the first bit (1)', (V.Count = 3) and (V[2] = Format('%d|10.9.9.3|1|1', [Idx])));
  finally V.Free; end;
end;

{ ---------------- 9. the demo recorder ---------------- }

{ An account the way 2.1.1 made one of the recorder: a login from 0.0.0.0 without a computer
  makes nothing any more, so the login brings one and the rollback of the script takes it out
  again (as a correction does). Spec seconds of spectating, a visit from 0.0.0.0. }
function OldRecorder(const Name, Steam: string; Spec: LongInt): LongInt;
var
  Tmp: string;
begin
  Tmp := 'AFTMP' + Steam;
  Result := Login(PChar(Name), PChar(Steam), PChar(Tmp), PChar('0.0.0.0'), True);
  Rollback(Result, PChar(''), PChar(Tmp), PChar(''), 4);
  VisitNote(Result, PChar(Name), PChar(''), PChar('0.0.0.0'), 60);
  if Spec > 0 then AddTime(Result, 0, Spec);
end;

procedure TestRecorder;
var
  Count0, R, Normal, NoComputer, Box, Rec1, Rec2, Demo, Played, Judged, Mixed, Visited, Fresh: LongInt;
  Rep, Kept: string;
begin
  { the database of part 8, Engine = local }
  LoadLocal(1);
  Count0 := ProfileCount();
  R := Login(PChar('DEMO'), PChar('S90000001'), PChar(''), PChar('0.0.0.0'), True);
  Check('the demo recorder (the address 0.0.0.0, no computer) gets no account',
    (R < 0) and (LoginResult(4) = 0) and (ProfileCount() = Count0) and (BySteam(PChar('S90000001')) < 0));
  Normal := Login(PChar('Normal'), PChar('S90000002'), PChar('HWNORMAL'), PChar('10.90.0.2'), True);
  Check('a player still does', (Normal >= 0) and ((LoginResult(4) and 16) <> 0) and (ProfileCount() = Count0 + 1));
  NoComputer := Login(PChar('NoComputer'), PChar('S90000003'), PChar(''), PChar('10.90.0.3'), True);
  Box := Login(PChar('ZeroBox'), PChar('S90000004'), PChar('HWZEROBOX'), PChar('0.0.0.0'), True);
  Check('so do one without a computer from a real address and one from 0.0.0.0 with a computer',
    (NoComputer >= 0) and (Box >= 0) and (ProfileCount() = Count0 + 3));

  { what 2.1.1 made of the recorder, and what only looks like it }
  Rec1 := OldRecorder('DEMO', 'S90000011', 600);
  Rec2 := OldRecorder('DEMO ', 'S90000012', 0);
  Demo := Login(PChar('DEMO'), PChar('S90000013'), PChar(''), PChar('10.90.0.13'), True);
  Played := OldRecorder('Watcher', 'S90000014', 0);
  AddTime(Played, 30, 0);
  Judged := OldRecorder('DEMO', 'S90000015', 0);
  SetVerdict(Judged, Normal, 3, PChar('afcore'));
  Mixed := OldRecorder('DEMO', 'S90000016', 0);
  Login(PChar('DEMO'), PChar('S90000016'), PChar(''), PChar('10.90.0.16'), False);
  Visited := OldRecorder('DEMO', 'S90000017', 0);
  VisitNote(Visited, PChar('DEMO'), PChar(''), PChar('10.90.0.17'), 60);
  Check('accounts of the recorder from 2.1.1 to clean up', (Rec1 >= 0) and (Rec2 >= 0) and
    (StrPas(NameOf(Rec1)) = 'DEMO') and (BySteam(PChar('S90000012')) = Rec2));

  RunMaint(True);
  Rep := StrPas(MaintReport());
  Check('the cleanup empties the two of the recorder, in one line with the count (' + Rep + ')',
    Pos(', 2 account(s) of the demo recorder emptied, ', Rep) > 0);
  Check('nothing is left of them', (StrPas(NameOf(Rec1)) = '') and (StrPas(NameOf(Rec2)) = '') and
    (BySteam(PChar('S90000011')) < 0) and (BySteam(PChar('S90000012')) < 0));
  Kept := '';
  if StrPas(NameOf(Demo)) <> 'DEMO' then Kept := Kept + ' "DEMO" from a real address';
  if StrPas(NameOf(Played)) <> 'Watcher' then Kept := Kept + ' with time played';
  if StrPas(NameOf(Judged)) <> 'DEMO' then Kept := Kept + ' with a decision';
  if StrPas(NameOf(Mixed)) <> 'DEMO' then Kept := Kept + ' with a real address too';
  if StrPas(NameOf(Visited)) <> 'DEMO' then Kept := Kept + ' with a visit from a real address';
  if StrPas(NameOf(Box)) <> 'ZeroBox' then Kept := Kept + ' 0.0.0.0 with a computer';
  if (StrPas(NameOf(Normal)) <> 'Normal') or (StrPas(NameOf(NoComputer)) <> 'NoComputer') then Kept := Kept + ' players';
  Check('and nothing that only looks like one goes (gone:' + Kept + ')', Kept = '');
  RunMaint(True);
  Rep := StrPas(MaintReport());
  Check('the next cleanup finds none (' + Rep + ')', Pos('demo recorder', Rep) = 0);
  Fresh := Login(PChar('Fresh'), PChar('S90000020'), PChar('HWFRESH'), PChar('10.90.0.20'), True);
  Check('Engine = local: the next new player takes the first emptied number, as after ProfileDays',
    ((Rec1 < Rec2) and (Fresh = Rec1)) or ((Rec2 < Rec1) and (Fresh = Rec2)));
end;

procedure Tidy;
begin
  DeleteFile(WorkDir + 'afcore-settings.ini');
  DeleteFile(WorkDir + 'afcore-eq.ini');
  DeleteFile(WorkDir + 'afcore.dat');
  DeleteFile(WorkDir + 'afcore.dat.bak');
  DeleteFile(WorkDir + 'afcore.dat.jrn');
  DeleteFile(WorkDir + 'afcore.shared');
end;

function Bind(H: TLibHandle; const Name: string): Pointer;
begin
  Result := GetProcedureAddress(H, Name);
  if Result = nil then
  begin
    WriteLn('[FAIL] the library has no ', Name);
    Halt(1);
  end;
end;

begin
  if ParamCount < 2 then
  begin
    WriteLn('Usage: afcore <antifake library> <the source_dll folder> [<the library of 2.1.1>]');
    Halt(2);
  end;
  WorkDir := IncludeTrailingPathDelimiter(GetCurrentDir);
  SrcDir := IncludeTrailingPathDelimiter(ExpandFileName(ParamStr(2)));
  RootDir := IncludeTrailingPathDelimiter(ExpandFileName(SrcDir + '..'));
  NewLib := LoadLibrary(ExpandFileName(ParamStr(1)));
  if NewLib = NilHandle then
  begin
    WriteLn('[FAIL] the library ', ParamStr(1), ' does not load');
    Halt(1);
  end;
  NLoad := TLoadIni(Bind(NewLib, 'Load_Settings'));
  NInt := TGetInt(Bind(NewLib, 'Get_Setting_Int'));
  NStr := TGetStr(Bind(NewLib, 'Get_Setting_Str'));
  EditPreview := TEditPreview(Bind(NewLib, 'Settings_Edit_Preview'));
  RetPreview := TRetPreview(Bind(NewLib, 'Retention_Preview'));
  SettingsJson := TReport(Bind(NewLib, 'Get_Settings_Json'));
  SettingsGen := TGen(Bind(NewLib, 'Get_Settings_Gen'));
  MaintReport := TReport(Bind(NewLib, 'Get_Maintenance_Report'));
  RunMaint := TMaint(Bind(NewLib, 'Run_Maintenance'));
  StartLoad := TPathProc(Bind(NewLib, 'Start_Load_Binary'));
  StartSave := TPathProc(Bind(NewLib, 'Start_Save_Binary'));
  LoadDone := TFlag(Bind(NewLib, 'Is_Load_Complete'));
  SaveBusy := TFlag(Bind(NewLib, 'Is_Save_In_Progress'));
  Login := TLogin(Bind(NewLib, 'Login_Player'));
  VisitNote := TVisitNote(Bind(NewLib, 'Visit_Note'));
  CleanupLib := TPlain(Bind(NewLib, 'Cleanup'));
  ProfileCount := TGen(Bind(NewLib, 'Get_Profile_Count'));
  NameOf := TNameOf(Bind(NewLib, 'Get_Profile_Active_Name'));
  BySteam := TFind(Bind(NewLib, 'Find_Profile_By_Steam'));
  LoginResult := TField(Bind(NewLib, 'Get_Login_Result'));
  AddTime := TAddTime(Bind(NewLib, 'Add_Profile_Time'));
  Rollback := TRollback(Bind(NewLib, 'Rollback_Profile_Changes'));
  SetVerdict := TSetVerdict(Bind(NewLib, 'Set_Multi_Verdict'));
  OldLib := NilHandle;
  if ParamStr(3) <> '' then
  begin
    OldLib := LoadLibrary(ExpandFileName(ParamStr(3)));
    if OldLib = NilHandle then
    begin
      WriteLn('[FAIL] the library of 2.1.1 ', ParamStr(3), ' does not load');
      Halt(1);
    end;
    OLoad := TLoadIni(Bind(OldLib, 'Load_Settings'));
    OInt := TGetInt(Bind(OldLib, 'Get_Setting_Int'));
    OStr := TGetStr(Bind(OldLib, 'Get_Setting_Str'));
  end;
  Tidy;
  Check('no change of the settings yet (Get_Settings_Gen 0)', SettingsGen() = 0);

  TestSameReading;
  TestWebsiteKeys;
  TestLists;
  TestHash;
  TestEdits;
  TestRetention;
  TestGuard;
  TestServerMark;
  TestRecorder;

  CleanupLib();
  FreeLibrary(NewLib);
  if OldLib <> NilHandle then FreeLibrary(OldLib);
  Tidy;
  if Failures = 0 then
    WriteLn('ALL TESTS PASSED')
  else
    WriteLn(Failures, ' TEST(S) FAILED');
  Halt(Failures);
end.
