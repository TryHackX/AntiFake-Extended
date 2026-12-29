program afweb;

{ AntiFake and a website beside the shared database, end to end, against a real database server:
    afweb <antifake library> <host> <port> <db> <user> <password> <afforget program> [<library of 2.1.1>]
  The library is loaded twice (the second time from a copy under another name): servers 11 and
  12 in one process with nothing shared but the database; the library of 2.1.1, when given, is
  server 13 for the steps of the mixed period. The test plays the website: it writes requests into
  af_web_requests and reads af_web_servers, as the account of the game servers.
  A. The tables and the state of the servers (WebState = 0 too), a change of settings.ini of one
     server (the copy, the values in use at once, the log, the admins told; on Linux the rights,
     the owner and the group of the file and 600 for the copy), a batch, the names of the copies
     and which of them go, a value written into the file by hand that comes into use with a
     change, an answer the database refuses (written again at the next exchange), the file
     changed between the check and the replacement, a wrong hash, a key not on the list, the
     floor, WebSettings = 0 (the default), a request older than an hour, one for a server that
     does not answer, one a stopped server never answered, decisions of an admin (one server
     takes one for any server, the answer comes after it went to the database, both servers end
     with it, one taken just before the stop), an account nobody knows, the exchange going on
     while the tables are dropped or broken (and the tables coming back), 500 junk requests
     against the limits.
  B. The retention in effect and the values of every server: a longer limit on one server works
     on both at once; a shorter one set while the other server is off cuts nothing; the other
     server comes back with an old settings.ini, its file takes the shared values and both cut
     at the next cleanup; a server that joined and published nothing holds the cutting until it
     is retired; a retired server that starts again counts again, also when its first try fails;
     no cutting without the database at the start; WebSettings = 0 keeps its file and still
     protects the data; the mixed period with 2.1.1, a server that went back to 2.1.1 and left
     its row behind included.
  C. Forgetting an account (afforget refuses while a server may run, --dry-run, --force, servers
     stopped; the SQL of the README gives the same rows, the decisions at the time of the
     database; the account is empty on both servers afterwards, its number is not given again,
     its decisions are gone, and the player gets a new account at the next join).
  Then the mark of the server in a visit both servers saw (the bits of 11 and 12 merged).
  D. The demo recorder of a server (AutoRecord = 1): its login makes no account; the accounts a
     server of 2.1.1 still makes of it (and older versions made) are emptied by the cleanup while
     the cutting is held, in the database (as the empty account of the library) and on every
     server; an account named DEMO from a real address, one with time played, one with a decision
     and one with the Steam id of another account stay; a new account the script takes back is
     the empty account in the database too.
  E. Places: one nobody looked up for GeoKeepDays leaves af_db_geo after the cleanup;
     one another server looked up since stays there (this server forgets only its own copy);
     a recent one stays everywhere.
  Works in server ids 11, 12 and 13 and drops its tables at the end: give it a database of its own.

  Built from the library folder (source_dll) with FPC 3.2 for i386 (Windows or Linux):
    fpc -Mobjfpc -Sh -O2 -Fu. -FUbuild/test -FEbuild/test tests/afweb.pas
  and run in build/test next to a copy of the library. }

{$mode objfpc}{$H+}

uses
  {$IFDEF UNIX}cthreads,{$ENDIF}
  SysUtils, Classes, dynlibs, process, fpjson, jsonparser, mysqlwire,
  {$IF DEFINED(LINUX) and DEFINED(CPU386)}mwp_sha1{$ELSE}sha1{$ENDIF};

type
  TLoadIni = function(Path: PChar): Boolean; cdecl;
  TPathProc = procedure(Path: PChar); cdecl;
  TFlag = function: Boolean; cdecl;
  TCount = function: LongInt; cdecl;
  TNameOf = function(Index: LongInt): PChar; cdecl;
  TLogin = function(Name, Steam, Hwid, IP: PChar; IncLogin: Boolean): LongInt; cdecl;
  TAddTime = procedure(Index, Played, Spec: LongInt); cdecl;
  TFind = function(S: PChar): LongInt; cdecl;
  TGetVerdict = function(A, B: LongInt): PChar; cdecl;
  TReport = function: PChar; cdecl;
  TVisitNote = procedure(Index: LongInt; Name, Hwid, IP: PChar; Secs: LongInt); cdecl;
  TVisitCount = function(Index: LongInt): LongInt; cdecl;
  TPlain = procedure; cdecl;
  TGetInt = function(Name: PChar): LongInt; cdecl;
  TServerInfo = procedure(Name: PChar; Port: LongInt); cdecl;
  TMaint = function(Force: Boolean): Boolean; cdecl;
  TRunCmd = function(Slot: LongInt; Cmd, Params: PChar; IsAdmin: Boolean; Who: PChar): LongInt; cdecl;
  TSlotFlag = function(Slot: LongInt): Boolean; cdecl;
  TSlotCount = function(Slot: LongInt): LongInt; cdecl;
  TSlotLine = function(Slot, Index: LongInt): PChar; cdecl;
  TSlotDrop = procedure(Slot, Count: LongInt); cdecl;
  TRollback = procedure(Index: LongInt; Name, Hwid, IP: PChar; Flags: LongInt); cdecl;
  TText = function(S: PChar): PChar; cdecl;

  TServer = record
    Id: LongInt;
    Dll, Db, Ini, Extra: AnsiString;
    Old: Boolean;
    Lib: TLibHandle;
    LoadIni: TLoadIni;
    StartLoad, StartSave: TPathProc;
    LoadDone, LoadFailed, SaveBusy, SaveAfterLoad: TFlag;
    Count: TCount;
    NameOf, SteamOf: TNameOf;
    Rollback: TRollback;
    Login: TLogin;
    AddTime: TAddTime;
    BySteam: TFind;
    GetVerdict: TGetVerdict;
    LoadNote, NoticeLine, MaintReport: TReport;
    VisitNote: TVisitNote;
    VisitCount: TVisitCount;
    Cleanup: TPlain;
    GetInt: TGetInt;
    ServerInfo: TServerInfo;
    SettingsGen: TCount;
    RunMaint: TMaint;
    RunCmd: TRunCmd;
    CmdBusy: TSlotFlag;
    OutCount: TSlotCount;
    OutLine: TSlotLine;
    OutDrop: TSlotDrop;
    GeoOf: TText;
  end;

const
  CONSOLE = 33;

var
  Failures: LongInt = 0;
  A, B, O: TServer;
  C: TMyConnection;
  WorkDir, ForgetExe: string;
  Host, Port, DbName, User, Password: string;
  LogFrom: LongInt = 0;     { the length of the log before this run }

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

function ReadBytes(const Path: string): AnsiString;
var
  F: TFileStream;
begin
  Result := '';
  if not FileExists(Path) then Exit;
  F := TFileStream.Create(Path, fmOpenRead or fmShareDenyNone);
  try
    SetLength(Result, F.Size);
    if F.Size > 0 then F.ReadBuffer(Result[1], F.Size);
  finally F.Free; end;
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

function Sha1Hex(const S: AnsiString): string;
var
  D: TSHA1Digest;
  i: LongInt;
begin
  D := SHA1String(S);
  Result := '';
  for i := 0 to High(D) do Result := Result + LowerCase(IntToHex(D[i], 2));
end;

procedure DeleteMatching(const Mask: AnsiString);
var
  SR: TSearchRec;
  Dir: AnsiString;
begin
  Dir := ExtractFilePath(Mask);
  if FindFirst(Mask, faAnyFile, SR) = 0 then
  begin
    repeat
      if (SR.Attr and faDirectory) = 0 then DeleteFile(Dir + SR.Name);
    until FindNext(SR) <> 0;
    FindClose(SR);
  end;
end;

function CountMatching(const Mask: AnsiString): LongInt;
var
  SR: TSearchRec;
begin
  Result := 0;
  if FindFirst(Mask, faAnyFile, SR) = 0 then
  begin
    repeat
      Inc(Result);
    until FindNext(SR) <> 0;
    FindClose(SR);
  end;
end;

procedure CopyFileTo(const Src, Dst: AnsiString);
begin
  WriteBytes(Dst, ReadBytes(Src));
end;

{ a program, its exit code and what it printed }
function RunProgram(const Exe: string; const Args: array of string; out Output: string): LongInt;
var
  P: TProcess;
  L: TStringList;
  k: LongInt;
begin
  P := TProcess.Create(nil);
  L := TStringList.Create;
  try
    P.Executable := Exe;
    for k := 0 to High(Args) do P.Parameters.Add(Args[k]);
    P.Options := [poWaitOnExit, poUsePipes, poStderrToOutPut];
    P.Execute;
    L.LoadFromStream(P.Output);
    Output := L.Text;
    Result := P.ExitStatus;
  finally
    L.Free;
    P.Free;
  end;
end;

{ Linux: the rights, the owner and the group of a file as stat prints them ("640 1000 1000"), ''
  when they cannot be read; and new rights for a file }
function RightsOf(const Path: string): string;
var
  Output: string;
begin
  Result := '';
  if RunProgram('/bin/sh', ['-c', 'stat -c "%a %u %g" "$1"', 'sh', Path], Output) = 0 then Result := Trim(Output);
end;

procedure SetRights(const Path, Mode: string);
var
  Output: string;
begin
  RunProgram('/bin/sh', ['-c', 'chmod "$1" "$2"', 'sh', Mode, Path], Output);
end;

{ gives the file a group of this user that is not its first one (a new file gets the first), and
  says which; '' when the user has no other group }
function SetOtherGroup(const Path: string): string;
var
  Output: string;
begin
  Result := '';
  if RunProgram('/bin/sh', ['-c', 'g=$(id -g); for x in $(id -G); do if [ "$x" != "$g" ]; then ' +
    'chgrp "$x" "$1" && echo "$x"; exit 0; fi; done', 'sh', Path], Output) = 0 then Result := Trim(Output);
end;

{ the copies of settings.ini the library keeps: antifake-settings-YYYYMMDD-HHNNSS-NN.ini }
function IsCopyName(const Name: string): Boolean;
var
  k: LongInt;
begin
  Result := (Length(Name) = 40) and (Copy(Name, 1, 18) = 'antifake-settings-') and (Name[27] = '-') and
    (Name[34] = '-') and (Copy(Name, 37, 4) = '.ini');
  if Result then
    for k := 19 to 36 do
      if (k <> 27) and (k <> 34) and not (Name[k] in ['0'..'9']) then Result := False;
end;

function ByBytes(List: TStringList; X, Y: LongInt): LongInt;
begin
  Result := CompareStr(List[X], List[Y]);
end;

{ the names of the files antifake-settings-*.ini in a folder, in the order of their bytes }
function CopiesIn(const Dir: string): TStringList;
var
  SR: TSearchRec;
begin
  Result := TStringList.Create;
  if FindFirst(Dir + 'antifake-settings-*.ini', faAnyFile, SR) = 0 then
  begin
    repeat
      if (SR.Attr and faDirectory) = 0 then Result.Add(SR.Name);
    until FindNext(SR) <> 0;
    FindClose(SR);
  end;
  Result.CustomSort(@ByBytes);
end;

{ ---------------- the database ---------------- }

function Scalar(const SQL: AnsiString): AnsiString;
var
  R: TMyResult;
begin
  R := C.Query(SQL);
  try
    if (R.RowCount > 0) and not R.IsNull(0, 0) then Result := R.Str(0, 0) else Result := '';
  finally R.Free; end;
end;

function Exists(const SQL: AnsiString): Boolean;
begin
  Result := Scalar(SQL) <> '';
end;

{ waits until the query answers Want, at most Seconds }
function WaitSql(const SQL, Want: AnsiString; Seconds: LongInt): Boolean;
var
  T: QWord;
  Got: AnsiString;
begin
  T := GetTickCount64;
  repeat
    try
      Got := Scalar(SQL);
    except
      on E: Exception do Got := '(error: ' + E.Message + ')';
    end;
    Result := Got = Want;
    if Result then Exit;
    Sleep(200);
  until GetTickCount64 - T > QWord(Seconds) * 1000;
  Note('"' + SQL + '" answers "' + Got + '", not "' + Want + '"');
end;

procedure DropTables;
begin
  C.Exec('DROP TABLE IF EXISTS af_db_profiles');
  C.Exec('DROP TABLE IF EXISTS af_db_verdicts');
  C.Exec('DROP TABLE IF EXISTS af_db_geo');
  C.Exec('DROP TABLE IF EXISTS af_db_meta');
  C.Exec('DROP TABLE IF EXISTS af_web_servers');
  C.Exec('DROP TABLE IF EXISTS af_web_requests');
  C.Exec('DROP TABLE IF EXISTS af_web_shared');
end;

{ a request the way a website leaves it; its number }
function Request(Server: LongInt; const Kind, Payload, Hash, Admin: string; const Extra: string = ''): Int64;
var
  Cols, Vals: string;
begin
  Cols := 'server_id, kind, admin, file_hash, payload';
  Vals := IntToStr(Server) + ', ' + MyStr(Kind) + ', ' + MyStr(Admin) + ', ' + MyStr(Hash) + ', ' + MyStr(Payload);
  if Extra <> '' then
  begin
    Cols := Cols + ', ' + Copy(Extra, 1, Pos('=', Extra) - 1);
    Vals := Vals + ', ' + Copy(Extra, Pos('=', Extra) + 1, MaxInt);
  end;
  C.Exec('INSERT INTO af_web_requests (' + Cols + ') VALUES (' + Vals + ')');
  Result := StrToInt64(Scalar('SELECT LAST_INSERT_ID()'));
end;

{ the answer of a request, at most Seconds; '' when there is none }
function Answer(Id: Int64; Seconds: LongInt): string;
var
  T: QWord;
begin
  T := GetTickCount64;
  repeat
    Result := Scalar('SELECT result FROM af_web_requests WHERE id = ' + IntToStr(Id) + ' AND applied_at IS NOT NULL');
    if Result <> '' then Exit;
    Sleep(200);
  until GetTickCount64 - T > QWord(Seconds) * 1000;
end;

function Answered(Id: Int64; const Starts: string; Seconds: LongInt = 20): Boolean;
var
  R: string;
begin
  R := Answer(Id, Seconds);
  Result := Copy(R, 1, Length(Starts)) = Starts;
  if not Result then Note(Format('request %d: "%s"', [Id, R]));
end;

{ ---------------- the servers ---------------- }

procedure WriteIni(var Srv: TServer; const DbPort: AnsiString);
var
  L: TStringList;
begin
  L := TStringList.Create;
  try
    L.Add('; afweb, server ' + IntToStr(Srv.Id));
    L.Add('[General]');
    L.Add('DatabaseFile = ' + Srv.Db);
    L.Add('[MySQL]');
    L.Add('Engine = mysql');
    L.Add('MysqlHost = ' + Host);
    L.Add('MysqlPort = ' + DbPort);
    L.Add('MysqlDatabase = ' + DbName);
    L.Add('MysqlUser = ' + User);
    L.Add('MysqlPassword = "' + Password + '"');
    L.Add('MysqlServerId = ' + IntToStr(Srv.Id));
    L.Add('MysqlCodepage = 1250');
    L.Add('SyncSeconds = 1');
    if Srv.Extra <> '' then L.Add(Srv.Extra);
    L.SaveToFile(Srv.Ini);
  finally L.Free; end;
  Srv.LoadIni(PChar(Srv.Ini));
end;

function Bind(var Srv: TServer; const Name: string): Pointer;
begin
  Result := GetProcedureAddress(Srv.Lib, Name);
end;

procedure Open(var Srv: TServer);
begin
  Srv.Lib := LoadLibrary(Srv.Dll);
  if Srv.Lib = NilHandle then begin WriteLn('no library ', Srv.Dll); Halt(1); end;
  Srv.LoadIni := TLoadIni(Bind(Srv, 'Load_Settings'));
  Srv.StartLoad := TPathProc(Bind(Srv, 'Start_Load_Binary'));
  Srv.StartSave := TPathProc(Bind(Srv, 'Start_Save_Binary'));
  Srv.LoadDone := TFlag(Bind(Srv, 'Is_Load_Complete'));
  Srv.LoadFailed := TFlag(Bind(Srv, 'Is_Load_Error'));
  Srv.SaveBusy := TFlag(Bind(Srv, 'Is_Save_In_Progress'));
  Srv.SaveAfterLoad := TFlag(Bind(Srv, 'Save_After_Load'));
  Srv.Count := TCount(Bind(Srv, 'Get_Profile_Count'));
  Srv.NameOf := TNameOf(Bind(Srv, 'Get_Profile_Active_Name'));
  Srv.SteamOf := TNameOf(Bind(Srv, 'Get_Profile_Active_Steam'));
  Srv.Rollback := TRollback(Bind(Srv, 'Rollback_Profile_Changes'));
  Srv.Login := TLogin(Bind(Srv, 'Login_Player'));
  Srv.AddTime := TAddTime(Bind(Srv, 'Add_Profile_Time'));
  Srv.BySteam := TFind(Bind(Srv, 'Find_Profile_By_Steam'));
  Srv.GetVerdict := TGetVerdict(Bind(Srv, 'Get_Multi_Verdict'));
  Srv.LoadNote := TReport(Bind(Srv, 'Get_Load_Note'));
  Srv.NoticeLine := TReport(Bind(Srv, 'Notice_Line'));
  Srv.MaintReport := TReport(Bind(Srv, 'Get_Maintenance_Report'));
  Srv.VisitNote := TVisitNote(Bind(Srv, 'Visit_Note'));
  Srv.VisitCount := TVisitCount(Bind(Srv, 'Get_Visit_Count'));
  Srv.Cleanup := TPlain(Bind(Srv, 'Cleanup'));
  Srv.GetInt := TGetInt(Bind(Srv, 'Get_Setting_Int'));
  Srv.RunMaint := TMaint(Bind(Srv, 'Run_Maintenance'));
  Srv.RunCmd := TRunCmd(Bind(Srv, 'Run_Command'));
  Srv.CmdBusy := TSlotFlag(Bind(Srv, 'Command_Busy'));
  Srv.OutCount := TSlotCount(Bind(Srv, 'Out_Count'));
  Srv.OutLine := TSlotLine(Bind(Srv, 'Out_Line'));
  Srv.OutDrop := TSlotDrop(Bind(Srv, 'Out_Drop'));
  Srv.GeoOf := TText(Bind(Srv, 'Get_Geo_String'));
  if not Srv.Old then
  begin
    Srv.ServerInfo := TServerInfo(Bind(Srv, 'Set_Server_Info'));
    Srv.SettingsGen := TCount(Bind(Srv, 'Get_Settings_Gen'));
  end;
end;

procedure Load(var Srv: TServer);
var
  T: LongInt;
begin
  Srv.StartLoad(PChar(Srv.Db));
  T := 0;
  while (T < 1200) and not Srv.LoadDone() do begin Sleep(50); Inc(T); end;
  Note('S' + IntToStr(Srv.Id) + ': ' + StrPas(Srv.LoadNote()));
  if Srv.SaveAfterLoad() then
  begin
    Srv.StartSave(PChar(Srv.Db));
    Sleep(50);
    T := 0;
    while (T < 600) and Srv.SaveBusy() do begin Sleep(50); Inc(T); end;
  end;
end;

{ the script's way of starting: settings, the name and the port, the database }
procedure Start(var Srv: TServer; const DbPort: string = '');
var
  P: string;
begin
  Open(Srv);
  if DbPort = '' then P := Port else P := DbPort;
  WriteIni(Srv, P);
  if not Srv.Old then Srv.ServerInfo(PChar('afweb server ' + IntToStr(Srv.Id)), 23000 + Srv.Id);
  Load(Srv);
end;

{ a new start of the game server with the settings.ini it has (a website may have changed it) }
procedure Restart(var Srv: TServer); forward;

procedure Close(var Srv: TServer);
var
  T: LongInt;
begin
  if Srv.Lib = NilHandle then Exit;
  Srv.StartSave(PChar(Srv.Db));
  Sleep(50);
  T := 0;
  while (T < 600) and Srv.SaveBusy() do begin Sleep(50); Inc(T); end;
  Srv.Cleanup();
  FreeLibrary(Srv.Lib);
  Srv.Lib := NilHandle;
end;

{ a start with the settings.ini the server has, after a Close }
procedure Reopen(var Srv: TServer);
begin
  Open(Srv);
  Srv.LoadIni(PChar(Srv.Ini));
  if not Srv.Old then Srv.ServerInfo(PChar('afweb server ' + IntToStr(Srv.Id)), 23000 + Srv.Id);
  Load(Srv);
end;

procedure Restart(var Srv: TServer);
begin
  Close(Srv);
  Reopen(Srv);
end;

{ SyncSeconds in the file a server has (WriteIni wrote "SyncSeconds = 1"), in use at once while it
  runs }
procedure SetSync(var Srv: TServer; const Was, Wanted: string);
begin
  WriteBytes(Srv.Ini, StringReplace(ReadBytes(Srv.Ini), 'SyncSeconds = ' + Was + LineEnding, 'SyncSeconds = ' + Wanted +
    LineEnding, []));
  if Srv.Lib <> NilHandle then Srv.LoadIni(PChar(Srv.Ini));
end;

{ what /storage tells the console }
function Storage(var Srv: TServer): string;
var
  k, n: LongInt;
begin
  Result := '';
  Srv.RunCmd(CONSOLE, PChar('storage'), PChar(''), True, PChar('afweb'));
  k := 0;
  while (k < 500) and Srv.CmdBusy(CONSOLE) do begin Sleep(5); Inc(k); end;
  n := Srv.OutCount(CONSOLE);
  for k := 0 to n - 1 do Result := Result + StrPas(Srv.OutLine(CONSOLE, k)) + #10;
  Srv.OutDrop(CONSOLE, n);
end;

{ waits until /storage says Words, at most Seconds }
function StorageSays(var Srv: TServer; const Words: string; Seconds: LongInt = 15): Boolean;
var
  T: QWord;
  S: string;
begin
  T := GetTickCount64;
  repeat
    S := Storage(Srv);
    Result := Pos(Words, S) > 0;
    if Result then Exit;
    Sleep(250);
  until GetTickCount64 - T > QWord(Seconds) * 1000;
  Note('S' + IntToStr(Srv.Id) + ' /storage: ' + StringReplace(S, #10, ' / ', [rfReplaceAll]));
end;

{ the notices for the admins so far }
function Notices(var Srv: TServer): string;
var
  S: string;
  k: LongInt;
begin
  Result := '';
  k := 0;
  repeat
    S := StrPas(Srv.NoticeLine());
    if S <> '' then Result := Result + S + #10;
    Inc(k);
  until (S = '') or (k > 300);
end;

function Forced(var Srv: TServer): string;
begin
  Srv.RunMaint(True);
  Result := StrPas(Srv.MaintReport());
end;

function WaitFor(var Srv: TServer; const Steam: AnsiString): LongInt;
var
  T: LongInt;
begin
  T := 0;
  repeat
    Result := Srv.BySteam(PChar(Steam));
    if Result >= 0 then Exit;
    Sleep(100);
    Inc(T);
  until T > 150;
  Note('S' + IntToStr(Srv.Id) + ' does not have ' + Steam);
end;

function WaitVisits(var Srv: TServer; Index, Want: LongInt): Boolean;
var
  T: LongInt;
begin
  T := 0;
  repeat
    Result := Srv.VisitCount(Index) = Want;
    if Result then Exit;
    Sleep(100);
    Inc(T);
  until T > 150;
  Note(Format('S%d: account %d has %d visits, not %d', [Srv.Id, Index, Srv.VisitCount(Index), Want]));
end;

function WaitVerdict(var Srv: TServer; X, Y: LongInt; const Starts: AnsiString): Boolean;
var
  T: LongInt;
  S: string;
begin
  T := 0;
  repeat
    S := StrPas(Srv.GetVerdict(X, Y));
    if Starts = '' then Result := S = '' else Result := Copy(S, 1, Length(Starts)) = Starts;
    if Result then Exit;
    Sleep(100);
    Inc(T);
  until T > 150;
  Note('S' + IntToStr(Srv.Id) + ' says "' + S + '"');
end;

{ what this run wrote into the log: the log of the folder goes on from run to run and from test
  to test, and a line an earlier run wrote must not pass a check of this one }
function LogText: string;
begin
  Result := ReadBytes(WorkDir + 'logs' + PathDelim + 'antifake' + PathDelim + 'antifake.log');
  if Length(Result) >= LogFrom then Delete(Result, 1, LogFrom);
end;

function LogSays(const Words: string): Boolean;
var
  T: LongInt;
begin
  T := 0;
  repeat
    Result := Pos(Words, LogText) > 0;
    if Result then Exit;
    Sleep(100);
    Inc(T);
  until T > 50;
  Note('the log does not say "' + Words + '"');
end;

function FileHash(var Srv: TServer): string;
begin
  Result := Sha1Hex(ReadBytes(Srv.Ini));
end;

function DbId(const Steam: string): LongInt;
begin
  Result := StrToIntDef(Scalar('SELECT id FROM af_db_profiles WHERE steam = ' + MyStr(Steam)), -1);
end;

{ ---------------- A. the state and the requests ---------------- }

procedure PartA;
var
  Id, Id2: Int64;
  S, R, Rights, Dir, P: string;
  D: TJSONData;
  Ok: Boolean;
  k, n, Ia, Ib, Ga, Gb, Ja, Jb: LongInt;
  T: QWord;
  L: TStringList;
begin
  WriteLn('--- A. the state of the servers and the requests');
  Check('the tables of a website are made', WaitSql('SELECT COUNT(*) FROM information_schema.tables WHERE ' +
    'table_schema = DATABASE() AND table_name IN (''af_web_servers'', ''af_web_requests'', ''af_web_shared'')', '3', 10));
  Check('the layout of the accounts is in af_db_meta (format 6)', Scalar('SELECT value FROM af_db_meta WHERE name = ''format''') = '6');
  Check('server 11 publishes its state', WaitSql('SELECT COUNT(*) FROM af_web_servers WHERE server_id = 11 AND version = ''2.6.0'' ' +
    'AND name = ''afweb server 11'' AND port = 23011 AND data_format = 6 AND codepage = 1250 AND settings IS NOT NULL AND ' +
    'status IS NOT NULL AND started_at IS NOT NULL AND seen_at IS NOT NULL', '1', 15));
  Check('with its limits', Scalar('SELECT retention FROM af_web_servers WHERE server_id = 11') =
    'AddressDays=180;MaxAddresses=50;NameDays=0;HwidDays=0;VisitKeepDays=365;VisitKeepCount=50;GeoKeepDays=365');
  S := Scalar('SELECT settings FROM af_web_servers WHERE server_id = 11');
  Ok := False;
  try
    D := GetJSON(S);
    try
      Ok := (TJSONObject(D).Strings['hash'] = FileHash(A)) and (TJSONObject(D).Arrays['keys'].Count = 33) and
        TJSONObject(D).Booleans['active'] and (Pos(Password, S) = 0);
    finally D.Free; end;
  except
    Ok := False;
  end;
  Check('settings.ini as JSON, with the hash of the file and without the password', Ok);
  S := Scalar('SELECT status FROM af_web_servers WHERE server_id = 11');
  Ok := False;
  try
    D := GetJSON(S);
    try
      Ok := TJSONObject(D).Objects['retention'].Integers['VisitKeepCount'] = 50;
    finally D.Free; end;
  except
    Ok := False;
  end;
  Check('and its status as JSON', Ok);
  Check('WebState = 0 (server 12): only the limits, no name, no settings, no status', WaitSql('SELECT COUNT(*) FROM ' +
    'af_web_servers WHERE server_id = 12 AND name IS NULL AND port = 0 AND settings IS NULL AND status IS NULL AND ' +
    'retention LIKE ''AddressDays=180;%'' AND version = ''2.6.0''', '1', 15));

  { a change of settings.ini of one server }
  Notices(A);
  Dir := ExtractFilePath(A.Db) + 'backup' + PathDelim;
  Rights := '';
  {$IFDEF UNIX}
  SetRights(A.Ini, '640');
  P := SetOtherGroup(A.Ini);
  if P <> '' then
    Note('settings.ini gets the group ' + P + ', another group of this user than the one a new file gets: ' +
      'the library has to give it to the new file')
  else
    Note('this user has one group only: the group kept is the one a new file gets anyway');
  Rights := RightsOf(A.Ini);
  {$ENDIF}
  Id := Request(11, 'settings', 'Visits.LastVisitsRows=600', FileHash(A), 'Admin1');
  R := Answer(Id, 20);
  Check('a change of one server is done (' + R + ')', Copy(R, 1, 41) = 'done: 1 setting(s) changed and in use (th');
  Check('the file says it, and nothing else of it changed', Pos('LastVisitsRows = 600', ReadBytes(A.Ini)) > 0);
  Check('the value is in use at once, and the number of the changes grew', (A.GetInt(PChar('lastvisitsrows')) = 600) and
    (A.SettingsGen() = 1));
  Check('the old file is kept in the backup folder', CountMatching(ExtractFilePath(A.Db) + 'backup' + PathDelim +
    'antifake-settings-*.ini') = 1);
  L := CopiesIn(Dir);
  try
    { a number of two digits for the copies of one second }
    Check('as antifake-settings-<date>-<time>-01.ini (' + Trim(L.Text) + ')', (L.Count = 1) and IsCopyName(L[0]) and
      (Copy(L[0], 35, 2) = '01'));
    {$IFDEF UNIX}
    Check('Linux: settings.ini keeps its rights (640), its owner and its group (' + Rights + ' / ' + RightsOf(A.Ini) +
      ')', (Copy(Rights, 1, 4) = '640 ') and (RightsOf(A.Ini) = Rights));
    Check('Linux: the copy is for its owner only (' + RightsOf(Dir + L[0]) + ')', (L.Count = 1) and
      (Copy(RightsOf(Dir + L[0]), 1, 4) = '600 '));
    {$ELSE}
    Note('the rights of settings.ini and of its copies are checked on Linux');
    {$ENDIF}
  finally L.Free; end;
  Check('the request tells what changed', Pos('"Visits.LastVisitsRows": {"old": "500", "old_set": false, "new": "600", ' +
    '"new_set": true}', Scalar('SELECT changes FROM af_web_requests WHERE id = ' + IntToStr(Id))) > 0);
  Check('the request is marked as taken by server 11', Scalar('SELECT taken_by FROM af_web_requests WHERE id = ' +
    IntToStr(Id)) = '11');
  Check('the log names the admin and the change', LogSays('website: web:Admin1 set LastVisitsRows: 600'));
  Sleep(300);
  Check('the admins in the game are told', Pos('web:Admin1 changed settings.ini on the website: LastVisitsRows 600',
    Notices(A)) > 0);
  Check('the website gets the new file at once', WaitSql('SELECT settings LIKE ' + MyStr('%"hash": "' + FileHash(A) + '"%') +
    ' FROM af_web_servers WHERE server_id = 11', '1', 10));

  { a batch: the same change for both servers }
  {$IFDEF UNIX}
  SetRights(A.Ini, '600');
  Rights := RightsOf(A.Ini);
  {$ENDIF}
  Id := Request(11, 'settings', 'Visits.VisitCooldownMinutes=5', FileHash(A), 'Admin1', 'batch=''B000000000000001''');
  Id2 := Request(12, 'settings', 'Visits.VisitCooldownMinutes=5', FileHash(B), 'Admin1', 'batch=''B000000000000001''');
  Check('a batch: the server that allows changes makes it', Answered(Id, 'done: 1 setting(s)'));
  Check('WebSettings = 0 (the default on server 12): refused, with the reason', Answered(Id2,
    'refused: changes from the website are off on this game server ([Website] WebSettings = 0)'));
  Check('the file of server 12 did not change', Pos('VisitCooldownMinutes', ReadBytes(B.Ini)) = 0);
  {$IFDEF UNIX}
  Check('Linux: a settings.ini of 600 stays 600, with its owner and group (' + RightsOf(A.Ini) + ')',
    (Copy(Rights, 1, 4) = '600 ') and (RightsOf(A.Ini) = Rights));
  {$ENDIF}

  { a copy of a second that has one already gets the next number, and the oldest go - by the date,
    the time and the number, 10 after 09. The 33 copies made here for the seconds around the change
    have later names than most: the copy of the change stays all the same }
  for k := -2 to 30 do
    WriteBytes(Dir + 'antifake-settings-' + FormatDateTime('yyyymmdd-hhnnss', Now + k / 86400) + '-01.ini', 'taken');
  Id := Request(11, 'settings', 'Visits.VisitCooldownMinutes=4', FileHash(A), 'Admin1');
  Check('a change while the copy of that second is there', Answered(Id, 'done: 1 setting(s)'));
  S := Scalar('SELECT result FROM af_web_requests WHERE id = ' + IntToStr(Id));
  P := Copy(S, Pos('(the old file: ', S) + 15, 40);
  Check('its copy gets the number 02 (' + P + ')', IsCopyName(P) and (Copy(P, 35, 2) = '02'));
  Check('it stays, though 20 others have later names, and holds the old file',
    FileExists(Dir + P) and (Pos('VisitCooldownMinutes', ReadBytes(Dir + P)) > 0));
  Check('20 copies in all', CountMatching(Dir + 'antifake-settings-*.ini') = 20);
  DeleteMatching(Dir + 'antifake-settings-*.ini');
  for k := 1 to 12 do WriteBytes(Dir + Format('antifake-settings-20200101-000000-%.2d.ini', [k]), 'old');
  for k := 1 to 10 do WriteBytes(Dir + Format('antifake-settings-20200102-000000-%.2d.ini', [k]), 'old');
  WriteBytes(Dir + 'antifake-settings-0000-mine.ini', 'not a copy');
  Id := Request(11, 'settings', 'Visits.VisitCooldownMinutes=5', FileHash(A), 'Admin1');
  Check('a change with 22 copies there', Answered(Id, 'done: 1 setting(s)'));
  L := CopiesIn(Dir);
  try
    S := '';
    for k := 1 to 12 do
      if L.IndexOf(Format('antifake-settings-20200101-000000-%.2d.ini', [k])) < 0 then S := S + Format(' %.2d', [k]);
    Check('the three oldest go: 01, 02 and 03 of the oldest second (gone:' + S + ')', S = ' 01 02 03');
    Check('20 copies stay, and a file that is not a copy (older by its name) is not touched', (L.Count = 21) and
      (L.IndexOf('antifake-settings-0000-mine.ini') >= 0));
  finally L.Free; end;
  DeleteMatching(Dir + 'antifake-settings-2020*');
  DeleteFile(Dir + 'antifake-settings-0000-mine.ini');

  { a value the file got by hand after the start comes into use with a change from the website - and
    the log and the admins hear it, like the change itself }
  WriteBytes(A.Ini, ReadBytes(A.Ini) + '[MultiAccounts]' + LineEnding + 'MultiAccountMinLinks = 3' + LineEnding);
  Check('a value written into settings.ini by hand is not in use before', A.GetInt(PChar('multiaccountminlinks')) = 1);
  Notices(A);
  Id := Request(11, 'settings', 'Visits.VisitCooldownMinutes=6', FileHash(A), 'Admin1');
  Check('a change from the website', Answered(Id, 'done: 1 setting(s)'));
  Check('puts it into use as well', A.GetInt(PChar('multiaccountminlinks')) = 3);
  Check('the log says so', LogSays('website: with the change of web:Admin1 these values settings.ini had since the ' +
    'start are in use as well: MultiAccountMinLinks 3'));
  Sleep(300);
  Check('and so are the admins told', Pos('VisitCooldownMinutes 6; from the file as well: MultiAccountMinLinks 3',
    Notices(A)) > 0);

  { an answer the database does not take is written again at the next exchange }
  C.Exec('ALTER TABLE af_web_requests ADD CONSTRAINT afweb_no_answer CHECK (admin <> ''Blocked'' OR result IS NULL ' +
    'OR result = ''running'')');
  Id := Request(11, 'settings', 'Visits.VisitCooldownMinutes=7', FileHash(A), 'Blocked');
  Ok := WaitSql('SELECT CONCAT(taken_by, result) FROM af_web_requests WHERE id = ' + IntToStr(Id), '11running', 20);
  k := 0;
  while (k < 50) and (A.GetInt(PChar('visitcooldownminutes')) <> 7) do begin Sleep(100); Inc(k); end;
  Check('the database refuses the answer: the change is made, the request stays "running"', Ok and
    (A.GetInt(PChar('visitcooldownminutes')) = 7));
  Sleep(2500);
  Check('for as long as the database refuses it', Scalar('SELECT CONCAT(taken_by, result) FROM af_web_requests ' +
    'WHERE id = ' + IntToStr(Id)) = '11running');
  C.Exec('ALTER TABLE af_web_requests DROP CONSTRAINT afweb_no_answer');
  Check('then the next exchange writes it, without a new start', Answered(Id, 'done: 1 setting(s) changed', 15));

  { the file changed between the check of the hash and its replacement: refused, nothing written.
    That moment is short; here the file in use is one in the backup folder named like the oldest
    copy, so the copy the change keeps pushes it out in that moment. }
  P := Dir + 'antifake-settings-20000101-000000-01.ini';
  WriteBytes(P, ReadBytes(A.Ini));
  A.LoadIni(PChar(P));
  for k := 1 to 20 do WriteBytes(Dir + Format('antifake-settings-20100101-000000-%.2d.ini', [k]), 'old');
  Id := Request(11, 'settings', 'Visits.VisitCooldownMinutes=8', Sha1Hex(ReadBytes(P)), 'Admin1');
  Check('settings.ini changed meanwhile: refused', Answered(Id, 'refused: settings.ini was changed on the game server ' +
    'meanwhile'));
  Check('and nothing changed', (A.GetInt(PChar('visitcooldownminutes')) = 7) and not FileExists(P + '.af-new'));
  A.LoadIni(PChar(A.Ini));
  DeleteMatching(Dir + 'antifake-settings-20*.ini');
  DeleteFile(P);

  Id := Request(11, 'settings', 'Visits.LastVisitsRows=700', 'ffffffffffffffffffffffffffffffffffffffff', 'Admin1');
  Check('a wrong hash: refused (the file changed after the website read it)', Answered(Id,
    'refused: settings.ini was changed on the game server after the website read it'));
  Id := Request(11, 'settings', 'MySQL.MysqlHost=evil.example', FileHash(A), 'Admin1');
  Check('a key that is not on the list: refused', Answered(Id, 'refused: "MySQL.MysqlHost" is not a setting a website may change'));
  Check('and settings.ini still has the host of the test', Pos('MysqlHost = ' + Host, ReadBytes(A.Ini)) > 0);
  Id := Request(0, 'shared', 'Retention.AddressDays=5', '', 'Admin1');
  Check('a shared value under the floor: refused', Answered(Id, 'refused: Retention.AddressDays: 5 days is under the floor'));
  Check('it was taken by server 11, the one that allows changes', Scalar('SELECT taken_by FROM af_web_requests WHERE id = ' +
    IntToStr(Id)) = '11');
  Id := Request(11, 'settings', 'Visits.LastVisitsRows=800', FileHash(A), 'Admin1', 'created_at=NOW() - INTERVAL 2 HOUR');
  Check('a request older than an hour expires', Answered(Id, 'refused: expired:'));
  Check('and nothing changed', A.GetInt(PChar('lastvisitsrows')) = 600);
  { one for a server that does not answer (stopped, retired, before 2.2.0, a number nobody has) is
    expired by the others }
  Id := Request(50, 'verdict', 'a=1;b=2;verdict=same', '', 'Admin1', 'created_at=NOW() - INTERVAL 2 HOUR');
  Id2 := Request(50, 'verdict', 'a=1;b=2;verdict=same', '', 'Admin1');
  Check('a request for a server not seen for an hour expires after an hour', Answered(Id,
    'refused: expired: game server 50 does not answer'));
  Check('one younger than an hour waits', Scalar('SELECT COUNT(*) FROM af_web_requests WHERE id = ' + IntToStr(Id2) +
    ' AND result IS NULL AND applied_at IS NULL') = '1');
  C.Exec('DELETE FROM af_web_requests WHERE id = ' + IntToStr(Id2));
  Id := Request(11, 'bogus', 'x', '', 'Admin1');
  Id2 := Request(0, 'bogus', 'x', '', 'Admin1');
  Check('a kind this version does not know, for this server: refused', Answered(Id, 'refused: "bogus" is not a request'));
  Sleep(2500);
  Check('and one for any server is left to a server that knows it', Scalar('SELECT COUNT(*) FROM af_web_requests WHERE id = ' +
    IntToStr(Id2) + ' AND result IS NULL AND taken_by = 0') = '1');
  C.Exec('DELETE FROM af_web_requests WHERE id = ' + IntToStr(Id2));

  { taken, and the server stopped before it answered }
  C.Exec('INSERT INTO af_web_requests (server_id, kind, admin, payload, taken_by, result) VALUES (11, ''settings'', ' +
    '''Admin1'', ''Visits.LastVisitsRows=900'', 11, ''running'')');
  Id := StrToInt64(Scalar('SELECT LAST_INSERT_ID()'));
  Restart(A);
  Check('a request the server took and never answered: "unknown" after its start', Answered(Id,
    'unknown: the game server stopped before it answered'));
  Check('server 11 starts again with the value it had', A.GetInt(PChar('lastvisitsrows')) = 600);

  { decisions of an admin }
  Ia := A.Login(PChar('WebVerdA'), PChar('S5550001'), PChar('HWVERDA'), PChar('10.55.0.1'), True);
  Ja := A.Login(PChar('WebVerdB'), PChar('S5550002'), PChar('HWVERDB'), PChar('10.55.0.2'), True);
  A.AddTime(Ia, 10, 0);
  A.AddTime(Ja, 10, 0);
  Ib := WaitFor(B, 'S5550001');
  Jb := WaitFor(B, 'S5550002');
  Ga := DbId('S5550001');
  Gb := DbId('S5550002');
  Check('two accounts known to both servers', (Ib >= 0) and (Jb >= 0) and (Ga > 0) and (Gb > 0));
  Id := Request(0, 'verdict', Format('a=%d;b=%d;verdict=same', [Ga, Gb]), '', 'Admin2');
  R := Answer(Id, 20);
  Check('a decision for any server is done (' + R + ')', R = Format('done: #%d and #%d marked as same', [Ga - 1, Gb - 1]));
  Check('by exactly one server', (Scalar('SELECT taken_by FROM af_web_requests WHERE id = ' + IntToStr(Id)) = '11') or
    (Scalar('SELECT taken_by FROM af_web_requests WHERE id = ' + IntToStr(Id)) = '12'));
  Check('the answer came after the decision was in the database, with the admin of the website',
    Scalar(Format('SELECT CONCAT(verdict, ''|'', decided_by) FROM af_db_verdicts WHERE a = %d AND b = %d', [Ga, Gb])) =
    '1|web:Admin2');
  Check('both servers end with the decision (server 11)', WaitVerdict(A, Ia, Ja, '1|web:Admin2|'));
  Check('both servers end with the decision (server 12)', WaitVerdict(B, Ib, Jb, '1|web:Admin2|'));
  Check('the log says it like /multiset, with the numbers of the game', LogSays(Format('web:Admin2: /multiset %d %d same',
    [Ga - 1, Gb - 1])));
  Id := Request(12, 'verdict', Format('a=%d;b=%d;verdict=clear', [Ga, Gb]), '', 'Admin2');
  Check('"clear" on server 12', Answered(Id, Format('done: the decision about #%d and #%d was cleared', [Ga - 1, Gb - 1])));
  Check('and it reaches server 11', WaitVerdict(A, Ia, Ja, ''));
  Id := Request(0, 'verdict', 'a=99999;b=99998;verdict=same', '', 'Admin2');
  Sleep(3000);
  Check('a decision about accounts nobody knows waits', Scalar('SELECT COUNT(*) FROM af_web_requests WHERE id = ' +
    IntToStr(Id) + ' AND result IS NULL') = '1');
  C.Exec('UPDATE af_web_requests SET created_at = NOW() - INTERVAL 2 HOUR WHERE id = ' + IntToStr(Id));
  Check('and expires after an hour', Answered(Id, 'refused: expired:'));
  Id := Request(11, 'verdict', 'a=1;b=x;verdict=maybe', '', 'Admin2');
  Check('a decision that cannot be read: refused', Answered(Id, 'refused: the request is not "a=<number>;b=<number>'));

  { a decision taken just before the stop is answered by the last exchange of the stop (the next
    exchange, which answers it otherwise, would come 30 s later) }
  SetSync(A, '1', '30');
  Id := Request(11, 'verdict', Format('a=%d;b=%d;verdict=family', [Ga, Gb]), '', 'Admin2');
  Ok := WaitSql('SELECT CONCAT(taken_by, result) FROM af_web_requests WHERE id = ' + IntToStr(Id), '11running', 45);
  Close(A);
  Check('a decision taken just before the stop', Ok);
  Check('is answered at the stop, not "unknown" at the next start', Answered(Id, Format('done: #%d and #%d marked as family',
    [Ga - 1, Gb - 1]), 2));
  Check('and the database has it', Scalar(Format('SELECT CONCAT(verdict, ''|'', decided_by) FROM af_db_verdicts WHERE ' +
    'a = %d AND b = %d', [Ga, Gb])) = '2|web:Admin2');
  SetSync(A, '30', '1');
  Reopen(A);

  { the exchange goes on without the tables of a website }
  C.Exec('DROP TABLE af_web_requests');
  C.Exec('ALTER TABLE af_web_servers DROP COLUMN status');
  Ia := A.Login(PChar('WebNoTables'), PChar('S5550003'), PChar('HWNOTAB'), PChar('10.55.0.3'), True);
  A.AddTime(Ia, 5, 0);
  Check('the tables of a website dropped or broken: the exchange goes on', WaitFor(B, 'S5550003') >= 0);
  Check('/storage tells the problem', StorageSays(A, 'the last problem'));
  Check('and the tables come back by themselves', WaitSql('SELECT COUNT(*) FROM information_schema.columns WHERE ' +
    'table_schema = DATABASE() AND ((table_name = ''af_web_servers'' AND column_name = ''status'') OR ' +
    '(table_name = ''af_web_requests'' AND column_name = ''payload''))', '2', 45));
  Check('the state is written again', WaitSql('SELECT COUNT(*) FROM af_web_servers WHERE server_id = 11 AND status IS NOT NULL',
    '1', 45));

  { 500 junk requests: the limits }
  S := 'INSERT INTO af_web_requests (server_id, kind, admin, payload) VALUES ';
  for k := 1 to 500 do
  begin
    if k > 1 then S := S + ', ';
    if k mod 5 = 0 then
      S := S + '(11, ''settings'', ''Junk'', ''Visits.LastVisitsRows=' + IntToStr(100 + k) + ''')'
    else
      S := S + '(11, ''verdict'', ''Junk'', ''a=1;b=2;verdict=nonsense' + IntToStr(k) + ''')';
  end;
  C.Exec(S);
  Id := Request(11, 'settings', StringOfChar('x', 17000), FileHash(A), 'Junk');
  T := GetTickCount64;
  Ia := A.Login(PChar('WebDuringJunk'), PChar('S5550004'), PChar('HWJUNK'), PChar('10.55.0.4'), True);
  A.AddTime(Ia, 5, 0);
  Check('500 junk requests: the exchange goes on meanwhile', WaitFor(B, 'S5550004') >= 0);
  Check('every junk request is answered, at most 20 an exchange', WaitSql('SELECT COUNT(*) FROM af_web_requests WHERE ' +
    'admin = ''Junk'' AND applied_at IS NULL', '0', 120));
  Note(Format('in %d s', [(GetTickCount64 - T) div 1000]));
  n := StrToIntDef(Scalar('SELECT COUNT(*) FROM af_web_requests WHERE admin = ''Junk'' AND result LIKE ''refused: too many changes%'''), 0);
  Check(Format('the limit of 30 changes an hour (%d of 100 refused by it)', [n]), (n >= 60) and (n <= 70));
  n := StrToIntDef(Scalar('SELECT COUNT(*) FROM af_web_requests WHERE admin = ''Junk'' AND result LIKE ''refused: too many decisions%'''), 0);
  { every decision server 11 took since its start counts, the junk and any before (server 11
    started again after the decision at its stop, so here they are the junk ones) }
  k := StrToIntDef(Scalar('SELECT COUNT(*) FROM af_web_requests WHERE taken_by = 11 AND kind = ''verdict'' AND ' +
    'result NOT LIKE ''refused: too many decisions%'' AND result NOT LIKE ''refused: expired:%'''), 0);
  Check(Format('the limit of 300 decisions an hour (%d of 400 refused by it, %d taken)', [n, k]),
    (n >= 100) and (n <= 105) and (n + k = 400));
  Check('a request over 16 KB: refused', Answered(Id, 'refused: the request is longer than 16 KB'));
  Check('no junk request changed the file', A.GetInt(PChar('lastvisitsrows')) = 600);
  { the limits are those of one run: a new start begins the hour again (and part B needs it) }
  Restart(A);
end;

{ ---------------- B. the retention in effect ---------------- }

procedure PartB;
var
  Id: Int64;
  Ia, Ib, Ga, k, Io: LongInt;
  R: string;
  T: QWord;
begin
  WriteLn('--- B. the retention in effect and the values of every server');
  { a longer limit on one server works on both at once }
  A.Extra := '[Website]' + LineEnding + 'WebSettings = 1' + LineEnding + 'WebVerdicts = 1' + LineEnding +
    '[Retention]' + LineEnding + 'AddressDays = 365';
  WriteIni(A, Port);
  Check('a longer limit on one server: in effect there', StorageSays(A, 'in effect: addresses 365 d / 50'));
  Check('and on the other server at once', StorageSays(B, 'in effect: addresses 365 d / 50'));
  A.Extra := '[Website]' + LineEnding + 'WebSettings = 1' + LineEnding + 'WebVerdicts = 1';
  WriteIni(A, Port);
  Check('and back', StorageSays(B, 'in effect: addresses 180 d / 50'));

  { an account with 50 visits on both servers (a visit the game thread could not note at once,
    while the exchange held the accounts, is left out, as in the game: the loop goes on until
    there are 50; every visit has an address of its own) }
  Ia := A.Login(PChar('Visitor'), PChar('S7770050'), PChar('HWVISIT'), PChar('10.50.0.1'), True);
  k := 0;
  while (A.VisitCount(Ia) < 50) and (k < 1000) do
  begin
    Inc(k);
    A.VisitNote(Ia, PChar('Visitor'), PChar('HWVISIT'), PChar(Format('10.51.%d.%d', [k div 200, 1 + k mod 200])), 10);
    if k mod 10 = 0 then Sleep(20);
  end;
  Check('50 visits on server 11', A.VisitCount(Ia) = 50);
  Ib := WaitFor(B, 'S7770050');
  Check('and on server 12', (Ib >= 0) and WaitVisits(B, Ib, 50));

  { a shorter limit while the other server is off - off for 10 minutes, as far as the database can
    tell: a server that stopped is not taken for one that went back to an older version }
  Close(B);
  Sleep(3000);
  C.Exec('UPDATE af_web_servers SET seen_at = NOW() - INTERVAL 10 MINUTE WHERE server_id = 12');
  Id := Request(0, 'shared', 'Visits.VisitKeepCount=20', '', 'Admin3');
  Check('a shorter value of every server is set (' + Answer(Id, 20) + ')', Answered(Id, 'done: 1 shared value(s) set'));
  Check('the website has it', Scalar('SELECT CONCAT(value, ''|'', admin) FROM af_web_shared WHERE name = ' +
    '''Visits.VisitKeepCount''') = '20|web:Admin3');
  k := 0;
  while (k < 100) and (Pos('VisitKeepCount = 20', ReadBytes(A.Ini)) = 0) do begin Sleep(100); Inc(k); end;
  Check('server 11 has it in its file and in use', (Pos('VisitKeepCount = 20', ReadBytes(A.Ini)) > 0) and
    (A.GetInt(PChar('visitkeepcount')) = 20));
  Check('but server 12 (off) still keeps 50: in effect 50', StorageSays(A, ', visits 365 d / 50,'));
  R := Forced(A);
  Check('so the cleanup cuts nothing (' + IntToStr(A.VisitCount(Ia)) + ' visits)', A.VisitCount(Ia) = 50);
  for k := 1 to 5 do
  begin
    A.VisitNote(Ia, PChar('Visitor'), PChar('HWVISIT'), PChar('10.52.0.' + IntToStr(k)), 10);
    Sleep(30);
  end;
  Check('and new visits keep 50 too (the limit in effect at a visit)', A.VisitCount(Ia) = 50);

  { server 12 comes back with an old settings.ini that allows changes }
  B.Extra := '[Website]' + LineEnding + 'WebSettings = 1' + LineEnding + 'WebVerdicts = 1' + LineEnding +
    '[Visits]' + LineEnding + 'VisitKeepCount = 50';
  Start(B);
  k := 0;
  while (k < 150) and (Pos('VisitKeepCount = 20', ReadBytes(B.Ini)) = 0) do begin Sleep(100); Inc(k); end;
  Check('the old settings.ini of server 12 takes the value of every server at its first exchange',
    (Pos('VisitKeepCount = 20', ReadBytes(B.Ini)) > 0) and (B.GetInt(PChar('visitkeepcount')) = 20));
  Check('its old file is kept', CountMatching(ExtractFilePath(B.Db) + 'backup' + PathDelim + 'antifake-settings-*.ini') >= 1);
  Check('server 12 publishes 20', WaitSql('SELECT retention LIKE ''%VisitKeepCount=20;%'' FROM af_web_servers WHERE ' +
    'server_id = 12', '1', 15));
  Check('both servers have 20 in effect', StorageSays(A, ', visits 365 d / 20,') and StorageSays(B, ', visits 365 d / 20,'));
  R := Forced(A);
  Check('and both cut at the next cleanup (server 11: ' + IntToStr(A.VisitCount(Ia)) + ')', A.VisitCount(Ia) = 20);
  Ib := B.BySteam(PChar('S7770050'));
  Check('(server 12)', WaitVisits(B, Ib, 20));
  Check('server 12 publishes which value of every server its file has', WaitSql('SELECT shared_gen = (SELECT MAX(gen) FROM ' +
    'af_web_shared) FROM af_web_servers WHERE server_id = 12', '1', 15));

  { a server that joined and published nothing }
  C.Exec('INSERT INTO af_db_meta (name, value) VALUES (''joined_99'', 1)');
  Check('a server that joined and published nothing holds the cutting; /storage says why',
    StorageSays(A, 'trimming paused: server 99 has not published its limits'));
  R := Forced(A);
  Check('the cleanup cuts nothing then (' + R + ')', Pos('cleanup: nothing trimmed - trimming paused: server 99', R) = 1);
  Id := Request(11, 'retire', 'server=12', '', 'Admin3');
  Check('a server seen lately cannot be retired', Answered(Id, 'refused: server 12 was seen in the last 7 days'));
  Id := Request(11, 'retire', 'server=98', '', 'Admin3');
  Check('a server that never joined cannot be retired', Answered(Id, 'refused: server 98 never joined this database'));
  C.Exec('INSERT INTO af_db_meta (name, value) VALUES (''joined_97'', 1)');
  C.Exec('UPDATE af_db_profiles SET updated_by = 97, updated_at = NOW() WHERE steam = ''S5550001''');
  Id := Request(11, 'retire', 'server=97', '', 'Admin3');
  Check('a server that wrote accounts lately cannot be retired', Answered(Id, 'refused: server 97 wrote accounts in the last 7 days'));
  C.Exec('DELETE FROM af_db_meta WHERE name = ''joined_97''');
  Id := Request(11, 'retire', 'server=99', '', 'Admin3');
  Check('the server that is gone is retired', Answered(Id, 'done: server 99 is retired'));
  Check('and the cutting goes on', StorageSays(A, 'in effect: addresses 180 d / 50'));

  { a retired server that starts again counts again }
  Close(B);
  C.Exec('UPDATE af_web_servers SET seen_at = NOW() - INTERVAL 8 DAY WHERE server_id = 12');
  C.Exec('UPDATE af_db_profiles SET updated_by = 0 WHERE updated_by = 12');
  Id := Request(11, 'retire', 'server=12', '', 'Admin3');
  Check('server 12, stopped for long, is retired', Answered(Id, 'done: server 12 is retired'));
  { the row is locked while it starts - the start waits AFW_LOCK_WAIT for it, not 600 s, and the
    next exchanges try again until it works }
  C.Exec('START TRANSACTION');
  C.Exec('SELECT value INTO @r12 FROM af_db_meta WHERE name = ''retired_12'' FOR UPDATE');
  T := GetTickCount64;
  Start(B);
  T := GetTickCount64 - T;
  Check(Format('a lock on the row: the first try fails, and the start goes on (%d s)', [T div 1000]),
    LogSays('the retirement of this server could not be taken back') and (T < 40000));
  C.Exec('COMMIT');
  Check('and counts again when it starts', WaitSql('SELECT value FROM af_db_meta WHERE name = ''retired_12''', '0', 15));
  Check('the log says so', LogSays('shared database: this server (12) had been retired from it and counts again'));

  { no cutting without the database at the start }
  Close(B);
  Start(B, '1');
  Check('the database is not there at the start: the cleanup waits', (not B.RunMaint(False)) and
    (StrPas(B.MaintReport()) = 'cleanup: waits for the first exchange with the shared database'));
  R := Forced(B);
  Check('and one forced cuts nothing (' + R + ')', Pos('cleanup: nothing trimmed - trimming waits for the first exchange', R) = 1);
  WriteIni(B, Port);
  Check('once the database answers, the limits are read', StorageSays(B, ', visits 365 d / 20,', 30));

  { WebSettings = 0 keeps its file and still protects the data }
  B.Extra := '[Website]' + LineEnding + 'WebVerdicts = 1' + LineEnding + '[Visits]' + LineEnding + 'VisitKeepCount = 20';
  WriteIni(B, Port);
  Id := Request(0, 'shared', 'Visits.VisitKeepCount=10', '', 'Admin3');
  Check('a value of every server, 10', Answered(Id, 'done: 1 shared value(s) set'));
  k := 0;
  while (k < 100) and (A.GetInt(PChar('visitkeepcount')) <> 10) do begin Sleep(100); Inc(k); end;
  Check('server 11 takes it', A.GetInt(PChar('visitkeepcount')) = 10);
  Sleep(2500);
  Check('WebSettings = 0: server 12 keeps its file', (B.GetInt(PChar('visitkeepcount')) = 20) and
    (Pos('VisitKeepCount = 20', ReadBytes(B.Ini)) > 0));
  Check('and /storage says so', StorageSays(B, 'the values a website set for every server are not put into settings.ini here'));
  Check('so server 11 keeps 20 in effect', StorageSays(A, ', visits 365 d / 20,'));
  R := Forced(A);
  Check('and the data stays (' + IntToStr(A.VisitCount(Ia)) + ' visits)', A.VisitCount(Ia) = 20);

  { the mixed period: a server of 2.1.1 }
  if O.Dll = '' then
  begin
    Note('no library of 2.1.1 given: the mixed period is left out');
    Exit;
  end;
  { server 13 ran 2.2.0 until 20 minutes ago and went back to 2.1.1 - its row stays }
  C.Exec('INSERT INTO af_web_servers (server_id, version, retention, started_at, seen_at) VALUES (13, ''2.2.0'', ' +
    MyStr(Scalar('SELECT retention FROM af_web_servers WHERE server_id = 11')) + ', NOW() - INTERVAL 1 DAY, ' +
    'NOW() - INTERVAL 20 MINUTE)');
  Start(O);
  Check('a server of 2.1.1 joins the database', (not O.LoadFailed()) and (O.BySteam(PChar('S7770050')) >= 0));
  Check('the row it left as a server of 2.2.0 counts at first', StorageSays(A, 'in effect: '));
  Io := O.Login(PChar('OldTimer'), PChar('S5550013'), PChar('HWOLD13'), PChar('10.55.0.13'), True);
  O.AddTime(Io, 7, 0);
  Check('an account new on 2.1.1 reaches 2.2.0', WaitFor(A, 'S5550013') >= 0);
  Check('it changes accounts and its row stays old: after a minute the 2.2.0 servers hold the cutting',
    StorageSays(A, 'trimming paused: server 13 has not published its limits', 100));
  Check('and the log says why', LogSays('shared database: server 13 changes accounts but has not published its ' +
    'limits for '));
  { what the plan does when a server goes back to 2.1.1 (DEP-11): its row goes }
  C.Exec('DELETE FROM af_web_servers WHERE server_id = 13');
  Check('without its row it publishes nothing, so the 2.2.0 servers hold the cutting',
    StorageSays(A, 'trimming paused: server 13 has not published its limits'));
  Ga := A.BySteam(PChar('S7770050'));
  Io := O.BySteam(PChar('S7770050'));
  k := A.VisitCount(Ga);
  Check(Format('the %d visits of 2.2.0 read by 2.1.1 (the record of a visit kept its size)', [k]), (k > 0) and (Io >= 0) and
    WaitVisits(O, Io, k));
  O.AddTime(Io, 3, 0);
  Sleep(2500);
  Check('and a change on 2.1.1 keeps them on 2.2.0', A.VisitCount(Ga) = k);
  Id := Request(0, 'verdict', Format('a=%d;b=%d;verdict=family', [DbId('S5550001'), DbId('S5550013')]), '', 'Admin3');
  Check('a decision from the website', Answered(Id, 'done:'));
  Check('reaches the server of 2.1.1', WaitVerdict(O, O.BySteam(PChar('S5550001')), O.BySteam(PChar('S5550013')), '2|web:Admin3|'));
  Close(O);
  C.Exec('UPDATE af_db_profiles SET updated_by = 0 WHERE updated_by = 13');
  Id := Request(11, 'retire', 'server=13', '', 'Admin3');
  Check('the server of 2.1.1 stops and is retired (' + Answer(Id, 20) + ')', Answered(Id, 'done: server 13 is retired'));
  Check('and the cutting goes on', StorageSays(A, 'in effect: addresses 180 d / 50'));
end;

{ ---------------- C. forgetting an account ---------------- }

function RunForget(const Args: array of string; out Output: string): LongInt;
begin
  Result := RunProgram(ForgetExe, Args, Output);
end;

{ the row of an account as the website sees it, without its number, version, change and time }
function RowOf(Id: LongInt): string;
begin
  Result := Scalar(Format('SELECT CONCAT_WS(''|'', HEX(data), name, IFNULL(steam, ''-''), IFNULL(computer, ''-''), ' +
    'IFNULL(address, ''-''), IFNULL(last_played, ''-''), time_played, updated_by) FROM af_db_profiles WHERE id = %d', [Id]));
end;

procedure PartC;
var
  Out1: string;
  Code, Ia, Ja, Ka, G1, G2, G3, G4, Seq0, Next0, Ib, Jb, Kb, Fresh: LongInt;
  Row1: string;
  Lines: TStringList;
begin
  WriteLn('--- C. forgetting an account');
  Ia := A.Login(PChar('ForgetMe'), PChar('S6660001'), PChar('HWFORGET1'), PChar('10.66.0.1'), True);
  A.AddTime(Ia, 100, 0);
  A.VisitNote(Ia, PChar('ForgetMe'), PChar('HWFORGET1'), PChar('10.66.0.1'), 100);
  Ja := A.Login(PChar('ForgetMeToo'), PChar('S6660002'), PChar('HWFORGET2'), PChar('10.66.0.2'), True);
  A.AddTime(Ja, 50, 0);
  Ka := A.Login(PChar('Witness'), PChar('S6660003'), PChar('HWWITNESS'), PChar('10.66.0.3'), True);
  A.AddTime(Ka, 20, 0);
  A.Login(PChar('ForgetMeLast'), PChar('S6660004'), PChar('HWFORGET4'), PChar('10.66.0.4'), True);
  Check('four accounts reach server 12', (WaitFor(B, 'S6660001') >= 0) and (WaitFor(B, 'S6660002') >= 0) and
    (WaitFor(B, 'S6660003') >= 0) and (WaitFor(B, 'S6660004') >= 0));
  G1 := DbId('S6660001');
  G2 := DbId('S6660002');
  G3 := DbId('S6660003');
  G4 := DbId('S6660004');
  Code := Request(11, 'verdict', Format('a=%d;b=%d;verdict=same', [G1, G3]), '', 'Admin4');
  Check('a decision names the account', Answered(Code, 'done:'));
  Code := Request(11, 'verdict', Format('a=%d;b=%d;verdict=family', [G2, G3]), '', 'Admin4');
  Check('and one the other', Answered(Code, 'done:'));
  Ib := B.BySteam(PChar('S6660001'));
  Jb := B.BySteam(PChar('S6660002'));
  Kb := B.BySteam(PChar('S6660003'));
  Check('server 12 has the decisions too', WaitVerdict(B, Ib, Kb, '1|web:Admin4|') and WaitVerdict(B, Jb, Kb, '2|web:Admin4|'));
  Close(A);
  Close(B);
  Next0 := StrToIntDef(Scalar('SELECT value FROM af_db_meta WHERE name = ''next_profile'''), 0);
  Seq0 := StrToIntDef(Scalar('SELECT value FROM af_db_meta WHERE name = ''seq'''), 0);

  { afforget refuses while a server may still run }
  C.Exec('UPDATE af_web_servers SET seen_at = NOW() - INTERVAL 30 SECOND WHERE server_id IN (11, 12)');
  { the change needs the version of the row a preview showed }
  Code := RunForget(['--settings', A.Ini, '--account', IntToStr(G1 - 1)], Out1);
  Check('afforget without --dry-run and without --version: the usage', Code = 2);
  Code := RunForget(['--settings', A.Ini, '--account', IntToStr(G1 - 1), '--version',
    Scalar(Format('SELECT version FROM af_db_profiles WHERE id = %d', [G1]))], Out1);
  Check('afforget refuses while a server of 2.2.0 was seen 30 s ago', (Code = 1) and
    (Pos('Warning: game server 12 was seen', Out1) > 0) and (Pos('Refused: a game server may still run', Out1) > 0));
  { the servers stopped 11 minutes ago, as far as the database can tell }
  C.Exec('UPDATE af_web_servers SET seen_at = NOW() - INTERVAL 11 MINUTE WHERE server_id IN (11, 12)');
  C.Exec('UPDATE af_db_profiles SET updated_at = updated_at - INTERVAL 11 MINUTE WHERE updated_by <> 0');
  C.Exec('INSERT INTO af_db_meta (name, value) VALUES (''joined_94'', 1)');
  Code := RunForget(['--settings', A.Ini, '--account', IntToStr(G1 - 1), '--version',
    Scalar(Format('SELECT version FROM af_db_profiles WHERE id = %d', [G1]))], Out1);
  Check('and while a server that joined publishes nothing (before 2.2.0: it may run)', (Code = 1) and
    (Pos('game server 94 joined the database and publishes nothing', Out1) > 0) and (Pos('Refused:', Out1) > 0));
  C.Exec(Format('UPDATE af_db_profiles SET updated_by = 94, updated_at = NOW() WHERE id = %d', [G3]));
  Code := RunForget(['--settings', A.Ini, '--account', IntToStr(G1 - 1), '--version',
    Scalar(Format('SELECT version FROM af_db_profiles WHERE id = %d', [G1]))], Out1);
  Check('and while a server changed accounts in the last 10 minutes', (Code = 1) and
    (Pos('game server 94 changed accounts ', Out1) > 0) and (Pos('Refused:', Out1) > 0));
  Check('it changed nothing', (Scalar(Format('SELECT LENGTH(data) > 341 FROM af_db_profiles WHERE id = %d', [G1])) = '1') and
    (StrToIntDef(Scalar('SELECT value FROM af_db_meta WHERE name = ''seq'''), 0) = Seq0));

  Code := RunForget(['--settings', A.Ini, '--account', IntToStr(G1 - 1), '--dry-run'], Out1);
  Check('afforget --dry-run: tells what it would do, with the warnings', (Code = 0) and (Pos('"ForgetMe"', Out1) > 0) and
    (Pos('1 decision(s)', Out1) > 0) and (Pos('--dry-run: nothing was changed', Out1) > 0) and
    (Pos('Warning: game server 94', Out1) > 0));
  Check('and shows what tells the player: the last game and the version of the row', (Pos('last game ', Out1) > 0) and
    (Pos('version ' + Scalar(Format('SELECT version FROM af_db_profiles WHERE id = %d', [G1])) + ')', Out1) > 0));
  Check('and never prints the password', Pos(Password, Out1) = 0);
  Check('and changes nothing', (Scalar(Format('SELECT LENGTH(data) > 341 FROM af_db_profiles WHERE id = %d', [G1])) = '1') and
    (StrToIntDef(Scalar('SELECT value FROM af_db_meta WHERE name = ''seq'''), 0) = Seq0));
  Code := RunForget(['--settings', A.Ini, '--account', IntToStr(G1 - 1), '--version',
    IntToStr(StrToInt64Def(Scalar(Format('SELECT version FROM af_db_profiles WHERE id = %d', [G1])), 0) + 1), '--force'], Out1);
  Check('another version than the preview''s: refused, nothing changed', (Code = 1) and (Pos('changed since the preview', Out1) > 0) and
    (Scalar(Format('SELECT LENGTH(data) > 341 FROM af_db_profiles WHERE id = %d', [G1])) = '1'));
  Code := RunForget(['--settings', A.Ini, '--account', IntToStr(G1 - 1), '--version',
    Scalar(Format('SELECT version FROM af_db_profiles WHERE id = %d', [G1])), '--force'], Out1);
  Check('afforget --force (every server is stopped, says the one who runs it): the account is forgotten', (Code = 0) and
    (Pos('is forgotten', Out1) > 0));
  Check('it says where the rest of it is, and nothing of tables that are not there', (Pos('README.md, Forgetting an account, step 7', Out1) > 0) and
    (Pos('mirror', Out1) = 0));
  C.Exec('DELETE FROM af_db_meta WHERE name = ''joined_94''');
  C.Exec(Format('UPDATE af_db_profiles SET updated_by = 0 WHERE id = %d', [G3]));
  Row1 := RowOf(G1);
  Check('its row is the empty account of the library, without a Steam account (NULL, as the servers write it)',
    Row1 = StringOfChar('0', 682) + '||-|||-|0|0');
  Check('the decisions that named it are taken back', Scalar(Format('SELECT COUNT(*) FROM af_db_verdicts WHERE (a = %d OR b = %d) ' +
    'AND verdict <> 0', [G1, G1])) = '0');
  Check('with the next number of the database', StrToIntDef(Scalar('SELECT value FROM af_db_meta WHERE name = ''seq'''), 0) =
    Seq0 + 1);
  Code := RunForget(['--settings', A.Ini, '--account', IntToStr(G1 - 1), '--dry-run'], Out1);
  Check('a second time: nothing to do', (Code = 0) and (Pos('nothing to do', Out1) > 0));
  Code := RunForget(['--settings', A.Ini, '--account', '999999', '--dry-run'], Out1);
  Check('an account that does not exist: refused', (Code = 1) and (Pos('There is no account #999999', Out1) > 0));

  { the SQL of the README, by hand, for the other account }
  C.Exec('START TRANSACTION');
  C.Exec('SELECT value INTO @seq FROM af_db_meta WHERE name = ''seq'' FOR UPDATE');
  C.Exec(Format('UPDATE af_db_profiles SET data = UNHEX(REPEAT(''00'', 341)), name = '''', steam = NULL, computer = '''', ' +
    'address = '''', last_played = NULL, time_played = 0, version = version + 1, seq = @seq + 1, updated_by = 0, ' +
    'updated_at = NOW() WHERE id = %d AND version = %s', [G2, Scalar(Format('SELECT version FROM af_db_profiles WHERE id = %d', [G2]))]));
  C.Exec(Format('UPDATE af_db_verdicts SET verdict = 0, decided = GREATEST(decided + 1e0 / 86400, ' +
    'TIMESTAMPDIFF(SECOND, ''1899-12-30'', NOW()) / 86400e0), decided_by = ''forget'', seq = @seq + 1, updated_by = 0 ' +
    'WHERE a = %d OR b = %d', [G2, G2]));
  C.Exec('UPDATE af_db_meta SET value = @seq + 1 WHERE name = ''seq''');
  C.Exec('COMMIT');
  Check('the SQL of the README gives the same row', RowOf(G2) = Row1);
  { both took the decisions back as decisions newer than the ones the servers keep in their files,
    at the time of the database (not by the clock of the computer afforget runs on) }
  Out1 := Scalar(Format('SELECT CONCAT(COUNT(*), ''|'', SUM(verdict), ''|'', MIN(decided_by), ''|'', MAX(decided_by), ''|'', ' +
    'SUM(ABS(decided - TIMESTAMPDIFF(SECOND, ''1899-12-30'', NOW()) / 86400e0) < 1e0 / 1440)) FROM af_db_verdicts ' +
    'WHERE a IN (%d, %d) OR b IN (%d, %d)', [G1, G2, G1, G2]));
  Check('the decisions are taken back by both at the time of the database (' + Out1 + ')', Out1 = '2|0|forget|forget|2');
  Code := StrToIntDef(Scalar('SELECT ROUND((TIMESTAMPDIFF(SECOND, ''1899-12-30'', NOW()) / 86400e0 - ' + MyFloat(Now) +
    ') * 24)'), 0);
  if Code <> 0 then
    Note(Format('the clock of the database is %d h off the clock of this computer: the check above tells them apart',
      [Code]))
  else
    Note('the database has the clock of this computer: which of the two afforget takes is not told apart here');

  { the tables of an earlier Engine = mirror: the ones that hold something are named }
  C.Exec('CREATE TABLE af_visits (server_id INT)');
  C.Exec('CREATE TABLE af_geo (server_id INT)');
  C.Exec('INSERT INTO af_visits VALUES (11)');
  Code := RunForget(['--settings', A.Ini, '--account', IntToStr(G4 - 1), '--version',
    Scalar(Format('SELECT version FROM af_db_profiles WHERE id = %d', [G4])), '--force'], Out1);
  Check('afforget names the tables of an earlier Engine = mirror that hold something', (Code = 0) and
    (Pos('is forgotten', Out1) > 0) and (Pos('mirror hold accounts too: af_visits.', Out1) > 0));
  C.Exec('DROP TABLE af_visits');
  C.Exec('DROP TABLE af_geo');
  { without a shared database the game server does it }
  Lines := TStringList.Create;
  try
    Lines.Add('Engine = mirror');
    Lines.Add('MysqlHost = 127.0.0.1');
    Lines.SaveToFile('afweb-mirror.ini');
  finally Lines.Free; end;
  Code := RunForget(['--settings', 'afweb-mirror.ini', '--account', '1', '--dry-run'], Out1);
  Check('with another Engine it says which command does it', (Code = 1) and (Pos('/af_forget #N', Out1) > 0));
  DeleteFile('afweb-mirror.ini');

  Restart(A);
  Restart(B);
  { from a start on, an account has the number of the database on every server }
  Ia := G1 - 1;
  Ja := G2 - 1;
  Ka := G3 - 1;
  Check('after the start the accounts are empty on both servers', (StrPas(A.NameOf(Ia)) = '') and
    (StrPas(B.NameOf(Ia)) = '') and (StrPas(A.NameOf(Ja)) = '') and (StrPas(B.NameOf(Ja)) = ''));
  Check('nobody finds them by their Steam accounts', (A.BySteam(PChar('S6660001')) < 0) and (B.BySteam(PChar('S6660002')) < 0));
  Out1 := StrPas(A.GetVerdict(Ia, Ka)) + '/' + StrPas(A.GetVerdict(Ja, Ka)) + '/' + StrPas(B.GetVerdict(Ia, Ka)) + '/' +
    StrPas(B.GetVerdict(Ja, Ka));
  Check('their decisions are gone on both servers (' + Out1 + ')', Out1 = '///');
  Check('the other account is as it was', (StrPas(A.NameOf(Ka)) = 'Witness') and (StrPas(B.NameOf(Ka)) = 'Witness'));
  Fresh := A.Login(PChar('ForgetMe'), PChar('S6660001'), PChar('HWFORGET1'), PChar('10.66.0.1'), True);
  A.AddTime(Fresh, 5, 0);
  Check('the player who comes back gets a new account, not the old number', (Fresh >= 0) and (Fresh <> Ia) and
    WaitSql(Format('SELECT id >= %d FROM af_db_profiles WHERE steam = ''S6660001''', [Next0]), '1', 15));
  Check('and the old number stays empty', RowOf(G1) = Row1);
end;

{ ---------------- the mark of the server in a visit ---------------- }

{ the visits of an account as the database has them: "address|seconds|servers;" each (the layout
  of SharedPackData: a number, the head, four lists, the visits, the Steam data) }
function DbVisits(Id: LongInt): string;
var
  Hex, Bin: AnsiString;
  P, k, n, List, Count, Secs: LongInt;
  W: Word;
begin
  Result := '';
  Hex := Scalar(Format('SELECT HEX(data) FROM af_db_profiles WHERE id = %d', [Id]));
  if Length(Hex) < 2 * 341 then Exit;
  SetLength(Bin, Length(Hex) div 2);
  HexToBin(PChar(Hex), PChar(Bin), Length(Bin));
  P := 1 + 4 + 200;
  for List := 1 to 4 do
  begin
    Move(Bin[P], Count, 4);
    Inc(P, 4 + Count * 109);
  end;
  Move(Bin[P], n, 4);
  Inc(P, 4);
  for k := 0 to n - 1 do
  begin
    if P + 92 > Length(Bin) + 1 then Exit;
    Move(Bin[P + 8], Secs, 4);
    Move(Bin[P + 90], W, 2);
    Result := Result + Format('%s|%d|%d;', [StrPas(PChar(@Bin[P + 12])), Secs, W]);
    Inc(P, 92);
  end;
end;

procedure PartMark;
var
  Ia, Ib, G, k: LongInt;
  V: string;
begin
  WriteLn('--- the mark of the server in a visit');
  Ia := A.Login(PChar('Marked'), PChar('S8880030'), PChar('HWMARKED'), PChar('10.88.0.30'), True);
  k := 0;
  repeat
    A.VisitNote(Ia, PChar('Marked'), PChar('HWMARKED'), PChar('10.88.0.30'), 30);
    Inc(k);
  until (A.VisitCount(Ia) = 1) or (k > 20);
  Ib := WaitFor(B, 'S8880030');
  Check('a visit on server 11 reaches server 12', (Ib >= 0) and WaitVisits(B, Ib, 1));
  G := DbId('S8880030');
  V := DbVisits(G);
  Check('with the bit of server 11 (1024): ' + V, V = '10.88.0.30|30|1024;');
  { the player moves to server 12 within the cooldown: the same visit goes on there }
  k := 0;
  repeat
    B.VisitNote(Ib, PChar('Marked'), PChar('HWMARKED'), PChar('10.88.0.30'), 20);
    Inc(k);
    WaitSql(Format('SELECT 1 FROM af_db_profiles WHERE id = %d AND seq > 0', [G]), '1', 1);
    Sleep(1500);
    V := DbVisits(G);
  until (Pos('|3072;', V) > 0) or (k > 5);
  Check('a visit both servers saw carries both bits (1024 + 2048), still one visit: ' + V,
    (Pos('10.88.0.30|', V) = 1) and (Pos('|3072;', V) > 0) and (Pos(';', V) = Length(V)));
  k := 0;
  while (k < 100) and (Pos('|3072;', V) = 0) do begin Sleep(100); Inc(k); end;
  Check('and server 11 has the one visit too', WaitVisits(A, Ia, 1));
end;

{ ---------------- D. the demo recorder ---------------- }

{ an account the way 2.1.1 made one of the demo recorder (afcore part 9): a login from 0.0.0.0
  without a computer makes nothing any more, so the login brings one and the rollback of the
  script takes it out again }
function OldRecorder(var Srv: TServer; const Name, Steam: string; Spec: LongInt): LongInt;
var
  Tmp: string;
begin
  Tmp := 'AFTMP' + Steam;
  Result := Srv.Login(PChar(Name), PChar(Steam), PChar(Tmp), PChar('0.0.0.0'), True);
  Srv.Rollback(Result, PChar(''), PChar(Tmp), PChar(''), 4);
  Srv.VisitNote(Result, PChar(Name), PChar(''), PChar('0.0.0.0'), 60);
  if Spec > 0 then Srv.AddTime(Result, 0, Spec);
end;

procedure PartD;
var
  Id: Int64;
  R, HeldBy, Gone: string;
  k, n, Rec1, AOld, Old1, Demo, Played, Judged, Owner, Twin, B1, B2: LongInt;
  G1, GOld, GDemo, GPlayed, GJudged, GOwner, GTwin: LongInt;
begin
  WriteLn('--- D. the demo recorder of a server (AutoRecord = 1)');
  k := A.Login(PChar('DEMO'), PChar('S8880001'), PChar(''), PChar('0.0.0.0'), True);
  Sleep(2500);
  Check('its login makes no account, here or in the database', (k < 0) and
    (Scalar('SELECT COUNT(*) FROM af_db_profiles WHERE steam = ''S8880001''') = '0'));

  { a server of 2.1.1 on the database still makes one at every start, and holds the cutting }
  Old1 := -1;
  GOld := -1;
  AOld := -1;
  B2 := -1;
  if O.Dll <> '' then
  begin
    C.Exec('UPDATE af_db_meta SET value = 0 WHERE name = ''retired_13''');
    Start(O);
    Old1 := O.Login(PChar('DEMO'), PChar('S8880012'), PChar(''), PChar('0.0.0.0'), True);
    O.AddTime(Old1, 0, 120);
    AOld := WaitFor(A, 'S8880012');
    Check('a server of 2.1.1 still makes an account of it, and 2.2.0 gets it', (Old1 >= 0) and (AOld >= 0));
    GOld := DbId('S8880012');
    B2 := WaitFor(B, 'S8880012');
    HeldBy := 'server 13';
  end
  else
  begin
    C.Exec('INSERT INTO af_db_meta (name, value) VALUES (''joined_96'', 1)');
    HeldBy := 'server 96';
  end;

  { the accounts 2.1.1 made of the recorder here, and what only looks like one }
  Rec1 := OldRecorder(A, 'DEMO', 'S8880011', 600);
  Demo := A.Login(PChar('DEMO'), PChar('S8880013'), PChar(''), PChar('10.88.0.13'), True);
  Played := OldRecorder(A, 'DEMO', 'S8880014', 0);
  A.AddTime(Played, 30, 0);
  Judged := OldRecorder(A, 'DEMO', 'S8880015', 0);
  Owner := A.Login(PChar('TwinOwner'), PChar('S8880020'), PChar('HWTWIN'), PChar('10.88.0.20'), True);
  Twin := OldRecorder(A, 'DEMO', 'S8880021', 0);
  Check('they reach the database', WaitSql('SELECT COUNT(*) FROM af_db_profiles WHERE steam IN (''S8880011'', ' +
    '''S8880013'', ''S8880014'', ''S8880015'', ''S8880020'', ''S8880021'')', '6', 15));
  G1 := DbId('S8880011');
  GDemo := DbId('S8880013');
  GPlayed := DbId('S8880014');
  GJudged := DbId('S8880015');
  GOwner := DbId('S8880020');
  GTwin := DbId('S8880021');
  B1 := WaitFor(B, 'S8880011');
  Id := Request(11, 'verdict', Format('a=%d;b=%d;verdict=ignore', [GJudged, GOwner]), '', 'Admin5');
  Check('an admin decides about one of them on the website', Answered(Id, 'done:'));
  { one with a Steam id another account has too: the row of the database, by hand }
  C.Exec('START TRANSACTION');
  C.Exec('SELECT value INTO @seq FROM af_db_meta WHERE name = ''seq'' FOR UPDATE');
  C.Exec(Format('UPDATE af_db_profiles SET data = UNHEX(REPLACE(HEX(data), HEX(''S8880021''), HEX(''S8880020''))), ' +
    'steam = ''S8880020'', version = version + 1, seq = @seq + 1, updated_by = 0 WHERE id = %d', [GTwin]));
  C.Exec('UPDATE af_db_meta SET value = @seq + 1 WHERE name = ''seq''');
  C.Exec('COMMIT');
  k := 0;
  while (k < 150) and (StrPas(A.SteamOf(Twin)) <> 'S8880020') do begin Sleep(100); Inc(k); end;
  Check('one has the Steam id of another account', StrPas(A.SteamOf(Twin)) = 'S8880020');

  Check('the cutting is held (' + HeldBy + ' has published nothing)',
    StorageSays(A, 'trimming paused: ' + HeldBy + ' has not published its limits'));
  R := Forced(A);
  if Old1 >= 0 then n := 2 else n := 1;
  Check(Format('the cleanup empties the %d account(s) of the recorder all the same, one line with the count (%s)', [n, R]),
    (Pos('cleanup: nothing trimmed - trimming paused: ', R) = 1) and
    (Pos(Format(', %d account(s) of the demo recorder emptied, ', [n]), R) > 0));
  Check('here at once', (StrPas(A.NameOf(Rec1)) = '') and ((AOld < 0) or (StrPas(A.NameOf(AOld)) = '')));
  Check('and in the database at the next exchange', WaitSql(Format('SELECT COUNT(*) FROM af_db_profiles WHERE id IN ' +
    '(%d, %d) AND name = '''' AND steam IS NULL AND IFNULL(computer, '''') = '''' AND ' +
    'IFNULL(address, '''') = '''' AND time_played = 0', [G1, GOld]), IntToStr(n), 15));
  { the dates of the database did not come back into it }
  Check('as the empty account of the library: 341 zero bytes, no last game', WaitSql(Format('SELECT COUNT(*) FROM ' +
    'af_db_profiles WHERE id IN (%d, %d) AND HEX(data) = REPEAT(''00'', 341) AND last_played IS NULL', [G1, GOld]),
    IntToStr(n), 15));
  Check('no account of the recorder is called DEMO in the database any more', Scalar(Format('SELECT COUNT(*) FROM ' +
    'af_db_profiles WHERE id IN (%d, %d) AND name = ''DEMO''', [G1, GOld])) = '0');
  k := 0;
  while (k < 150) and ((StrPas(B.NameOf(B1)) <> '') or ((B2 >= 0) and (StrPas(B.NameOf(B2)) <> ''))) do
  begin
    Sleep(100);
    Inc(k);
  end;
  Check('so the other server of 2.2.0 has them empty', (StrPas(B.NameOf(B1)) = '') and ((B2 < 0) or (StrPas(B.NameOf(B2)) = '')));
  if Old1 >= 0 then
  begin
    k := 0;
    while (k < 150) and (StrPas(O.NameOf(Old1)) <> '') do begin Sleep(100); Inc(k); end;
    Check('and so has the server of 2.1.1 that made one', StrPas(O.NameOf(Old1)) = '');
  end;
  Gone := '';
  if StrPas(A.NameOf(Demo)) <> 'DEMO' then Gone := Gone + ' "DEMO" from a real address';
  if StrPas(A.NameOf(Played)) <> 'DEMO' then Gone := Gone + ' with time played';
  if StrPas(A.NameOf(Judged)) <> 'DEMO' then Gone := Gone + ' with a decision';
  if StrPas(A.NameOf(Twin)) <> 'DEMO' then Gone := Gone + ' with the Steam id of another account';
  if StrPas(A.NameOf(Owner)) <> 'TwinOwner' then Gone := Gone + ' the other account';
  Check('nothing that only looks like one goes (gone:' + Gone + ')', (Gone = '') and
    (Scalar(Format('SELECT COUNT(*) FROM af_db_profiles WHERE id IN (%d, %d, %d, %d) AND name = ''DEMO''',
    [GDemo, GPlayed, GJudged, GTwin])) = '4'));
  R := Forced(A);
  Check('the next cleanup finds none (' + R + ')', Pos('demo recorder', R) = 0);

  { nor when a new account the script takes back (a correction) and nothing is left of }
  k := A.Login(PChar('Corrected'), PChar(''), PChar('HWCORRECT'), PChar('10.88.0.50'), True);
  A.AddTime(k, 5, 0);
  Check('a new account without Steam reaches the database', WaitSql('SELECT COUNT(*) FROM af_db_profiles WHERE ' +
    'computer = ''HWCORRECT'' AND last_played IS NOT NULL', '1', 15));
  n := StrToIntDef(Scalar('SELECT id FROM af_db_profiles WHERE computer = ''HWCORRECT'''), -1);
  A.Rollback(k, PChar('Corrected'), PChar('HWCORRECT'), PChar('10.88.0.50'), 1 + 4 + 8);
  Check('the script takes it back: in the database it is the empty account of the library',
    WaitSql(Format('SELECT COUNT(*) FROM af_db_profiles WHERE id = %d AND HEX(data) = REPEAT(''00'', 341) AND ' +
    'last_played IS NULL AND name = '''' AND time_played = 0', [n]), '1', 15));
end;

{ ---------------- E. places ---------------- }

{ a place the way af_db_geo holds it: the record TGeoEntry of the library, 515 bytes - the
  address at 0, the country at 64, the country code at 128, the time of the look-up (a Double)
  at 507 - in hex }
function GeoHex(const IP: AnsiString; LookedUp: Double): string;
const
  COUNTRY: AnsiString = 'Testland';
  CODE: AnsiString = 'TL';
var
  D: AnsiString;
  k: LongInt;
begin
  SetLength(D, 515);
  FillChar(D[1], 515, 0);
  Move(IP[1], D[1], Length(IP));
  Move(COUNTRY[1], D[65], Length(COUNTRY));
  Move(CODE[1], D[129], Length(CODE));
  Move(LookedUp, D[508], SizeOf(Double));
  Result := '';
  for k := 1 to Length(D) do Result := Result + IntToHex(Byte(D[k]), 2);
end;

{ a place another server wrote: the record says when this copy was looked up, the column
  looked_up when the newest look-up of any server was; under the next number, as an exchange
  writes it }
procedure PutGeo(const IP: AnsiString; Copy, Newest: Double);
begin
  C.Exec('START TRANSACTION');
  C.Exec('SELECT value INTO @seq FROM af_db_meta WHERE name = ''seq'' FOR UPDATE');
  C.Exec('INSERT INTO af_db_geo (address, data, looked_up, seq, updated_by) VALUES (' + MyStr(IP) + ', X''' +
    GeoHex(IP, Copy) + ''', ' + MyFloat(Newest) + ', @seq + 1, 0) ON DUPLICATE KEY UPDATE data = VALUES(data), ' +
    'looked_up = VALUES(looked_up), seq = VALUES(seq), updated_by = VALUES(updated_by)');
  C.Exec('UPDATE af_db_meta SET value = @seq + 1 WHERE name = ''seq''');
  C.Exec('COMMIT');
end;

function WaitGeo(var Srv: TServer; const IP, Want: AnsiString): Boolean;
var
  k: LongInt;
begin
  k := 0;
  while (k < 150) and (StrPas(Srv.GeoOf(PChar(IP))) <> Want) do begin Sleep(100); Inc(k); end;
  Result := StrPas(Srv.GeoOf(PChar(IP))) = Want;
end;

procedure PartE;
var
  R: string;
  Old: Double;
begin
  WriteLn('--- E. places nobody looked up for GeoKeepDays');
  { the server that held the cutting in part D (13 of 2.1.1, or 96 without it) is gone and
    retired: nothing holds it now }
  if O.Lib <> NilHandle then Close(O);
  C.Exec('INSERT INTO af_db_meta (name, value) VALUES (''retired_13'', 1), (''retired_96'', 1) ' +
    'ON DUPLICATE KEY UPDATE value = 1');
  A.Extra := '[Website]' + LineEnding + 'WebSettings = 1' + LineEnding + 'WebVerdicts = 1' + LineEnding + '[Geo]' +
    LineEnding + 'GeoKeepDays = 100';
  WriteIni(A, Port);
  B.Extra := '[Website]' + LineEnding + 'WebVerdicts = 1' + LineEnding + '[Visits]' + LineEnding +
    'VisitKeepCount = 20' + LineEnding + '[Geo]' + LineEnding + 'GeoKeepDays = 100';
  WriteIni(B, Port);
  Check('both servers keep places 100 days, nothing holds the cutting', StorageSays(A, 'places 100 d') and
    StorageSays(B, 'places 100 d'));

  Old := Now - 300;
  PutGeo('203.0.113.70', Old, Old);
  PutGeo('203.0.113.71', Old, Now);
  PutGeo('203.0.113.72', Now - 10, Now - 10);
  Check('three places from the database reach server 11', WaitGeo(A, '203.0.113.70', 'Testland') and
    WaitGeo(A, '203.0.113.71', 'Testland') and WaitGeo(A, '203.0.113.72', 'Testland'));
  R := Forced(A);
  Check('the cleanup forgets the two looked up 300 days ago (' + R + ')', Pos(', 2 locations and', R) > 0);
  Check('here at once', (StrPas(A.GeoOf(PChar('203.0.113.70'))) = 'Unknown') and
    (StrPas(A.GeoOf(PChar('203.0.113.71'))) = 'Unknown') and (StrPas(A.GeoOf(PChar('203.0.113.72'))) = 'Testland'));
  Check('the one nobody looked up leaves the database at the next exchange', WaitSql('SELECT COUNT(*) FROM af_db_geo ' +
    'WHERE address = ''203.0.113.70''', '0', 15));
  Check('the one another server looked up since stays there', Scalar('SELECT COUNT(*) FROM af_db_geo WHERE address = ' +
    '''203.0.113.71''') = '1');
  Check('and so does the recent one', Scalar('SELECT COUNT(*) FROM af_db_geo WHERE address = ''203.0.113.72''') = '1');
  Check('server 12 still has its own copies until its cleanup', (StrPas(B.GeoOf(PChar('203.0.113.70'))) = 'Testland') and
    (StrPas(B.GeoOf(PChar('203.0.113.72'))) = 'Testland'));
  R := Forced(A);
  Check('the next cleanup finds nothing more (' + R + ')', Pos(', 0 locations and', R) > 0);
end;

{ ---------------- F. a limit without a valid value ---------------- }

procedure PartF;
var
  Id: LongInt;
begin
  WriteLn('--- F. a limit without a valid value');
  A.Extra := '[Website]' + LineEnding + 'WebSettings = 1' + LineEnding + 'WebVerdicts = 1' + LineEnding + '[Retention]' +
    LineEnding + 'AddressDays = 18O';
  WriteIni(A, Port);
  Check('server 11 publishes it as no limit', WaitSql('SELECT retention LIKE ''AddressDays=0;%'' FROM af_web_servers WHERE ' +
    'server_id = 11', '1', 15));
  Check('so server 12, with 180 days, cuts no address either', StorageSays(B, 'in effect: addresses for ever'));
  Id := Request(0, 'shared', 'Retention.AddressDays=180', '', 'Admin3');
  Check('the website sets 180 days, the value in use anyway (' + Answer(Id, 20) + ')',
    Answered(Id, 'done: 1 shared value(s) set'));
  Check('server 11 writes it into its file and cuts again', StorageSays(A, 'in effect: addresses 180 d / 50') and
    (Pos('AddressDays = 180', ReadBytes(A.Ini)) > 0));
  Check('and so does server 12', StorageSays(B, 'in effect: addresses 180 d / 50'));
end;

procedure Tidy;
begin
  DeleteMatching(WorkDir + 'afweb-*');
  DeleteMatching(WorkDir + 'backup' + PathDelim + 'antifake-settings-*.ini');
end;

begin
  if ParamCount < 7 then
  begin
    WriteLn('Usage: afweb <antifake library> <host> <port> <db> <user> <password> <afforget program> [<library of 2.1.1>]');
    Halt(2);
  end;
  WorkDir := IncludeTrailingPathDelimiter(GetCurrentDir);
  Host := ParamStr(2);
  Port := ParamStr(3);
  DbName := ParamStr(4);
  User := ParamStr(5);
  Password := ParamStr(6);
  ForgetExe := ExpandFileName(ParamStr(7));
  Tidy;
  LogFrom := Length(LogText);
  A.Id := 11;
  A.Dll := ExpandFileName(ParamStr(1));
  A.Db := WorkDir + 'afweb-a.dat';
  A.Ini := WorkDir + 'afweb-a.ini';
  A.Extra := '[Website]' + LineEnding + 'WebSettings = 1' + LineEnding + 'WebVerdicts = 1';
  B.Id := 12;
  B.Dll := WorkDir + 'afweb-b' + ExtractFileExt(A.Dll);
  B.Db := WorkDir + 'afweb-b.dat';
  B.Ini := WorkDir + 'afweb-b.ini';
  B.Extra := '[Website]' + LineEnding + 'WebState = 0' + LineEnding + 'WebVerdicts = 1';
  CopyFileTo(A.Dll, B.Dll);
  O.Id := 13;
  O.Old := True;
  O.Dll := '';
  if ParamStr(8) <> '' then
  begin
    O.Dll := WorkDir + 'afweb-o' + ExtractFileExt(A.Dll);
    CopyFileTo(ExpandFileName(ParamStr(8)), O.Dll);
  end;
  O.Db := WorkDir + 'afweb-o.dat';
  O.Ini := WorkDir + 'afweb-o.ini';

  C := TMyConnection.Create;
  C.Host := Host;
  C.Port := StrToIntDef(Port, 3306);
  C.Database := DbName;
  C.User := User;
  C.Password := Password;
  C.Connect;
  DropTables;

  Start(A);
  Start(B);
  try
    PartA;
    PartB;
    PartC;
    PartMark;
    PartD;
    PartE;
    PartF;
  except
    on E: Exception do
    begin
      WriteLn('[FAIL] the test stopped: ', E.Message);
      Inc(Failures);
    end;
  end;
  Close(A);
  Close(B);
  if O.Lib <> NilHandle then Close(O);
  DropTables;
  C.Free;
  Tidy;
  if Failures = 0 then
    WriteLn('ALL TESTS PASSED')
  else
    WriteLn(Failures, ' TEST(S) FAILED');
  Halt(Failures);
end.
