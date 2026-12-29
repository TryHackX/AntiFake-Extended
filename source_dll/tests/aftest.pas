program aftest;

{ The AntiFake library on its own, without a game server and without the network: the file and
  its journal, the reading of broken files, the settings, the cleanup, the searches, the places,
  the multi-account links, the notices and the command names. Local addresses must never start
  lookup threads, however often the script asks. Windows only (it counts the threads of the
  process).
    aftest.exe <antifake_dll.dll> [a copy of a real database file, only read]

  Built from the library folder (source_dll), on Windows with FPC 3.2 for i386:
    mkdir build\test
    fpc -Mobjfpc -Sh -O2 -Fu. -FUbuild\test -FEbuild\test tests\aftest.pas
  and run in build\test next to a copy of build\win32\antifake_dll.dll. }

{$mode objfpc}{$H+}

uses
  Windows, SysUtils, Classes, Math, sockets, dynlibs;

type
  { a database server that knows no password yet: every login has to take the full path of
    caching_sha2_password, and none gets in }
  TFakeDb = class(TThread)
  private
    FListen: LongInt;
    procedure Serve(S: LongInt);
  protected
    procedure Execute; override;
  public
    Port: LongInt;
    Logins, Asked, Sent: LongInt;   { how many came, asked for its key, sent the password encrypted }
    constructor Create;
    destructor Destroy; override;
  end;

  TThreadEntry32 = record
    dwSize, cntUsage, th32ThreadID, th32OwnerProcessID: DWORD;
    tpBasePri, tpDeltaPri: LongInt;
    dwFlags: DWORD;
  end;
  TJoinMark = function(IP: PChar; Index: LongInt): PChar; cdecl;
  TGeoText = function(IP: PChar): PChar; cdecl;
  TGeoCheck = procedure(IP: PChar); cdecl;
  TPathProc = procedure(Path: PChar); cdecl;
  TFlag = function: Boolean; cdecl;
  TCount = function: LongInt; cdecl;
  TLogin = function(Name, SteamID, HWID, IP: PChar; IncLoginCount: Boolean): LongInt; cdecl;
  TNameOf = function(Index: LongInt): PChar; cdecl;
  TRollback = procedure(ProfileIdx: LongInt; Name, HWID, IP: PChar; Flags: LongInt); cdecl;
  TCountRest = function(ProfileIdx: LongInt): LongInt; cdecl;
  TAddSample = procedure(Index: LongInt; Name, Steam, Hwid, IP, VisitName: PChar; Played, Spectator: LongInt); cdecl;
  TStartTask = procedure(PlayerID, TaskType, Kind, SortMethod, TargetIndex, MaxResults: LongInt;
    SearchPhrase: PChar; SearchAll, ComparePartial, FilterFirst, FilterLast, FilterAll: Boolean); cdecl;
  TTaskFlag = function(PlayerID: LongInt): Boolean; cdecl;
  TSelect = procedure(PlayerID: LongInt); cdecl;
  TItemText = function(ItemIdx: LongInt): PChar; cdecl;
  TNameLookup = function(Key: PChar): LongInt; cdecl;
  TLoadIni = function(Path: PChar): Boolean; cdecl;
  TSettingInt = function(Name: PChar): LongInt; cdecl;
  TSettingStr = function(Name: PChar): PChar; cdecl;
  TMaint = function(Force: Boolean): Boolean; cdecl;
  TReport = function: PChar; cdecl;
  TConv = function(Text: PChar): PChar; cdecl;
  TVisitNote = procedure(Index: LongInt; Name, Hwid, IP: PChar; AddSeconds: LongInt); cdecl;
  TVisitCount = function(Index: LongInt): LongInt; cdecl;
  TItemCount = function(ItemIdx: LongInt): LongInt; cdecl;
  TVoidProc = procedure; cdecl;
  TRestore = function(Name: PChar): Boolean; cdecl;
  TMultiLinks = function(ProfileIdx, MaxNames: LongInt): PChar; cdecl;
  TSetVerdict = function(A, B, Verdict: LongInt; By: PChar): Boolean; cdecl;
  TGetVerdict = function(A, B: LongInt): PChar; cdecl;
  TRunCmd = function(Slot: LongInt; Cmd, Params: PChar; IsAdmin: Boolean; Who: PChar): LongInt; cdecl;
  TSlotFlag = function(Slot: LongInt): Boolean; cdecl;
  TSlotCount = function(Slot: LongInt): LongInt; cdecl;
  TSlotLine = function(Slot, Index: LongInt): PChar; cdecl;
  TSetOnline = procedure(Slot, ProfileIdx: LongInt; Name, IP, Hwid: PChar; IsAdmin: Boolean); cdecl;
  TAddTime = procedure(Index, TimePlayed, TimeSpectator: LongInt); cdecl;
  TMultiNotice = function(ProfileIdx: LongInt; PlayerName: PChar): PChar; cdecl;

function CreateToolhelp32Snapshot(Flags, Pid: DWORD): THandle; stdcall; external 'kernel32.dll';
function Thread32First(Snap: THandle; var Entry: TThreadEntry32): BOOL; stdcall; external 'kernel32.dll';
function Thread32Next(Snap: THandle; var Entry: TThreadEntry32): BOOL; stdcall; external 'kernel32.dll';

var
  Failures: Integer = 0;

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

constructor TFakeDb.Create;
var
  A: TInetSockAddr;
  Len: TSockLen;
begin
  FListen := fpSocket(AF_INET, SOCK_STREAM, 0);
  FillChar(A, SizeOf(A), 0);
  A.sin_family := AF_INET;
  A.sin_addr := StrToNetAddr('127.0.0.1');
  fpBind(FListen, @A, SizeOf(A));
  fpListen(FListen, 5);
  Len := SizeOf(A);
  fpGetSockName(FListen, @A, @Len);
  Port := NToHs(A.sin_port);
  inherited Create(False);
end;

destructor TFakeDb.Destroy;
begin
  Terminate;
  CloseSocket(FListen);
  inherited Destroy;
end;

procedure TFakeDb.Execute;
var
  S: LongInt;
begin
  while not Terminated do
  begin
    S := fpAccept(FListen, nil, nil);
    if S < 0 then Exit;
    Serve(S);
    CloseSocket(S);
  end;
end;

procedure TFakeDb.Serve(S: LongInt);

  procedure Say(Seq: LongInt; const Text: AnsiString);
  var P: AnsiString;
  begin
    P := Chr(Length(Text)) + #0#0 + Chr(Seq) + Text;
    fpSend(S, @P[1], Length(P), 0);
  end;

  function Hear: AnsiString;
  var Buf: array[0..1023] of AnsiChar; n: LongInt;
  begin
    Result := '';
    repeat
      n := fpRecv(S, @Buf[0], SizeOf(Buf), 0);
      if n <= 0 then Exit;
      SetLength(Result, Length(Result) + n);
      Move(Buf[0], Result[Length(Result) - n + 1], n);
    until (Length(Result) >= 4) and (Length(Result) >= 4 + Ord(Result[1]) + Ord(Result[2]) shl 8);
    Delete(Result, 1, 4);
  end;

var
  Answer: AnsiString;
begin
  Say(0, #10'8.4.0-test'#0 + #1#0#0#0 + 'abcdefgh'#0 + #$09#$A2 + #255 + #2#0 + #$08#0 + #21 + StringOfChar(#0, 10) +
    'ijklmnopqrst'#0 + 'caching_sha2_password'#0);
  Hear;
  Say(2, #1#4);
  Inc(Logins);
  Answer := Hear;
  if Answer = #2 then Inc(Asked)
  else if Length(Answer) = 64 then Inc(Sent);
end;

function ThreadCount: LongInt;
var
  Snap: THandle;
  E: TThreadEntry32;
begin
  Result := 0;
  Snap := CreateToolhelp32Snapshot(4, 0);
  E.dwSize := SizeOf(E);
  if Thread32First(Snap, E) then
    repeat
      if E.th32OwnerProcessID = GetCurrentProcessId then
        Inc(Result);
      E.dwSize := SizeOf(E);
    until not Thread32Next(Snap, E);
  CloseHandle(Snap);
end;

var
  Lib: TLibHandle;
  ZLib: TLibHandle;
  JoinString, GeoString: TGeoText;
  JoinMark: TJoinMark;
  CheckGeo: TGeoCheck;
  StartSave, StartLoad: TPathProc;
  SaveDone, SaveFailed, SaveBusy, LoadDone, LoadFailed, LoadBusy, SaveAfterLoad: TFlag;
  ProfileCount: TCount;
  LoginPlayer: TLogin;
  ProfileName: TNameOf;
  Rollback: TRollback;
  CountRest: TCountRest;
  AddSample: TAddSample;
  StartTask: TStartTask;
  TaskDone: TTaskFlag;
  SelectResult, ClearTask: TSelect;
  ResultCount: TCount;
  ItemName, ItemStr: TItemText;
  Rows, Empty: LongInt;
  ByHwid, BySteam: TNameLookup;
  LoadIni: TLoadIni;
  SettingInt: TSettingInt;
  SettingStr: TSettingStr;
  Maint: TMaint;
  MaintReport: TReport;
  Conv: TConv;
  VisitNote: TVisitNote;
  VisitCount: TVisitCount;
  Keeper: LongInt;
  IpCount: TItemCount;
  IniPath, SteamIni: AnsiString;
  SteamNote: TPathProc;
  Similar: TItemCount;
  MultiLinks: TMultiLinks;
  SetVerdict: TSetVerdict;
  GetVerdict: TGetVerdict;
  MultiStats: TReport;
  JournalFlush: TVoidProc;
  LoadNote, NoticeLine, AdminWarning: TReport;
  Held: TFileStream;
  MysqlStatus: TReport;
  MysqlIni: AnsiString;
  JournalStatus, BackupList: TReport;
  RestoreBackup: TRestore;
  JrnIni, JrnPath, NewDb, NewJrn: AnsiString;
  RunCmd: TRunCmd;
  SlotBusy: TSlotFlag;
  JournalFinal: TFlag;
  ItemIndex: TItemCount;
  MultiIni: AnsiString;
  Alone, One, Two: LongInt;
  Polish, Plain: AnsiString;
  Older: LongInt;
  SteamTick: TVoidProc;
  SteamInfo: TNameOf;
  SteamStatus: TReport;
  L: TStringList;
  T0, Build, Lookup: QWord;
  Ok: Boolean;
  Before, Peak, n, i: LongInt;
  S, DbPath, BakPath: AnsiString;
  JoinSilent, LocateLocal: Boolean;
  SizeBefore: Int64;
  OutCount: TSlotCount;
  OutLine: TSlotLine;
  SetOnline: TSetOnline;
  RenderRes: TSelect;
  HkIdx, UpIdx, AIdx, ZzTwo, ZzOne: LongInt;
  Said: AnsiString;
  { the audit of 2026-09-23 }
  AuditIni, LongName, Line: AnsiString;
  { the audit of 2026-10-06 }
  LogLine: TPathProc;
  LogMark, LogText, LogPath, OldLog, LogOut, LogIn: AnsiString;
  LogWait: Integer;
  LoginResult: TVisitCount;
  ProfileHwid, PlayedOf, FirstDate: TNameOf;
  AddTime: TAddTime;
  MultiNoticeFn: TMultiNotice;
  NetA, NetB, ShX, ShY, MnA, MnB: LongInt;
  Played: Int64;
  Lines: TStringList;
  OldDb, Yesterday: AnsiString;
  { round 3 of 2026-09-23 }
  LoadMillis: TCount;
  StartedTask: TSlotFlag;
  ClearOnline, ClearResult: TSelect;
  R3Db: AnsiString;
  RGhost, REcho, RDelta, RAlpha, RCharlie, RBravo: LongInt;
  RHash1, RHashKowal, RAt2, RCaret1, RTopGun, RTop, RCount, RBigTime, RBig, RHash99, RDots, RGone: LongInt;
  TiedA, TiedB, TiedC, StrongA, StrongB, StrongC, SignsA, SignsB, HomeA, HomeB: LongInt;
  Letters: Boolean;
  RSchoolA, RSchoolB: LongInt;
  FgDb, FgOld, FgBad, FgNew, FgCode: AnsiString;
  Db: TFakeDb;

  { settings.ini for one test: the given lines, and nothing else }
  procedure UseIni(const Text: array of AnsiString);
  var k: LongInt; F: TStringList;
  begin
    F := TStringList.Create;
    try
      for k := 0 to High(Text) do F.Add(Text[k]);
      F.SaveToFile(AuditIni);
    finally F.Free; end;
    LoadIni(PChar(AuditIni));
  end;

  { the next notice for slot 0 (every admin and the console), '' when none came in Millis }
  function AdminNotice(Millis: LongInt): AnsiString;
  var T: LongInt; N: AnsiString;
  begin
    Result := '';
    T := 0;
    repeat
      N := StrPas(NoticeLine());
      if Copy(N, 1, 2) = '0|' then
      begin
        Result := N;
        Exit;
      end;
      if N = '' then begin Sleep(10); Inc(T, 10); end;
    until T >= Millis;
  end;

  procedure WaitSave;
  var T: LongInt;
  begin
    T := 0;
    while (T < 500) and not SaveDone() do begin Sleep(20); Inc(T); end;
  end;

  procedure WaitLoad;
  var T: LongInt;
  begin
    T := 0;
    while (T < 500) and not LoadDone() do begin Sleep(20); Inc(T); end;
  end;

  function FileLen(const Path: AnsiString): Int64;
  var F: file of Byte;
  begin
    Result := -1;
    if not FileExists(Path) then Exit;
    AssignFile(F, Path); Reset(F);
    Result := FileSize(F);
    CloseFile(F);
  end;

  { the copies of a database in the backup folder beside it }
  function CountBackups(const Path: AnsiString): LongInt;
  var SR: TSearchRec;
  begin
    Result := 0;
    if FindFirst(ExtractFilePath(Path) + 'backup' + PathDelim + 'antifake-*.dat', faAnyFile, SR) = 0 then
    begin
      repeat
        Inc(Result);
      until FindNext(SR) <> 0;
      FindClose(SR);
    end;
  end;

  { every date of today in a database file, moved back by so many days }
  procedure AgeFile(const Path: AnsiString; Days: LongInt);
  var
    F: TFileStream;
    Data: AnsiString;
    D, Lo, Hi: Double;
    k: LongInt;
    Q: Int64;
  begin
    Lo := Now - 1;
    Hi := Now + 1;
    F := TFileStream.Create(Path, fmOpenReadWrite);
    try
      SetLength(Data, F.Size);
      F.ReadBuffer(Data[1], Length(Data));
      k := 1;
      while k <= Length(Data) - 7 do
      begin
        { compared as whole numbers: what is no date may be no number either }
        Move(Data[k], Q, 8);
        if (Q >= PInt64(@Lo)^) and (Q <= PInt64(@Hi)^) then
        begin
          D := PDouble(@Q)^ - Days;
          Move(D, Data[k], 8);
          Inc(k, 7);
        end;
        Inc(k);
      end;
      F.Position := 0;
      F.WriteBuffer(Data[1], Length(Data));
    finally F.Free; end;
  end;

  procedure Truncate(const Path: AnsiString; Keep: Int64);
  var Src, Dst: TFileStream; Buf: array[0..4095] of Byte; Todo, Chunk: Int64;
  begin
    Src := TFileStream.Create(Path, fmOpenRead or fmShareDenyNone);
    Dst := TFileStream.Create(Path + '.cut', fmCreate);
    try
      Todo := Keep;
      while Todo > 0 do
      begin
        Chunk := Todo; if Chunk > SizeOf(Buf) then Chunk := SizeOf(Buf);
        Src.ReadBuffer(Buf, Chunk);
        Dst.WriteBuffer(Buf, Chunk);
        Todo := Todo - Chunk;
      end;
    finally Src.Free; Dst.Free; end;
    DeleteFile(Path);
    RenameFile(Path + '.cut', Path);
  end;

  { a command as the script hands it over, and every line of the answer }
  function Ask(Slot: LongInt; const C, P: AnsiString; Admin: Boolean): AnsiString;
  var T, k: LongInt;
  begin
    Result := '';
    RunCmd(Slot, PChar(C), PChar(P), Admin, PChar('test'));
    T := 0;
    while (T < 500) and SlotBusy(Slot) do begin Sleep(10); Inc(T); end;
    for k := 0 to OutCount(Slot) - 1 do Result := Result + StrPas(OutLine(Slot, k)) + #10;
  end;

  function Occurs(const Sub, S: AnsiString): LongInt;
  var k: LongInt;
  begin
    Result := 0;
    for k := 1 to Length(S) - Length(Sub) + 1 do
      if Copy(S, k, Length(Sub)) = Sub then Inc(Result);
  end;

  { a command that starts a search: its first lines, then the table once the search is done }
  function AskList(Slot: LongInt; const C, P: AnsiString): AnsiString;
  var T, k: LongInt;
  begin
    Result := Ask(Slot, C, P, True);
    T := 0;
    while (T < 500) and not TaskDone(Slot) do begin Sleep(10); Inc(T); end;
    RenderRes(Slot);
    T := 0;
    while (T < 500) and SlotBusy(Slot) do begin Sleep(10); Inc(T); end;
    for k := 0 to OutCount(Slot) - 1 do Result := Result + StrPas(OutLine(Slot, k)) + #10;
  end;

  { any command as the script hands it over, by a player or an admin: its lines, and the table
    of the search it started (the way the script asks: Command_Started_Task) }
  function AskAll(Slot: LongInt; const C, P: AnsiString; Admin: Boolean): AnsiString;
  var T, k: LongInt;
  begin
    Result := '';
    if RunCmd(Slot, PChar(C), PChar(P), Admin, PChar('test')) = 0 then Exit;
    T := 0;
    while (T < 500) and SlotBusy(Slot) do begin Sleep(10); Inc(T); end;
    for k := 0 to OutCount(Slot) - 1 do Result := Result + StrPas(OutLine(Slot, k)) + #10;
    if not StartedTask(Slot) then Exit;
    T := 0;
    while (T < 500) and not TaskDone(Slot) do begin Sleep(10); Inc(T); end;
    RenderRes(Slot);
    T := 0;
    while (T < 500) and SlotBusy(Slot) do begin Sleep(10); Inc(T); end;
    for k := 0 to OutCount(Slot) - 1 do Result := Result + StrPas(OutLine(Slot, k)) + #10;
  end;

  { a log, read without holding it }
  function LogHas(const Path, Text: AnsiString): Boolean;
  var F: TFileStream; Buf: AnsiString;
  begin
    Result := False;
    if not FileExists(Path) then Exit;
    F := TFileStream.Create(Path, fmOpenRead or fmShareDenyNone);
    try
      SetLength(Buf, F.Size);
      if Length(Buf) > 0 then SetLength(Buf, F.Read(Buf[1], Length(Buf)));
    finally F.Free; end;
    Result := Pos(Text, Buf) > 0;
  end;

  function FileText(const Path: AnsiString): AnsiString;
  var F: TFileStream;
  begin
    Result := '';
    if not FileExists(Path) then Exit;
    F := TFileStream.Create(Path, fmOpenRead or fmShareDenyNone);
    try
      SetLength(Result, F.Size);
      if Length(Result) > 0 then F.ReadBuffer(Result[1], Length(Result));
    finally F.Free; end;
  end;

  { a place for every address, written into a file of the library before the ones it has }
  procedure AddPlaces(const Path: AnsiString; const IPs: array of AnsiString);
  const
    PROFILE_SIZE = 200;
    ENTRY_SIZE = 109;
    PLACE_SIZE = 515;
  var
    F: TFileStream;
    Data, Place: AnsiString;
    W: Word;
    Count, P, i, k, n: LongInt;
  begin
    Data := FileText(Path);
    Move(Data[9], Count, 4);
    P := 13;
    for i := 1 to Count do
    begin
      n := 0;
      for k := 0 to 3 do begin Move(Data[P + 192 + k * 2], W, 2); Inc(n, W); end;
      Inc(P, PROFILE_SIZE + n * ENTRY_SIZE);
    end;
    Move(Data[P], n, 4);
    Inc(n, Length(IPs));
    Move(n, Data[P], 4);
    for k := High(IPs) downto 0 do
    begin
      Place := StringOfChar(#0, PLACE_SIZE);
      Move(IPs[k][1], Place[1], Length(IPs[k]));
      Insert(Place, Data, P + 4);
    end;
    F := TFileStream.Create(Path, fmCreate);
    try
      F.WriteBuffer(Data[1], Length(Data));
    finally F.Free; end;
  end;

  { the notices of a slot until one has Last in it, at most 20 seconds }
  function Heard(Slot: LongInt; const Last: AnsiString): AnsiString;
  var T: LongInt; N, Mine: AnsiString;
  begin
    Result := '';
    Mine := IntToStr(Slot) + '|';
    T := 0;
    repeat
      N := StrPas(NoticeLine());
      if Copy(N, 1, Length(Mine)) = Mine then Result := Result + N + #10;
      if Pos(Last, N) > 0 then Exit;
      if N = '' then begin Sleep(10); Inc(T); end;
    until T >= 2000;
  end;

  { waits at most 5 seconds for it }
  function LogGets(const Path, Text: AnsiString): Boolean;
  var T: LongInt;
  begin
    T := 0;
    while (T < 50) and not LogHas(Path, Text) do begin Sleep(100); Inc(T); end;
    Result := T < 50;
  end;

  function TooWide(const Text: string; Most: LongInt): Boolean;
  var L: TStringList; k: LongInt;
  begin
    Result := False;
    L := TStringList.Create;
    try
      L.Text := Text;
      for k := 0 to L.Count - 1 do
        if Length(L[k]) > Most then Result := True;
    finally L.Free; end;
  end;

  { an answer with the settings of a fresh file: a player may ask only about themselves }
  function AskSelf(Slot: LongInt; const Cmd, Params: AnsiString): AnsiString;
  begin
    UseIni(['CommandCooldownSeconds = 0', 'HeavyCooldownSeconds = 0', 'MaxListsPerSecond = 60']);
    Result := AskAll(Slot, Cmd, Params, False);
  end;

  { until the worker of the slot is done }
  procedure WaitSlot(Slot: LongInt);
  var T: LongInt;
  begin
    T := 0;
    while (T < 1000) and SlotBusy(Slot) do begin Sleep(5); Inc(T); end;
  end;

  { how many numbered rows a table has when the numbers of one column ("#12", "95 (3)") only go
    up, or only down; 0 when they do not }
  function RowsInOrder(const S: AnsiString; Col: LongInt; Up: Boolean): LongInt;
  var L: TStringList; Cell: AnsiString; k, c, V, Last: LongInt;
  begin
    Result := 0;
    Last := 0;
    L := TStringList.Create;
    try
      L.Text := S;
      for k := 0 to L.Count - 1 do
      begin
        Cell := L[k] + ' | ';
        if StrToIntDef(Trim(Copy(Cell, 1, Pos(' | ', Cell) - 1)), 0) <= 0 then Continue;
        for c := 2 to Col do Delete(Cell, 1, Pos(' | ', Cell) + 2);
        Cell := Trim(Copy(Cell, 1, Pos(' | ', Cell) - 1));
        if Copy(Cell, 1, 1) = '#' then Delete(Cell, 1, 1);
        V := StrToIntDef(Copy(Cell + ' ', 1, Pos(' ', Cell + ' ') - 1), -1);
        if (Result > 0) and ((Up and (V < Last)) or (not Up and (V > Last))) then begin Result := 0; Exit; end;
        Last := V;
        Inc(Result);
      end;
    finally L.Free; end;
  end;

  { the rows of a list name these accounts in this order ("| Name ") }
  function InOrder(const S: AnsiString; const Names: array of AnsiString): Boolean;
  var k, P, Last: LongInt;
  begin
    Result := True;
    Last := 0;
    for k := 0 to High(Names) do
    begin
      P := Pos('| ' + Names[k] + ' ', S);
      if (P = 0) or (P < Last) then
      begin
        WriteLn('       not in order: ', Names[k]);
        Result := False;
        Exit;
      end;
      Last := P;
    end;
  end;

  { the line of the answer that holds Sub }
  function LineWith(const S, Sub: AnsiString): AnsiString;
  var L: TStringList; k: LongInt;
  begin
    Result := '';
    L := TStringList.Create;
    try
      L.Text := S;
      for k := 0 to L.Count - 1 do
        if Pos(Sub, L[k]) > 0 then
        begin
          Result := L[k];
          Exit;
        end;
    finally L.Free; end;
  end;

const
  CAPITALS: array[0..3] of AnsiString = ('R'#$D3#$AF'A', 'W'#$CA#$AF, #$AF#$D3#$A3'W', 'M'#$CA#$AF'NY');
  Locals: array[0..7] of AnsiString = ('127.0.0.1', '10.1.2.3', '192.168.0.10', '172.20.5.1', '169.254.1.1',
    '100.64.0.1', 'localhost', '');
  CmdPlain: array[0..5] of AnsiString = ('search', 'status', 'help', 'next', 'prev', 'page');
  Named: array[0..11] of AnsiString = ('af_search', 'afsearch', 'af_status', 'afstatus', 'af_help', 'afhelp',
    'af_next', 'afnext', 'af_prev', 'afprev', 'af_page', 'afpage');
  EVERY_COMMAND: array[0..59] of AnsiString = ('af_search', 'afsearch', 'searchall', 'smartsearch', 'advancedsearch',
    'privacy', 'privacyall', 'checkp', 'checkd', 'statusa', 'af_status', 'afstatus', 'mystatus', 'mynames', 'listprofiles',
    'listprofilesonline', 'listonline', 'online', 'showid', 'showprofileid', 'visits', 'uniquevisits', 'uvisits',
    'locations', 'visitstats', 'visitmetrics', 'visitsof', 'whofrom', 'locate', 'locateall', 'showlocate', 'geosearch',
    'steam', 'mysteam', 'steamstatus', 'multi', 'multiaccounts', 'multiset', 'setmulti', 'storage', 'afstorage',
    'antifake', 'af_help', 'afhelp', 'af_next', 'afnext', 'af_prev', 'afprev', 'af_page', 'afpage', 'lastvisits',
    'lastvisitors', 'af_days', 'afdays', 'af_balance', 'afbalance', 'af_pair', 'afpair', 'af_forget', 'afforget');
  EVERY_FORM: array[0..8] of AnsiString = ('visitsp', 'uniquevisitsi', 'uvisitsid', 'statusaid', 'af_statusp', 'multii',
    'privacyid', 'privacyalli', 'checkpp');
  OWN_COMMANDS: array[0..5] of AnsiString = ('visits', 'uniquevisits', 'locations', 'steam', 'locate', 'af_status');
begin
  Lib := LoadLibrary(ParamStr(1));
  Check('library loads', Lib <> NilHandle);
  if Lib = NilHandle then
    Halt(1);
  JoinString := TGeoText(GetProcedureAddress(Lib, 'Get_Geo_Join_String'));
  GeoString := TGeoText(GetProcedureAddress(Lib, 'Get_Geo_String'));
  CheckGeo := TGeoCheck(GetProcedureAddress(Lib, 'Check_And_Update_Geo'));
  Check('geo exports found', Assigned(JoinString) and Assigned(GeoString) and Assigned(CheckGeo));
  JoinMark := TJoinMark(GetProcedureAddress(Lib, 'Get_Join_Mark'));
  Check('nothing is marked at a join nobody knows anything about', Assigned(JoinMark) and (StrPas(JoinMark(PChar('10.0.0.1'), -1)) = ''));
  { the time a load takes, for the line the admins get after a /recompile }
  LoadMillis := TCount(GetProcedureAddress(Lib, 'Get_Load_Millis'));
  Check('Get_Load_Millis is exported and says -1 before anything was read',
    Assigned(LoadMillis) and (LoadMillis() = -1));

  Sleep(200);
  Before := ThreadCount;
  Peak := Before;
  JoinSilent := True;
  LocateLocal := True;
  { the script asks every tick for 30 seconds: 1800 calls per join }
  for n := 1 to 1800 do
  begin
    for i := 0 to High(Locals) do
    begin
      if StrPas(JoinString(PChar(Locals[i]))) <> '' then
        JoinSilent := False;
      CheckGeo(PChar(Locals[i]));
    end;
    if n mod 100 = 0 then
    begin
      S := StrPas(GeoString(PChar(Locals[n div 100 mod 7])));
      if S <> 'Local network' then
        LocateLocal := False;
      Peak := Max(Peak, ThreadCount);
    end;
  end;
  Check(Format('no lookup threads for local addresses (threads %d before, %d at most)', [Before, Peak]), Peak <= Before);
  Check('join location stays empty for local players', JoinSilent);
  Check('!locate shows "Local network" for local addresses', LocateLocal);

  { ---- storage: a save never loses the old file, a damaged file never replaces the data ---- }
  StartSave := TPathProc(GetProcedureAddress(Lib, 'Start_Save_Binary'));
  StartLoad := TPathProc(GetProcedureAddress(Lib, 'Start_Load_Binary'));
  SaveDone := TFlag(GetProcedureAddress(Lib, 'Is_Save_Complete'));
  SaveFailed := TFlag(GetProcedureAddress(Lib, 'Is_Save_Error'));
  SaveBusy := TFlag(GetProcedureAddress(Lib, 'Is_Save_In_Progress'));
  LoadDone := TFlag(GetProcedureAddress(Lib, 'Is_Load_Complete'));
  LoadFailed := TFlag(GetProcedureAddress(Lib, 'Is_Load_Error'));
  SaveAfterLoad := TFlag(GetProcedureAddress(Lib, 'Save_After_Load'));
  LoadBusy := TFlag(GetProcedureAddress(Lib, 'Is_Load_In_Progress'));
  ProfileCount := TCount(GetProcedureAddress(Lib, 'Get_Profile_Count'));
  LoginPlayer := TLogin(GetProcedureAddress(Lib, 'Login_Player'));
  ProfileName := TNameOf(GetProcedureAddress(Lib, 'Get_Profile_Active_Name'));
  Rollback := TRollback(GetProcedureAddress(Lib, 'Rollback_Profile_Changes'));
  CountRest := TCountRest(GetProcedureAddress(Lib, 'Count_Login_Rest'));
  Check('storage exports found', Assigned(StartSave) and Assigned(StartLoad) and Assigned(SaveDone) and
    Assigned(LoadDone) and Assigned(ProfileCount) and Assigned(LoginPlayer) and Assigned(Rollback));

  { aftest.exe <dll> [database] also reads a real file (a copy: nothing is written to it) }
  if ParamStr(2) <> '' then
  begin
    StartLoad(PChar(ParamStr(2))); WaitLoad;
    Check(Format('the server database reads back (%d profiles)', [ProfileCount()]),
      (not LoadFailed()) and (ProfileCount() > 0));
  end;

  DbPath := ExpandFileName('aftest.dat');
  BakPath := DbPath + '.bak';
  if FileExists(DbPath) then DeleteFile(DbPath);
  if FileExists(BakPath) then DeleteFile(BakPath);
  if FileExists(ChangeFileExt(DbPath, '.jrn')) then DeleteFile(ChangeFileExt(DbPath, '.jrn'));

  { nothing is written before a database has been read: a server stopped in the middle of the
    reading would write its empty memory over the file }
  if ParamStr(2) = '' then
  begin
    StartSave(PChar(DbPath));
    Sleep(300);
    Check('no database is written before one has been read', not FileExists(DbPath));
  end;
  StartLoad(PChar(DbPath)); WaitLoad;
  Check('a missing file reads as an empty database', (not LoadFailed()) and (ProfileCount() = 0));
  { a new database is written at once (the script asks Save_After_Load after every load; the
    journal and what comes of it are tested with the journal below) }
  Check('a new database asks to be written at once, once', Assigned(SaveAfterLoad) and SaveAfterLoad() and
    not SaveAfterLoad());

  n := ProfileCount();
  LoginPlayer('Alice', '76561198000000001', 'HWALICE', '8.8.8.8', True);
  LoginPlayer('Bob', '76561198000000002', 'HWBOB', '8.8.4.4', True);
  LoginPlayer('Carol', '', 'HWCAROL', '9.9.9.9', True);
  Check('three players make three profiles', ProfileCount() = n + 3);

  { an empty name, HWID and IP must not join a player to somebody else }
  n := ProfileCount();
  LoginPlayer('Dave', '', '', '', True);
  Check('a player without HWID gets a profile of their own', ProfileCount() = n + 1);
  LoginPlayer('Erin', '', '', '', True);
  Check('a second player without HWID is not the same account', ProfileCount() = n + 2);

  StartSave(PChar(DbPath)); WaitSave;
  Check('the database is written', FileExists(DbPath) and not SaveFailed());
  SizeBefore := FileLen(DbPath);
  StartSave(PChar(DbPath)); WaitSave;
  Check('the previous file is kept as .bak', FileExists(BakPath) and (FileLen(BakPath) = SizeBefore));

  StartLoad(PChar(DbPath)); WaitLoad;
  Check('the database reads back', (not LoadFailed()) and (ProfileCount() = n + 2));

  { one byte short - the last section is cut: refused }
  Truncate(DbPath, SizeBefore - 1);
  StartLoad(PChar(DbPath)); WaitLoad;
  Check('a file one byte short is refused (its last section is cut short)', LoadFailed());

  { half a file: the load has to refuse it and leave the profiles alone }
  Truncate(DbPath, SizeBefore div 2);
  StartLoad(PChar(DbPath)); WaitLoad;
  Check('a truncated file is refused', LoadFailed());
  Check('the profiles in memory survive a refused load', ProfileCount() = n + 2);
  SizeBefore := FileLen(DbPath);
  StartSave(PChar(DbPath)); WaitSave;
  Check('nothing is written over a database that could not be read',
    SaveFailed() and (FileLen(DbPath) = SizeBefore));

  { the rollback of the only name leaves no empty row behind }
  StartLoad(PChar(BakPath)); WaitLoad;
  Check('the backup reads back', (not LoadFailed()) and (ProfileCount() = n + 2));
  i := ProfileCount();
  LoginPlayer('Zed', '', 'HWZED', '7.7.7.7', True);
  Check('the new player is added', ProfileCount() = i + 1);
  Rollback(i, 'Zed', 'HWZED', '7.7.7.7', 1 or 4 or 8);
  Check('the rolled back profile leaves no row with data', ProfileCount() = i + 1);
  LoginPlayer('Yuri', '', 'HWYURI', '6.6.6.6', True);
  Check('the emptied slot is used again instead of a new one', ProfileCount() = i + 1);
  Check('the slot carries the new player', StrPas(ProfileName(i)) = 'Yuri');

  { the list of profiles: an emptied one is not a row, and no row has an empty name }
  StartTask := TStartTask(GetProcedureAddress(Lib, 'Start_Search_Task'));
  TaskDone := TTaskFlag(GetProcedureAddress(Lib, 'Is_Task_Complete'));
  SelectResult := TSelect(GetProcedureAddress(Lib, 'Select_Task_Result'));
  ResultCount := TCount(GetProcedureAddress(Lib, 'Get_Result_Count'));
  ItemName := TItemText(GetProcedureAddress(Lib, 'Get_Result_Item_ActiveName'));
  ByHwid := TNameLookup(GetProcedureAddress(Lib, 'Find_Profile_By_HWID'));
  BySteam := TNameLookup(GetProcedureAddress(Lib, 'Find_Profile_By_Steam'));
  Check('lookup exports found', Assigned(ByHwid) and Assigned(BySteam));
  Check('list exports found', Assigned(StartTask) and Assigned(TaskDone) and Assigned(SelectResult) and
    Assigned(ResultCount) and Assigned(ItemName));
  i := ProfileCount();
  LoginPlayer('Ghost', '', 'HWGHOST', '5.5.5.5', True);
  Rollback(i, 'Ghost', 'HWGHOST', '5.5.5.5', 1 or 4 or 8);
  StartTask(1, 8 {TASK_LIST}, 0, 0 {SORT_ID_UP}, -1, 0, '', False, False, False, False, False);
  n := 0;
  while (n < 500) and not TaskDone(1) do begin Sleep(20); Inc(n); end;
  SelectResult(1);
  Rows := ResultCount();
  Empty := 0;
  for n := 0 to Rows - 1 do
    if StrPas(ItemName(n)) = '' then Inc(Empty);
  Check('no row of the profile list is empty', Empty = 0);
  Check('the emptied profile is left out of the list', Rows = ProfileCount() - 1);

  { the thread of a finished task is freed when the next one starts: this used to happen while
    its own lock was held, which could hang the server }
  ClearTask := TSelect(GetProcedureAddress(Lib, 'Clear_Task_Result'));
  Check('clear export found', Assigned(ClearTask));
  ClearTask(1);
  StartTask(1, 8 {TASK_LIST}, 0, 0, -1, 0, '', False, False, False, False, False);
  n := 0;
  while (n < 500) and not TaskDone(1) do begin Sleep(20); Inc(n); end;
  Check('a second task on the same slot finishes too', TaskDone(1));
  SelectResult(1);
  Check('the second task has the same rows', ResultCount() = Rows);

  { how long a join takes with a database that is not tiny: it used to read every profile
    and every entry of it, on the game thread and under the lock }
  T0 := GetTickCount64;
  for n := 1 to 20000 do
    LoginPlayer(PChar('P' + IntToStr(n)), PChar('S9' + IntToStr(1000000 + n)),
      PChar('HW' + IntToStr(n)), PChar('10.0.' + IntToStr(n div 250) + '.' + IntToStr(n mod 250)), True);
  Build := GetTickCount64 - T0;
  Check(Format('20000 accounts created (%d ms)', [Build]), ProfileCount() >= 20000);
  Ok := True;
  T0 := GetTickCount64;
  for n := 1 to 2000 do
  begin
    i := 1 + (n * 7) mod 20000;
    if LoginPlayer(PChar('P' + IntToStr(i)), PChar('S9' + IntToStr(1000000 + i)),
         PChar('HW' + IntToStr(i)), PChar('10.0.0.1'), False) < 0 then
      Ok := False;
  end;
  Lookup := GetTickCount64 - T0;
  Check(Format('2000 joins of known players found their account (%d ms)', [Lookup]), Ok);
  Check(Format('a join stays quick with 20000 accounts (%d ms for 2000)', [Lookup]), Lookup < 2000);
  Ok := True;
  for n := 1 to 50 do
  begin
    i := 1 + (n * 211) mod 20000;
    if ByHwid(PChar('HW' + IntToStr(i))) <> BySteam(PChar('S9' + IntToStr(1000000 + i))) then
      Ok := False;
  end;
  Check('the computer index and the Steam index point at the same account', Ok);
  Check('an unknown computer is not found', ByHwid(PChar('HW-NOBODY')) < 0);

  { the settings file: what is in it wins, what is missing keeps the built-in value, and a
    value outside the range is ignored }
  LoadIni := TLoadIni(GetProcedureAddress(Lib, 'Load_Settings'));
  SettingInt := TSettingInt(GetProcedureAddress(Lib, 'Get_Setting_Int'));
  SettingStr := TSettingStr(GetProcedureAddress(Lib, 'Get_Setting_Str'));
  Maint := TMaint(GetProcedureAddress(Lib, 'Run_Maintenance'));
  MaintReport := TReport(GetProcedureAddress(Lib, 'Get_Maintenance_Report'));
  IpCount := TItemCount(GetProcedureAddress(Lib, 'Get_Result_Item_IPsCount'));
  Check('settings exports found', Assigned(LoadIni) and Assigned(SettingInt) and
    Assigned(SettingStr) and Assigned(Maint) and Assigned(MaintReport) and Assigned(IpCount));

  LoadIni(PChar('does-not-exist.ini'));
  Check('without a file the built-in values are used',
    (SettingInt(PChar('saveintervalminutes')) = 15) and (SettingInt(PChar('addressdays')) = 180) and
    (SettingInt(PChar('loaded')) = 0) and (StrPas(SettingStr(PChar('databasefile'))) = 'nickreg/antifake.dat'));

  IniPath := ExpandFileName('aftest.ini');
  L := TStringList.Create;
  try
    L.Add('; a comment');
    L.Add('[General]');
    L.Add('DatabaseFile = other.dat');
    L.Add('SaveIntervalMinutes = 7');
    L.Add('[Commands]');
    L.Add('PlayerCommands = yes');
    L.Add('ChatLocate = 0');              { a setting that no longer exists is ignored }
    L.Add('ResultsPerPage = 999');        { out of range: stays 10 }
    L.Add('[Retention]');
    L.Add('AddressDays = 30');
    L.Add('MaxAddresses = 3');
    L.Add('NoSuchKey = 5');
    L.SaveToFile(IniPath);
  finally
    L.Free;
  end;
  Check('the settings file is read', LoadIni(PChar(IniPath)));
  Check('values from the file win',
    (StrPas(SettingStr(PChar('databasefile'))) = 'other.dat') and
    (SettingInt(PChar('saveintervalminutes')) = 7) and
    (SettingInt(PChar('playercommands')) = 1) and
    (SettingInt(PChar('addressdays')) = 30) and (SettingInt(PChar('maxaddresses')) = 3));
  Check('a value outside the range keeps the built-in one', SettingInt(PChar('resultsperpage')) = 10);
  Check('what the file does not say stays as it was', SettingInt(PChar('namedays')) = 0);

  { retention: the profile keeps its newest address and at most MaxAddresses of them }
  i := ProfileCount();
  LoginPlayer('Keeper', '', 'HW-KEEP', '1.1.1.1', True);
  LoginPlayer('Keeper', '', 'HW-KEEP', '1.1.1.2', True);
  LoginPlayer('Keeper', '', 'HW-KEEP', '1.1.1.3', True);
  LoginPlayer('Keeper', '', 'HW-KEEP', '1.1.1.4', True);
  LoginPlayer('Keeper', '', 'HW-KEEP', '1.1.1.5', True);
  Check('the addresses are collected', ProfileCount() = i + 1);
  Maint(True);
  StartTask(1, 8 {TASK_LIST}, 0, 0, -1, 0, '', False, False, False, False, False);
  n := 0;
  while (n < 500) and not TaskDone(1) do begin Sleep(20); Inc(n); end;
  SelectResult(1);
  Ok := False;
  for n := 0 to ResultCount() - 1 do
    if StrPas(ItemName(n)) = 'Keeper' then
      Ok := IpCount(n) = 3;
  Check('the cleanup leaves at most MaxAddresses addresses', Ok);
  Check('the cleanup says what it did', Pos('addresses', StrPas(MaintReport())) > 0);
  if FileExists(IniPath) then DeleteFile(IniPath);
  LoadIni(PChar('does-not-exist.ini'));

  { place names arrive in UTF-8 and the console draws one byte per character }
  Conv := TConv(GetProcedureAddress(Lib, 'Utf8_To_Console'));
  Check('text conversion export found', Assigned(Conv));
  if Assigned(Conv) then
  begin
    Check('a Swedish name keeps its letters',
      StrPas(Conv(PChar(#$56#$C3#$A4#$73#$74#$65#$72))) = 'V' + Chr($E4) + 'ster');
    { MysqlCodepage = 1250 (the default): the text is kept in that code page, every Polish
      letter has its byte }
    Check('a Polish name keeps its letters in code page 1250',
      StrPas(Conv(PChar(#$C5#$81#$C3#$B3#$64#$C5#$BA))) = Chr($A3) + Chr($F3) + 'd' + Chr($9F));
    Lines := TStringList.Create;
    try
      Lines.Add('[MySQL]');
      Lines.Add('MysqlCodepage = 1252');
      Lines.SaveToFile(IniPath);
    finally Lines.Free; end;
    LoadIni(PChar(IniPath));
    DeleteFile(IniPath);
    Check('with the Western code page a Polish name gets plain letters where it has none',
      StrPas(Conv(PChar(#$C5#$81#$C3#$B3#$64#$C5#$BA))) = 'L' + Chr($F3) + 'dz');
    LoadIni(PChar('does-not-exist.ini'));
    Check('plain ascii is left alone', StrPas(Conv(PChar('Vannas 123'))) = 'Vannas 123');
    Check('a sign the console has no letter for becomes a question mark',
      StrPas(Conv(PChar(#$E4#$B8#$AD))) = '?');
    { text that was already converted must survive a second pass unchanged }
    Check('converted text is not mangled again',
      StrPas(Conv(PChar('V' + Chr($E4) + 'ster'))) = 'V' + Chr($E4) + 'ster');
    Check('the old mojibake in the database is repaired',
      StrPas(Conv(PChar('V' + Chr($C3) + Chr($A4) + 'ster'))) = 'V' + Chr($E4) + 'ster');
  end;

  { the visit log: one visit per account and address, extended while the player keeps playing }
  VisitNote := TVisitNote(GetProcedureAddress(Lib, 'Visit_Note'));
  VisitCount := TVisitCount(GetProcedureAddress(Lib, 'Get_Visit_Count'));
  Check('visit exports found', Assigned(VisitNote) and Assigned(VisitCount));
  Keeper := ProfileCount();
  LoginPlayer('Visitor', '', 'HW-VIS', '8.8.8.8', True);
  Check('the visitor has an account', ProfileCount() = Keeper + 1);
  VisitNote(Keeper, PChar('Visitor'), PChar('HW-VIS'), PChar('8.8.8.8'), 60);
  Check('the first visit is written', VisitCount(Keeper) = 1);
  VisitNote(Keeper, PChar('Visitor'), PChar('HW-VIS'), PChar('8.8.8.8'), 60);
  VisitNote(Keeper, PChar('Visitor'), PChar('HW-VIS'), PChar('8.8.8.8'), 60);
  Check('playing on does not add visits', VisitCount(Keeper) = 1);
  VisitNote(Keeper, PChar('Visitor'), PChar('HW-VIS'), PChar('9.9.9.9'), 30);
  Check('another address is another visit', VisitCount(Keeper) = 2);
  StartTask(1, 12 {TASK_VISITS}, 0, 0, Keeper, 0, '', False, False, False, False, False);
  n := 0;
  while (n < 500) and not TaskDone(1) do begin Sleep(20); Inc(n); end;
  SelectResult(1);
  Check('both visits are listed', ResultCount() = 2);
  { a visit begins when its first seconds were played (30 and 60 of them here), not when they were
    written down }
  FirstDate := TNameOf(GetProcedureAddress(Lib, 'Get_Result_Item_FirstUsedDate'));
  { the library writes its numbers with a dot, whatever the language of the system }
  Check('a visit begins the seconds it was given before they were written down',
    Assigned(FirstDate) and
    (StrToFloatDef(StringReplace(StrPas(FirstDate(0)), '.', DefaultFormatSettings.DecimalSeparator, []), Now) < Now - 29 / 86400) and
    (StrToFloatDef(StringReplace(StrPas(FirstDate(1)), '.', DefaultFormatSettings.DecimalSeparator, []), Now) < Now - 29 / 86400));
  { sort:time shows the longer visit first (180 s from 8.8.8.8, then 30 s) }
  ItemStr := TItemText(GetProcedureAddress(Lib, 'Get_Result_Item_String'));
  StartTask(1, 12 {TASK_VISITS}, 0, 5 {SORT_TIME_DOWN}, Keeper, 0, '', False, False, False, False, False);
  n := 0;
  while (n < 500) and not TaskDone(1) do begin Sleep(20); Inc(n); end;
  SelectResult(1);
  Check('sort:time lists the longer visit first',
    Assigned(ItemStr) and (ResultCount() = 2) and (StrPas(ItemStr(0)) = '8.8.8.8'));
  StartTask(1, 13 {TASK_UNIQUE_VISITS}, 0, 0, Keeper, 0, '', False, False, False, False, False);
  n := 0;
  while (n < 500) and not TaskDone(1) do begin Sleep(20); Inc(n); end;
  SelectResult(1);
  Check('the unique list has one row per address', ResultCount() = 2);

  { the visits survive a save and a load }
  StartSave(PChar(DbPath)); WaitSave;
  StartLoad(PChar(DbPath)); WaitLoad;
  Check('the visits come back from the database',
    (not LoadFailed()) and (VisitCount(Keeper) = 2));

  { a Polish name reaches the server one byte per character. Those bytes used to be thrown
    away letter by letter, so the same nick with and without its accents looked different. }
  Similar := TItemCount(GetProcedureAddress(Lib, 'Get_Result_Item_Similarity'));
  Polish := 'Ku' + Chr($A3) + 'a' + Chr($9C) + 'ek';   { Ku-L-a-S-ek on the Polish page }
  Plain := 'KuLaSek';
  LoginPlayer(PChar(Polish), '', 'HW-PL', '5.5.5.5', True);
  StartTask(1, 9 {TASK_ADVANCED_SEARCH}, 0 {levenshtein}, 50, -1, 50, PChar(Plain),
    True, False, False, False, False);
  n := 0;
  while (n < 500) and not TaskDone(1) do begin Sleep(20); Inc(n); end;
  SelectResult(1);
  Ok := False;
  for n := 0 to ResultCount() - 1 do
    if StrPas(ItemName(n)) = Polish then Ok := Similar(n) = 100;
  Check('a name with Polish letters matches the same name without them', Ok);

  { 50 near matches before the exact one do not keep it out of the 50 best }
  for n := 1 to 50 do
    LoginPlayer(PChar('Prototypx'), '', PChar('HW-PROTO-' + IntToStr(n)), PChar('7.1.1.' + IntToStr(n)), True);
  LoginPlayer(PChar('Prototype'), '', 'HW-PROTO-0', '7.1.2.1', True);
  StartTask(1, 9 {TASK_ADVANCED_SEARCH}, 0 {levenshtein}, 80, -1, 50, PChar('Prototype'),
    False, False, False, False, False);
  n := 0;
  while (n < 500) and not TaskDone(1) do begin Sleep(20); Inc(n); end;
  SelectResult(1);
  Check('the exact name is first among the 50 best, also behind 50 near ones',
    (ResultCount() = 50) and (StrPas(ItemName(0)) = 'Prototype') and (Similar(0) = 100));

  { "the first one it used" is the oldest entry, not every entry ever written }
  LoginPlayer(PChar('Older'), '', 'HW-OLD', '6.6.6.1', True);
  LoginPlayer(PChar('Newer'), '', 'HW-OLD', '6.6.6.2', True);
  Older := ByHwid(PChar('HW-OLD'));
  Check('the two names share one account', Older >= 0);
  StartTask(1, 4 {TASK_PRIVACYID}, 0 {KIND_NAME}, 0, Older, 100, '',
    False, False, False, False, False);
  n := 0;
  while (n < 500) and not TaskDone(1) do begin Sleep(20); Inc(n); end;
  SelectResult(1);
  Check('the whole history has both names', ResultCount() = 2);
  StartTask(1, 3 {TASK_PRIVACY}, 0 {KIND_NAME}, 0, Older, 100, '',
    False, False, False, False, False);
  n := 0;
  while (n < 500) and not TaskDone(1) do begin Sleep(20); Inc(n); end;
  SelectResult(1);
  Check('both names were used today, so both are still current', ResultCount() = 2);
  StartTask(1, 6 {TASK_CHECKD}, 0 {KIND_NAME}, 0, -1, 0, PChar('Older'),
    False, False, True {first only}, False, False);
  n := 0;
  while (n < 500) and not TaskDone(1) do begin Sleep(20); Inc(n); end;
  SelectResult(1);
  Rows := ResultCount();
  StartTask(1, 6 {TASK_CHECKD}, 0 {KIND_NAME}, 0, -1, 0, PChar('Newer'),
    False, False, True {first only}, False, False);
  n := 0;
  while (n < 500) and not TaskDone(1) do begin Sleep(20); Inc(n); end;
  SelectResult(1);
  Check('only the oldest name counts as the first one',
    (Rows = 1) and (ResultCount() = 0));
  StartTask(1, 6 {TASK_CHECKD}, 0 {KIND_NAME}, 0, -1, 0, PChar('Newer'),
    False, False, False, True {last only}, False);
  n := 0;
  while (n < 500) and not TaskDone(1) do begin Sleep(20); Inc(n); end;
  SelectResult(1);
  Check('the name it played with last is the one it uses now', ResultCount() = 1);

  { two accounts are tied together when they were played from the same computer or the same
    address. The game thread asks this on every join, so it goes through the indexes. }
  MultiLinks := TMultiLinks(GetProcedureAddress(Lib, 'Get_Multi_Links'));
  ItemIndex := TItemCount(GetProcedureAddress(Lib, 'Get_Result_Item_Index'));
  Check('multi account export found', Assigned(MultiLinks) and Assigned(ItemIndex));
  One := LoginPlayer('Twin-A', 'S-TWIN-A', 'HW-TA', '7.7.1.1', True);
  Two := LoginPlayer('Twin-B', 'S-TWIN-B', 'HW-TB', '7.7.2.2', True);
  Alone := LoginPlayer('Hermit', 'S-ALONE', 'HW-ALONE', '7.7.9.9', True);
  Check('three accounts of their own', (One <> Two) and (Two <> Alone));
  Check('an account nobody shares anything with says nothing',
    StrPas(MultiLinks(Alone, 4)) = '');
  { the first one now plays from the computer of the second }
  LoginPlayer('Twin-A', 'S-TWIN-A', 'HW-TB', '7.7.1.1', True);
  S := StrPas(MultiLinks(One, 4));
  S := StrPas(MultiLinks(One, 4));
  Check('a shared computer ties the two accounts together',
    (Pos('1|', S) = 1) and (Pos(IntToStr(Two) + ':1:', S) > 0) and (Pos(':0:Twin-B', S) > 0));
  Check('and it is the same seen from the other side',
    Pos(IntToStr(One) + ':1:', StrPas(MultiLinks(Two, 4))) > 0);
  Check('a shared computer alone is enough to tell an admin about',
    (60 >= SettingInt(PChar('multiaccountreportscore'))) and
    (SettingInt(PChar('multiaccountminsignals')) <= 1));
  Check('a shared address alone is not', 25 < SettingInt(PChar('multiaccountreportscore')));
  { and the third one turns up on the address of the second }
  LoginPlayer('Hermit', 'S-ALONE', 'HW-ALONE', '7.7.2.2', True);
  S := StrPas(MultiLinks(Alone, 4));
  Check('a shared address ties them too', Pos(IntToStr(Two) + ':2:', S) > 0);
  { the second one now shares a computer with the first and an address with the third }
  S := StrPas(MultiLinks(Two, 4));
  Check('one account can be tied to two others for two different reasons',
    (Pos('2|', S) = 1) and (Pos(IntToStr(One) + ':1:', S) > 0) and
    (Pos(IntToStr(Alone) + ':2:', S) > 0));

  { an admin says what a pair is, and it is remembered }
  SetVerdict := TSetVerdict(GetProcedureAddress(Lib, 'Set_Multi_Verdict'));
  GetVerdict := TGetVerdict(GetProcedureAddress(Lib, 'Get_Multi_Verdict'));
  MultiStats := TReport(GetProcedureAddress(Lib, 'Get_Multi_Stats'));
  Check('verdict exports found',
    Assigned(SetVerdict) and Assigned(GetVerdict) and Assigned(MultiStats));
  Check('nobody has judged the pair yet', StrPas(GetVerdict(One, Two)) = '');
  Check('an admin can say it is one family', SetVerdict(One, Two, 2, PChar('Dominik')));
  Check('and it is written down the same way round',
    (Pos('2|Dominik|', StrPas(GetVerdict(Two, One))) = 1) and
    (Pos('2|Dominik|', StrPas(GetVerdict(One, Two))) = 1));
  Check('the links carry what was decided',
    Pos(':2:Twin-B', StrPas(MultiLinks(One, 4))) > 0);
  Check('the summary counts it', Pos('1 one family', StrPas(MultiStats())) > 0);
  Check('an account that is not there cannot be judged',
    not SetVerdict(One, 999999, 1, PChar('Dominik')));
  Check('and a pair cannot be judged against itself', not SetVerdict(One, One, 1, PChar('x')));
  { no new decision about an emptied account (its number goes to the next new player) }
  i := LoginPlayer('Emptied Now', '', 'HW-EMPTY-27', '27.2.7.27', True);
  Rollback(i, 'Emptied Now', 'HW-EMPTY-27', '27.2.7.27', 1 or 4 or 8);
  Check('a new decision about an emptied account is refused', not SetVerdict(One, i, 1, PChar('Dominik')));

  StartTask(1, 15 {TASK_MULTI}, 0, 0, -1, 0, '', False, False, False, False, False);
  n := 0;
  while (n < 500) and not TaskDone(1) do begin Sleep(20); Inc(n); end;
  SelectResult(1);
  Rows := 0;
  for n := 0 to ResultCount() - 1 do
    if (ItemIndex(n) = One) or (ItemIndex(n) = Two) or (ItemIndex(n) = Alone) then Inc(Rows);
  Check('the list holds every account that is tied to another', Rows = 3);

  MultiIni := ExpandFileName('afmulti.ini');
  L := TStringList.Create;
  try
    L.Add('[MultiAccounts]');
    L.Add('MultiAccountByAddress = 0');
    L.SaveToFile(MultiIni);
  finally
    L.Free;
  end;
  LoadIni(PChar(MultiIni));
  { the decision survives a save and a load }
  StartSave(PChar(DbPath)); WaitSave;
  StartLoad(PChar(DbPath)); WaitLoad;
  Check('what the admin decided comes back from the database',
    (not LoadFailed()) and (Pos('2|Dominik|', StrPas(GetVerdict(One, Two))) = 1));
  Check('and it can be taken back', SetVerdict(One, Two, 0, PChar('Dominik')) and
    (StrPas(GetVerdict(One, Two)) = ''));

  Check('a shared address can be turned off',
    (SettingInt(PChar('multiaccountbyaddress')) = 0) and (StrPas(MultiLinks(Alone, 4)) = '') and
    (Pos(IntToStr(Two) + ':1:', StrPas(MultiLinks(One, 4))) > 0));
  if FileExists(MultiIni) then DeleteFile(MultiIni);
  LoadIni(PChar('does-not-exist.ini'));

  { what Steam says about an account. Nothing may leave the machine without an API key, and
    with one the question goes through curl - here a name that does not exist, so the worker
    runs the whole way through and fails without touching the network. }
  SteamNote := TPathProc(GetProcedureAddress(Lib, 'Steam_Note'));
  SteamTick := TVoidProc(GetProcedureAddress(Lib, 'Steam_Tick'));
  SteamInfo := TNameOf(GetProcedureAddress(Lib, 'Get_Steam_Info'));
  SteamStatus := TReport(GetProcedureAddress(Lib, 'Get_Steam_Status'));
  Check('steam exports found', Assigned(SteamNote) and Assigned(SteamTick) and
    Assigned(SteamInfo) and Assigned(SteamStatus));
  Check('without an api key the steam part is off',
    (SettingInt(PChar('steamenabled')) = 0) and (Pos('off', StrPas(SteamStatus())) = 1));
  Before := ThreadCount;
  SteamNote(PChar('S1885850061'));
  SteamTick();
  Sleep(200);
  Check('without a key nothing is asked and no thread starts',
    (ThreadCount <= Before) and (Pos('off', StrPas(SteamStatus())) = 1));
  Check('an account nobody asked about yet has no steam line',
    StrPas(SteamInfo(Keeper)) = '');
  Check('an index outside the list is safe',
    (StrPas(SteamInfo(-1)) = '') and (StrPas(SteamInfo(999999)) = ''));

  SteamIni := ExpandFileName('afsteam.ini');
  L := TStringList.Create;
  try
    L.Add('[Steam]');
    L.Add('SteamApiKey = 0000000000000000000000000000TEST');
    L.Add('SteamBatchSize = 5');
    L.Add('SteamCurlPath = C:/Programs and tools/a folder with a long name/another one/aftest-no-such-curl-anywhere.exe');
    L.Add('SteamTimeoutSeconds = 2');
    L.SaveToFile(SteamIni);
  finally
    L.Free;
  end;
  Check('the steam settings are read',
    LoadIni(PChar(SteamIni)) and (SettingInt(PChar('steamenabled')) = 1) and
    (SettingInt(PChar('steamrefreshdays')) = 7));
  SteamNote(PChar('S1885850061'));
  SteamNote(PChar('S1885850061'));
  SteamNote(PChar('S0'));
  SteamNote(PChar(''));
  Check('the same account is queued once and rubbish is dropped',
    Pos('waiting 1', StrPas(SteamStatus())) > 0);
  SteamTick();
  n := 0;
  while (n < 250) and (Pos('failed 1', StrPas(SteamStatus())) = 0) do begin Sleep(20); Inc(n); end;
  Check('a batch that got no answer waits for another turn', (Pos('waiting 1', StrPas(SteamStatus())) > 0) and
    (Pos('the next question in ', StrPas(SteamStatus())) > 0));
  Check('a curl that is not there costs nothing but the answer',
    (Pos('asked 1', StrPas(SteamStatus())) > 0) and
    (Pos('answered 0', StrPas(SteamStatus())) > 0) and
    (StrPas(SteamInfo(Keeper)) = ''));
  Sleep(300);
  StartSave(PChar(DbPath)); WaitSave;
  StartLoad(PChar(DbPath)); WaitLoad;
  Check('the file keeps its shape with the steam section',
    (not LoadFailed()) and (VisitCount(Keeper) = 2) and (StrPas(SteamInfo(Keeper)) = ''));
  if FileExists(SteamIni) then DeleteFile(SteamIni);

  { The journal: what happens between two full writes is not lost when the server is killed.
    The library is unloaded and loaded again here, which is as close to a kill as a test gets. }
  JournalFlush := TVoidProc(GetProcedureAddress(Lib, 'Journal_Flush'));
  JournalStatus := TReport(GetProcedureAddress(Lib, 'Get_Journal_Status'));
  BackupList := TReport(GetProcedureAddress(Lib, 'Get_Backup_List'));
  RestoreBackup := TRestore(GetProcedureAddress(Lib, 'Restore_Backup'));
  Check('journal exports found', Assigned(JournalFlush) and Assigned(JournalStatus) and
    Assigned(BackupList) and Assigned(RestoreBackup));
  JrnIni := ExpandFileName('afjrn.ini');
  L := TStringList.Create;
  try
    L.Add('[Storage]');
    L.Add('JournalSeconds = 5');
    L.Add('BackupHours = 0');
    L.SaveToFile(JrnIni);
  finally L.Free; end;
  LoadIni(PChar(JrnIni));
  StartSave(PChar(DbPath)); WaitSave;
  JrnPath := ChangeFileExt(DbPath, '') + '.jrn';
  Check('a full write starts a journal of its own', FileExists(JrnPath));
  { a player joins after the full write - exactly what a kill would throw away }
  Keeper := LoginPlayer('AfterSave', 'S-AFTER', 'HW-AFTER', '4.4.4.4', True);
  JournalFlush();
  n := 0;
  while (n < 250) and (Pos('1 writes', StrPas(JournalStatus())) = 0) do begin Sleep(20); Inc(n); end;
  Check('the change is in the journal', Pos('1 writes', StrPas(JournalStatus())) > 0);
  Empty := ProfileCount();
  StartLoad(PChar(DbPath)); WaitLoad;
  Check('after a kill the database comes back with that change',
    (not LoadFailed()) and (ProfileCount() = Empty) and
    (StrPas(ProfileName(Keeper)) = 'AfterSave'));
  Check('and the library says how many records it replayed',
    Pos('replayed', StrPas(JournalStatus())) > 0);
  { a journal that belongs to another file must not be read onto this one }
  StartSave(PChar(DbPath)); WaitSave;
  LoginPlayer('OnlyInJournal', 'S-ONLY', 'HW-ONLY', '4.4.4.5', True);
  JournalFlush();
  Sleep(1000);
  StartSave(PChar(DbPath)); WaitSave;        { the journal starts again, empty }
  StartLoad(PChar(DbPath)); WaitLoad;
  Check('a fresh journal after a full write replays nothing',
    (not LoadFailed()) and (ByHwid(PChar('HW-ONLY')) >= 0));
  { the script stops: the journal takes what changed since the full write, nothing else is
    written, and the next start has it all the same }
  JournalFinal := TFlag(GetProcedureAddress(Lib, 'Journal_Final'));
  Check('Journal_Final is exported', Assigned(JournalFinal));
  Empty := FileLen(DbPath);
  LoginPlayer('AtTheEnd', 'S-END', 'HW-END', '4.4.4.6', True);
  Check('at the end the journal takes everything', JournalFinal());
  Sleep(1000);
  Check('and the database file is not written again', FileLen(DbPath) = Empty);
  StartLoad(PChar(DbPath)); WaitLoad;
  Check('the next start has the last change from the journal',
    (not LoadFailed()) and (ByHwid(PChar('HW-END')) >= 0));
  { The script stops again before the next full write (a restart of an empty server, a
    /recompile): what the journal gave is still there at the start after that. The journal used
    to start again empty after the load, and the file did not have it yet. }
  Check('a journal put on top of the file asks for the file to be written at once', SaveAfterLoad());
  JournalFinal();
  Sleep(300);
  StartLoad(PChar(DbPath)); WaitLoad;
  Check('a second stop before the next full write keeps what the journal gave',
    (not LoadFailed()) and (ByHwid(PChar('HW-END')) >= 0));
  { A new database: the journal belongs to a file on disk, so the load asks for the file to be
    written at once (the script does so) - a server killed before its first full write keeps the
    players of its first minutes. The empty database gets no copy in the backup folder. }
  NewDb := ExpandFileName('aftest-new.dat');
  NewJrn := ChangeFileExt(NewDb, '') + '.jrn';
  if FileExists(NewDb) then DeleteFile(NewDb);
  if FileExists(NewDb + '.bak') then DeleteFile(NewDb + '.bak');
  if FileExists(NewJrn) then DeleteFile(NewJrn);
  StartLoad(PChar(NewDb)); WaitLoad;
  Check('a new database asks to be written at once', (not LoadFailed()) and (ProfileCount() = 0) and SaveAfterLoad());
  i := CountBackups(NewDb);
  StartSave(PChar(NewDb)); WaitSave;
  Check('... and is on disk with its journal from the start', (not SaveFailed()) and FileExists(NewDb) and
    FileExists(NewJrn));
  Check('an empty database gets no copy in the backup folder', CountBackups(NewDb) = i);
  LoginPlayer('FirstOne', 'S-FIRST', 'HW-FIRST', '4.4.4.7', True);
  JournalFlush();
  n := 0;
  while (n < 250) and (Pos('1 writes', StrPas(JournalStatus())) = 0) do begin Sleep(20); Inc(n); end;
  StartLoad(PChar(NewDb)); WaitLoad;
  Check('a server killed before the first full write keeps its first player, and writes it into the file',
    (not LoadFailed()) and (ByHwid(PChar('HW-FIRST')) >= 0) and SaveAfterLoad());
  StartSave(PChar(NewDb)); WaitSave;
  StartLoad(PChar(NewDb)); WaitLoad;
  Check('after that write the file has it and the journal starts again empty',
    (not LoadFailed()) and (ByHwid(PChar('HW-FIRST')) >= 0) and not SaveAfterLoad());
  if FileExists(NewDb) then DeleteFile(NewDb);
  if FileExists(NewDb + '.bak') then DeleteFile(NewDb + '.bak');
  if FileExists(NewJrn) then DeleteFile(NewJrn);
  { back to the database of the tests (the file and its journal, as the last start had them) }
  StartLoad(PChar(DbPath)); WaitLoad;
  Check('the database of the tests reads again', (not LoadFailed()) and (ByHwid(PChar('HW-END')) >= 0));
  if FileExists(JrnIni) then DeleteFile(JrnIni);
  LoadIni(PChar('does-not-exist.ini'));
  if FileExists(JrnPath) then DeleteFile(JrnPath);

  { The database is always part of the library. With Engine = local it is off and says so; with
    Engine = mirror or mysql and a database that cannot be reached, the start reads the file and
    the load note says why. }
  MysqlStatus := TReport(GetProcedureAddress(Lib, 'Get_Mysql_Status'));
  LoadNote := TReport(GetProcedureAddress(Lib, 'Get_Load_Note'));
  NoticeLine := TReport(GetProcedureAddress(Lib, 'Notice_Line'));
  Check('mysql exports found', Assigned(MysqlStatus) and Assigned(LoadNote) and Assigned(NoticeLine) and
    (GetProcedureAddress(Lib, 'Mysql_Load') = nil));
  Check('with Engine = local the database is off', Pos('off (Engine = local)', StrPas(MysqlStatus())) = 1);
  MysqlIni := ExpandFileName('afmysql.ini');
  L := TStringList.Create;
  try
    L.Add('[MySQL]');
    L.Add('Engine = mirror');
    L.Add('MysqlHost = 127.0.0.1');
    L.Add('MysqlPort = 1');
    L.SaveToFile(MysqlIni);
  finally L.Free; end;
  LoadIni(PChar(MysqlIni));
  Check('the three engines are read', SettingInt(PChar('engine')) = 1);
  StartSave(PChar(DbPath)); WaitSave;
  Empty := ProfileCount();
  StartLoad(PChar(DbPath)); WaitLoad;
  Check('a database that cannot be reached: the file is read, and the note says why',
    (not LoadFailed()) and (ProfileCount() = Empty) and (Pos('MySQL could not be read', StrPas(LoadNote())) = 1) and
    (Pos('the file is read', StrPas(LoadNote())) > 0));
  { Engine = mysql: the first start without the database, nothing beside the file yet }
  L := TStringList.Create;
  try
    L.Add('[MySQL]');
    L.Add('Engine = mysql');
    L.Add('MysqlHost = 127.0.0.1');
    L.Add('MysqlPort = 1');
    L.SaveToFile(MysqlIni);
  finally L.Free; end;
  LoadIni(PChar(MysqlIni));
  Check('Engine = mysql is read', SettingInt(PChar('engine')) = 2);
  StartLoad(PChar(DbPath)); WaitLoad;
  Check('Engine = mysql without the database: the file is read, and this run works from it',
    (not LoadFailed()) and (ProfileCount() = Empty) and (Pos('works from the file alone', StrPas(LoadNote())) > 0));
  if Pos('works from the file alone', StrPas(LoadNote())) = 0 then WriteLn('       ', StrPas(LoadNote()));
  if FileExists(MysqlIni) then DeleteFile(MysqlIni);
  LoadIni(PChar('does-not-exist.ini'));
  Check('and then the file is the source again', SettingInt(PChar('engine')) = 0);

  if FileExists(DbPath) then DeleteFile(DbPath);
  if FileExists(BakPath) then DeleteFile(BakPath);

  { ---- command names: search, status, help and the pages belong to ZitroStats as well, so
    AntiFake answers them only as af_search ... af_page, or the same without the underscore ---- }
  RunCmd := TRunCmd(GetProcedureAddress(Lib, 'Run_Command'));
  SlotBusy := TSlotFlag(GetProcedureAddress(Lib, 'Command_Busy'));
  Check('command exports found', Assigned(RunCmd) and Assigned(SlotBusy));
  Ok := True;
  for i := 0 to High(CmdPlain) do
    if RunCmd(1, PChar(CmdPlain[i]), PChar(''), True, PChar('test')) <> 0 then
      Ok := False;
  Check('search, status, help, next, prev and page are left to ZitroStats', Ok);
  Ok := True;
  for i := 0 to High(Named) do
  begin
    n := RunCmd(2 + i, PChar(Named[i]), PChar('ab'), True, PChar('test'));
    if n = 0 then
    begin
      WriteLn('       not an AntiFake command: ', Named[i]);
      Ok := False;
    end;
  end;
  Check('af_search, afsearch ... af_page, afpage are AntiFake commands', Ok);
  for i := 0 to High(Named) do
  begin
    n := 0;
    while (n < 500) and SlotBusy(2 + i) do begin Sleep(10); Inc(n); end;
  end;

  { ---- which account a command means: the closest name, a server slot, a row of the last list ---- }
  OutCount := TSlotCount(GetProcedureAddress(Lib, 'Out_Count'));
  OutLine := TSlotLine(GetProcedureAddress(Lib, 'Out_Line'));
  SetOnline := TSetOnline(GetProcedureAddress(Lib, 'Set_Online'));
  RenderRes := TSelect(GetProcedureAddress(Lib, 'Render_Result'));
  StartedTask := TSlotFlag(GetProcedureAddress(Lib, 'Command_Started_Task'));
  Check('answer exports found', Assigned(OutCount) and Assigned(OutLine) and Assigned(SetOnline) and
    Assigned(RenderRes));
  HkIdx := ProfileCount();
  LoginPlayer('hardkorowy koksu', '', 'HW-HK', '31.1.1.1', True);
  UpIdx := ProfileCount();
  LoginPlayer('up', '', 'HW-UP', '32.2.2.2', True);
  AIdx := ProfileCount();
  LoginPlayer('a', '', 'HW-A', '33.3.3.3', True);
  ZzTwo := ProfileCount();
  LoginPlayer('zz two', '', 'HW-ZZ2', '34.4.4.4', True);
  ZzOne := ProfileCount();
  LoginPlayer('zz one', '', 'HW-ZZ1', '35.5.5.5', True);
  Check('five more accounts', ProfileCount() = ZzOne + 1);
  Said := Ask(5, 'multi', 'u', True);
  Check('"u" means "up", not the longer "hardkorowy koksu"', Pos('Account #' + IntToStr(UpIdx) + ' ', Said) > 0);
  Said := Ask(5, 'multi', 'a', True);
  Check('a nick of one letter is found by that letter', Pos('Account #' + IntToStr(AIdx) + ' ', Said) > 0);
  Said := Ask(5, 'multi', 'koks', True);
  Check('the beginning of a word in a name is found', Pos('Account #' + IntToStr(HkIdx) + ' ', Said) > 0);
  SetOnline(7, ZzTwo, PChar('zz two'), PChar('34.4.4.4'), PChar('HW-ZZ2'), False);
  Said := Ask(5, 'multi', 'zz', True);
  Check('between two names as close, the player on the server wins', Pos('Account #' + IntToStr(ZzTwo) + ' ', Said) > 0);
  Said := Ask(5, 'multiid', '7', True);
  Check('<command>id <slot> asks about the player on that slot', Pos('Account #' + IntToStr(ZzTwo) + ' ', Said) > 0);
  Said := Ask(5, 'multiid', '30', True);
  Check('an empty slot is said to be empty', Pos('Nobody plays on slot 30', Said) > 0);
  Said := AskList(6, 'af_search', 'u');
  Check('the search puts the closest name on top',
    (Pos('| up ', Said) > 0) and (Pos('| up ', Said) < Pos('| hardkorowy koksu', Said)));
  Said := Ask(6, 'multip', '1', True);
  Check('<command>p <row> asks about the account in that row', Pos('Account #' + IntToStr(UpIdx) + ' ', Said) > 0);
  Said := Ask(6, 'multip', '999', True);
  Check('a row the list does not have is refused', Pos('not 999', Said) > 0);
  { <command>i <position>: the ranking of ZitroStats, asked only while its library is loaded }
  Said := Ask(6, 'visitsi', '1', True);
  Check('<command>i without ZitroStats on the server says so', Pos('ZitroStats does not run', Said) > 0);
  Said := Ask(6, 'statusai', 'x', True);
  Check('<command>i without a position shows its usage', Pos('position in the ZitroStats ranking', Said) > 0);
  if FileExists(GetEnvironmentVariable('AFTEST_ZITRO')) then
  begin
    ZLib := LoadLibrary(GetEnvironmentVariable('AFTEST_ZITRO'));
    Said := Ask(6, 'multii', '1', True);
    Check('with ZitroStats loaded its ranking is asked (empty here)', Pos('Nobody is at position 1 ', Said) > 0);
    if ZLib <> NilHandle then UnloadLibrary(ZLib);
  end;

  { the visits of the whole server, and one row per visitor (the reads above numbered the
    accounts again, so the visitor is found by its computer) }
  Keeper := ByHwid(PChar('HW-VIS'));
  VisitNote(UpIdx, PChar('up'), PChar('HW-UP'), PChar('32.2.2.2'), 90);
  VisitNote(AIdx, PChar('a'), PChar('HW-A'), PChar('33.3.3.3'), 30);
  Said := AskList(8, 'lastvisits', '');
  Check('/lastvisits lists the visits of every account',
    (Pos('#' + IntToStr(UpIdx) + ' ', Said) > 0) and (Pos('#' + IntToStr(AIdx) + ' ', Said) > 0) and
    (Occurs('#' + IntToStr(Keeper) + ' ', Said) = 2));
  Said := AskList(9, 'lastvisitors', '');
  Check('/lastvisitors has one row per account', (Pos('Last visit', Said) > 0) and
    (Occurs('#' + IntToStr(Keeper) + ' ', Said) = 1) and (Occurs('#' + IntToStr(UpIdx) + ' ', Said) = 1));
  { how a time is said, and what the line above a list promises }
  Yesterday := FormatDateTime('yyyy-mm-dd', Date - 1);
  Said := Ask(10, 'visitstats', '7', True);
  Check('a number alone is no time, and the answer says how one is said', (Pos('No such time: 7.', Said) > 0) and
    (Pos('range = 7d, 30d, all, today, yesterday, a day (', Said) > 0) and (Pos('7d means the last 7 days.', Said) > 0) and
    not StartedTask(10));
  Check('nor are half a range, a day that does not exist and two days back to front',
    (Pos('No such time: 2026-02-31.', Ask(10, 'visits', 'up 2026-02-31', True)) > 0) and
    (Pos('No such time: 2026-09-01...', Ask(10, 'lastvisits', '2026-09-01..', True)) > 0) and
    (Pos('No such time: today..yesterday.', Ask(10, 'lastvisitors', 'today..yesterday', True)) > 0) and
    (Pos('No such time: 0d.', Ask(10, 'visitsof', 'PL 0d', True)) > 0));
  Check('/visitstats says the time it covers', Pos('by country (since ' + FormatDateTime('yyyy-mm-dd', Now - 7) + ' ',
    AskList(10, 'visitstats', '7d')) > 0);
  Said := Ask(10, 'visits', '123456', True);
  Check('a number that nobody is called like is not found, and may have been meant as days',
    (Pos('No account found for: 123456', Said) > 0) and (Pos('123456d means the last 123456 days.', Said) > 0));
  VisitNote(UpIdx, PChar('up'), PChar('HW-UP'), PChar('32.2.2.3'), 86400);
  Said := AskList(9, 'lastvisitors', 'yesterday');
  Check('/lastvisitors yesterday is one day', (Pos('newest first (' + Yesterday + '; at most ', Said) > 0) and
    (Pos('#' + IntToStr(UpIdx) + ' ', Said) > 0) and (Pos('#' + IntToStr(AIdx) + ' ', Said) = 0));
  Said := AskList(9, 'lastvisitors', Yesterday);
  Check('and so is a day by its date', (Pos('#' + IntToStr(UpIdx) + ' ', Said) > 0) and (Pos('#' + IntToStr(AIdx) + ' ', Said) = 0));
  Check('today is another one', Pos('#' + IntToStr(AIdx) + ' ', AskList(9, 'lastvisitors', 'today')) > 0);
  Check('a player named like that is asked for in quotes', Pos('No account found for: "today"', Ask(10, 'visits', '"today"', True)) > 0);
  Said := AskList(9, 'lastvisitors', 'sort:first');
  Check('sorted by the first visit, that is the date shown', (Pos('sorted by first (all the time kept', Said) > 0) and
    (Pos('First visit', Said) > 0) and (Pos('| ' + Yesterday, LineWith(Said, '#' + IntToStr(UpIdx) + ' ')) > 0));
  Check('else the last one', Pos('| ' + Yesterday, LineWith(AskList(9, 'lastvisitors', ''), '#' + IntToStr(UpIdx) + ' ')) = 0);
  Check('/lastvisits in another order is still about the newest ones',
    Pos('The newest visits of the server (all the time kept; at most 500), sorted by time...', AskList(8, 'lastvisits', 'sort:time')) > 0);
  Check('the visits of one account name it', Pos('Visits of #' + IntToStr(UpIdx) + ' up by address, newest first (all the time kept)...',
    AskList(8, 'uniquevisits', 'up')) > 0);
  Said := Ask(11, 'visits', 'up sort:name', True);
  Check('a word that is no sort is told, with those that are',
    (Pos('Not a sort: name. Use sort: with id, count, time, latest, first.', Said) > 0) and not StartedTask(11));
  Said := Ask(10, 'lastvisits', '', False);
  Check('a player without the reach does not get the list of the server', Pos('for admins', Said) > 0);
  Said := Ask(11, 'visits', 'up', False);
  Check('a player who may ask only about themselves is told so, not shown their own visits',
    Pos('only about yourself', Said) > 0);
  Said := Ask(12, 'visitsid', '7', False);
  Check('the slot form is refused the same way', Pos('only about yourself', Said) > 0);

  { ---- older versions kept the database in the server folder: the first start moves it, its
    journal and its copies into the folder the settings name, and leaves it alone after that ---- }
  if FileExists('mvdir\backup\antifake-20000101-000000.dat') then DeleteFile('mvdir\backup\antifake-20000101-000000.dat');
  if FileExists('mvdir\mv.dat') then DeleteFile('mvdir\mv.dat');
  if FileExists('mvdir\mv.jrn') then DeleteFile('mvdir\mv.jrn');
  StartSave(PChar('mv.dat')); WaitSave;
  ForceDirectories('antifake-backups');
  L := TStringList.Create;
  try
    L.Add('a copy');
    L.SaveToFile('antifake-backups\antifake-20000101-000000.dat');
  finally L.Free; end;
  Rows := ProfileCount();
  Check('the old database and its journal are in the server folder', FileExists('mv.dat') and FileExists('mv.jrn'));
  StartLoad(PChar('mvdir\mv.dat')); WaitLoad;
  Check('the database moves into the folder the settings name',
    FileExists('mvdir\mv.dat') and not FileExists('mv.dat'));
  Check('its journal goes with it', FileExists('mvdir\mv.jrn') and not FileExists('mv.jrn'));
  Check('the copies go to the backup folder beside it',
    FileExists('mvdir\backup\antifake-20000101-000000.dat') and
    not FileExists('antifake-backups\antifake-20000101-000000.dat'));
  Check('it reads back whole, and the load says it was moved',
    (not LoadFailed()) and (ProfileCount() = Rows) and (Pos('moved', StrPas(LoadNote())) > 0));
  StartSave(PChar('mv.dat')); WaitSave;
  StartLoad(PChar('mvdir\mv.dat')); WaitLoad;
  Check('a database that is already there is not replaced by an old one',
    FileExists('mv.dat') and (Pos('not used', StrPas(LoadNote())) > 0));
  if FileExists('mv.dat') then DeleteFile('mv.dat');
  if FileExists('mv.jrn') then DeleteFile('mv.jrn');

  { ---- the audit of 2026-09-23: what it fixed stays fixed ---- }
  AuditIni := ExpandFileName('afaudit.ini');
  LoginResult := TVisitCount(GetProcedureAddress(Lib, 'Get_Login_Result'));
  ProfileHwid := TNameOf(GetProcedureAddress(Lib, 'Get_Profile_Active_HWID'));
  PlayedOf := TNameOf(GetProcedureAddress(Lib, 'Get_Profile_Time_Played'));
  AddTime := TAddTime(GetProcedureAddress(Lib, 'Add_Profile_Time'));
  MultiNoticeFn := TMultiNotice(GetProcedureAddress(Lib, 'Multi_Notice'));
  Check('the exports of the audit tests are found', Assigned(LoginResult) and Assigned(ProfileHwid) and
    Assigned(PlayedOf) and Assigned(AddTime) and Assigned(MultiNoticeFn));

  { settings: the README writes a comment behind a value, an editor may put the UTF-8 mark in
    front of the first line (the reading of the file takes it away), and text that is no number
    used to become the default minus one }
  UseIni([#$EF#$BB#$BF + 'LinesPerTick = 9',
    'SyncSeconds = 7          ; mysql: seconds between two exchanges',
    'Engine = mirror          ; local | mirror | mysql',
    'SteamApiKey =            ; empty = nothing is asked of Steam at all',
    'MaxLookups = lots',
    'SaveIntervalMinutes =',
    'MultiAccountMinSignals = 6',
    'SharedSearch = on']);
  Check('a comment behind a value is not part of it',
    (SettingInt(PChar('syncseconds')) = 7) and (SettingInt(PChar('engine')) = 1) and
    (SettingInt(PChar('steamenabled')) = 0));
  Check('text that is no number, or nothing, keeps the built-in value',
    (SettingInt(PChar('maxlookups')) = 4) and (SettingInt(PChar('saveintervalminutes')) = 15));
  Check('and it is counted with the values out of range',
    Pos('(1 out of range, 0 unknown)', StrPas(SettingStr(PChar('message')))) > 0);
  Check('the first key of a file with the UTF-8 mark is read', SettingInt(PChar('linespertick')) = 9);
  Check('more signals than a pair can have means all four', SettingInt(PChar('multiaccountminsignals')) = 4);
  Check('on and off work for the switches of the shared search too', SettingInt(PChar('sharedsearch')) = 1);
  { a Steam key in double quotes, like a password, and one with signs no key has }
  UseIni(['SteamApiKey = "0000000000000000000000000000TEST"']);
  Check('a Steam key in double quotes is read without them', (SettingInt(PChar('steamenabled')) = 1) and
    (Pos('(0 out of range', StrPas(SettingStr(PChar('message')))) > 0));
  UseIni(['SteamApiKey = 0000TEST&steamids=1']);
  Check('a Steam key with signs no key has is counted and left out, and never shown',
    (SettingInt(PChar('steamenabled')) = 0) and
    (Pos('(1 out of range', StrPas(SettingStr(PChar('message')))) > 0) and
    (Pos('TEST', StrPas(SettingStr(PChar('message')))) = 0));
  LoadIni(PChar('does-not-exist.ini'));

  { the help: every line fits the width, the pages are said once and with the prefix of the one
    who asks, and it ends with the version and its author }
  Said := Ask(20, 'antifake', '', False);
  Lines := TStringList.Create;
  try
    Lines.Text := Said;
    Ok := Lines.Count > 10;
    for n := 0 to Lines.Count - 1 do
      if Length(Lines[n]) > 100 then
      begin
        WriteLn('       too wide: ', Lines[n]);
        Ok := False;
      end;
    Check('every line of the help of a player fits 100 letters', Ok);
    Check('the help ends with the version and its author',
      (Lines.Count > 0) and (Pos('AntiFake Extended 2.6.0 by TryHackX', Lines[Lines.Count - 1]) > 0));
  finally Lines.Free; end;
  Check('a player is shown the pages once, with !',
    (Occurs('!af_next', Said) = 1) and (Pos('/af_next', Said) = 0));
  Check('a player is not shown the forms of naming somebody else they cannot use',
    Pos('instead of p:', Said) = 0);
  { one command explained (a player: the own forms only, nothing of the admins), the own days and
    time, the limits, the coverage of the visits, the Steam data, a pair }
  Said := Ask(21, 'af_help', 'visits', False);
  Check('2.3.0: !af_help visits explains it with its range', (Pos('!visits', Said) > 0) and (Pos('range = 7d', Said) > 0) and
    (Pos('Sure = how sure the place is', Said) > 0));
  Said := Ask(22, 'af_help', 'storage', False);
  Check('2.3.0: !af_help of an admin command tells nothing of it', Pos('No help for storage here', Said) > 0);
  Said := Ask(23, 'af_help', 'nosuchcmd', False);
  Check('2.3.0: !af_help of no command', Pos('No AntiFake command nosuchcmd', Said) > 0);
  Said := Ask(24, 'af_days', '30d', False);
  Check('2.3.0: !af_days answers about the own account', (Pos('30 days | began a visit on', Said) > 0) or
    (Pos('Your account is not ready yet.', Said) > 0));
  Said := Ask(25, 'af_balance', '', False);
  Check('2.3.0: !af_balance', (Pos('| playing ', Said) > 0) or (Pos('No time recorded yet', Said) > 0) or
    (Pos('Your account is not ready yet.', Said) > 0));
  Said := Ask(1, 'storage', 'retention', True);
  Check('2.3.0: /storage retention names every limit and the state', (Pos('VisitKeepDays', Said) > 0) and
    (Pos('GeoKeepDays', Said) > 0) and (Pos('State', Said) > 0));
  Said := Ask(1, 'storage', 'preview visits', True);
  Check('2.3.0: /storage preview visits changes nothing', Pos('| nothing changed', Said) > 0);
  Said := Ask(1, 'visitstats', 'coverage 30d', True);
  Check('2.3.0: /visitstats coverage', Pos('30 days |', Said) > 0);
  Said := Ask(26, 'visitstats', 'coverage', False);
  Check('2.3.0: /visitstats coverage is for admins', Pos('admins', Said) > 0);
  Said := Ask(1, 'steamstatus', 'freshness', True);
  Check('2.3.0: /steamstatus freshness', Pos('Steam data: kept', Said) > 0);
  Said := Ask(1, 'af_pair', '#0', True);
  Check('2.3.0: /af_pair needs two accounts', Pos('Usage: /af_pair', Said) > 0);
  Said := Ask(27, 'af_pair', '#0 #1', False);
  Check('2.3.0: /af_pair is for admins', Pos('for admins', Said) > 0);
  Said := Ask(21, 'antifake', '', True);
  Lines := TStringList.Create;
  try
    Lines.Text := Said;
    Ok := True;
    for n := 0 to Lines.Count - 1 do
      if Length(Lines[n]) > 100 then
      begin
        WriteLn('       too wide: ', Lines[n]);
        Ok := False;
      end;
    Check('every line of the help of an admin fits 100 letters', Ok);
  finally Lines.Free; end;
  Check('an admin is shown the pages once, with /',
    (Occurs('/af_next', Said) = 1) and (Pos('!af_next', Said) = 0));
  Check('/storage mirror is offered only with Engine = mirror', Pos('/storage mirror', Said) = 0);
  Check('/online is not offered a sort it does not take', Pos('/online [sort]', Said) = 0);

  { one answer is MaxQueuedLines long at most, and says where it was cut }
  UseIni(['MaxQueuedLines = 20']);
  Ask(22, 'antifake', '', True);
  Check('an answer is cut at MaxQueuedLines and says so',
    (OutCount(22) = 20) and (Pos('cut here', StrPas(OutLine(22, 19))) > 0));
  LoadIni(PChar('does-not-exist.ini'));

  { what Login_Player says about a join: 1 a new name, 2 a new Steam id, 4 a new computer,
    8 a new address, 16 a new account }
  i := LoginPlayer('Flag One', 'S-FLAG-1', 'HW-FLAG-1', '46.6.6.1', True);
  Check('a new account with everything says 1 + 2 + 4 + 8 + 16', LoginResult(4) = 31);
  LoginPlayer('Flag Two', 'S-FLAG-1', 'HW-FLAG-1', '46.6.6.1', False);
  Check('a new name says 1', LoginResult(4) = 1);
  LoginPlayer('Flag Two', 'S-FLAG-1', 'HW-FLAG-2', '46.6.6.2', False);
  Check('a new computer and a new address say 4 and 8', LoginResult(4) = 12);
  n := LoginPlayer('Flag Three', '', 'HW-FLAG-3', '46.6.6.3', True);
  LoginPlayer('Flag Three', 'S-FLAG-3', 'HW-FLAG-3', '46.6.6.3', False);
  Check('a Steam id on an account without one says 2', (LoginResult(4) = 2) and (LoginResult(1) = 0));

  { a value longer than an entry holds was stored cut and never matched again: one more name
    at every join }
  LongName := 'L' + StringOfChar('o', 70) + 'ng';
  i := LoginPlayer(PChar(LongName), '', 'HW-LONG', '44.4.4.4', True);
  LoginPlayer(PChar(LongName), '', 'HW-LONG', '44.4.4.4', True);
  LoginPlayer(PChar(LongName), '', 'HW-LONG', '44.4.4.4', True);
  StartTask(1, 4 {TASK_PRIVACYID}, 0 {KIND_NAME}, 0, i, 100, '', False, False, False, False, False);
  n := 0;
  while (n < 500) and not TaskDone(1) do begin Sleep(20); Inc(n); end;
  SelectResult(1);
  Check('a name longer than an entry holds stays one name', ResultCount() = 1);

  { a computer a correction takes back is not the one the account shows any more }
  i := LoginPlayer('Rollie', 'S-ROLL-1', 'HW-ROLL-1', '45.5.5.5', True);
  n := LoginPlayer('Rollie', 'S-ROLL-1', 'HW-ROLL-2', '45.5.5.5', False);
  Check('the Steam account finds its account on a new computer', (n = i) and ((LoginResult(4) and 4) <> 0));
  Rollback(i, 'Rollie', 'HW-ROLL-2', '45.5.5.5', 4);
  Check('the computer taken back is gone, and the account shows the one it has',
    (StrPas(ProfileHwid(i)) = 'HW-ROLL-1') and (ByHwid(PChar('HW-ROLL-2')) < 0));

  { after a correction the account moved to counts each value of the login once - a login
    without counting leaves the four active values to Count_Login_Rest, and only once }
  i := LoginPlayer('Cora', 'S-CORA-1', 'HW-CORA-1', '46.6.6.6', True);
  n := LoginPlayer('Cora', 'S-CORA-1', 'HW-CORA-1', '46.6.6.6', False);
  Check('Count_Login_Rest counts the four values the login left uncounted, once',
    Assigned(CountRest) and (n = i) and (CountRest(i) = 4) and (CountRest(i) = 0));
  n := LoginPlayer('Cora Two', 'S-CORA-1', 'HW-CORA-1', '46.6.6.6', False);
  Check('a new name counted by the login itself is not counted again', (n = i) and (CountRest(i) = 3));

  { the play time of a minute goes in }
  Played := StrToInt64Def(StrPas(PlayedOf(i)), -1);
  AddTime(i, 60, 5);
  Check('the play time of a minute is added', StrToInt64Def(StrPas(PlayedOf(i)), -1) = Played + 60);

  { one sample adds the seconds to the account and writes the visit }
  AddSample := TAddSample(GetProcedureAddress(Lib, 'Add_Time_Sample'));
  Played := StrToInt64Def(StrPas(PlayedOf(i)), -1);
  n := VisitCount(i);
  if Assigned(AddSample) then
    AddSample(i, PChar('Cora Two'), PChar('S-CORA-1'), PChar('HW-CORA-1'), PChar('46.6.6.7'), PChar('Cora Two'), 60, 0);
  Check('one sample adds the seconds to the account and a visit from a new address',
    Assigned(AddSample) and (StrToInt64Def(StrPas(PlayedOf(i)), -1) = Played + 60) and (VisitCount(i) = n + 1));

  { the notice about a join is made on a worker and comes through Notice_Line, for slot 0 }
  while StrPas(NoticeLine()) <> '' do ;
  MnA := LoginPlayer('Mn Alpha', 'S-MN-A', 'HW-MN-A', '71.1.1.1', True);
  MnB := LoginPlayer('Mn Beta', 'S-MN-B', 'HW-MN-B', '72.2.2.2', True);
  LoginPlayer('Mn Alpha', 'S-MN-A', 'HW-MN-B', '71.1.1.1', False);
  Check('the join is not held up: Multi_Notice answers at once and empty',
    StrPas(MultiNoticeFn(MnA, PChar('Mn Alpha'))) = '');
  Line := AdminNotice(5000);
  Check('the notice comes a moment later for every admin and the console',
    (Pos('Mn Alpha plays on account #' + IntToStr(MnA), Line) > 0) and
    (Pos('#' + IntToStr(MnB) + ' Mn Beta', Line) > 0));
  Line := AdminNotice(2000);
  Check('with the commands to look at it and to end it, by the number of the account',
    (Pos('multi #' + IntToStr(MnA) + ' to look at it', Line) > 0) and
    (Pos('multiset #' + IntToStr(MnA) + ' <id> same|family|ignore', Line) > 0));
  UseIni(['MultiAccountMinLinks = 2']);
  MultiNoticeFn(MnA, PChar('Mn Alpha'));
  Check('MultiAccountMinLinks is heard: one tied account says nothing when it takes two',
    AdminNotice(1500) = '');
  LoadIni(PChar('does-not-exist.ini'));

  { an address more accounts than MultiAccountMaxShared have played from is a public one }
  UseIni(['MultiAccountMaxShared = 2']);
  ShX := LoginPlayer('Share X', '', 'HW-SH-X', '61.62.63.64', True);
  ShY := LoginPlayer('Share Y', '', 'HW-SH-Y', '61.62.63.64', True);
  Check('two accounts on one address are tied', Pos('|' + IntToStr(ShY) + ':2:', StrPas(MultiLinks(ShX, 50))) > 0);
  LoginPlayer('Share Z', '', 'HW-SH-Z', '61.62.63.64', True);
  Check('three are more than 2: the address says nothing any more', StrPas(MultiLinks(ShX, 50)) = '');
  { the limit counts accounts, not addresses - more addresses of one network on one of two accounts
    still tie them }
  ShX := LoginPlayer('Share Net X', '', 'HW-SN-X', '62.63.64.1', True);
  ShY := LoginPlayer('Share Net Y', '', 'HW-SN-Y', '62.63.64.2', True);
  LoginPlayer('Share Net X', '', 'HW-SN-X', '62.63.64.3', True);
  LoginPlayer('Share Net X', '', 'HW-SN-X', '62.63.64.4', True);
  Check('two accounts of one network stay tied with three addresses on one of them',
    Pos('|' + IntToStr(ShY) + ':8:', StrPas(MultiLinks(ShX, 50))) > 0);
  LoginPlayer('Share Net Z', '', 'HW-SN-Z', '62.63.64.5', True);
  Check('a third account of the network is more than 2', StrPas(MultiLinks(ShX, 50)) = '');
  LoadIni(PChar('does-not-exist.ini'));

  { an address the cleanup took is not a shared network any more }
  NetA := LoginPlayer('Net A', '', 'HW-NET-A', '50.60.70.1', True);
  Sleep(30);
  LoginPlayer('Net A', '', 'HW-NET-A', '90.1.1.1', True);
  NetB := LoginPlayer('Net B', '', 'HW-NET-B', '50.60.70.2', True);
  Check('two accounts of one network are tied', Pos('|' + IntToStr(NetA) + ':8:', StrPas(MultiLinks(NetB, 50))) > 0);
  UseIni(['MaxAddresses = 1']);
  Maint(True);
  Check('the network of an address the cleanup took ties nothing any more',
    Pos('|' + IntToStr(NetA) + ':', StrPas(MultiLinks(NetB, 50))) = 0);
  LoadIni(PChar('does-not-exist.ini'));

  { while the database is being read a command is refused: its answer would come from half of it }
  StartSave(PChar(DbPath)); WaitSave;
  StartLoad(PChar(DbPath));
  n := RunCmd(23, PChar('multi'), PChar('1'), True, PChar('test'));
  Line := StrPas(OutLine(23, 0));
  if LoadBusy() then
    Check('a command is refused while the database is read', (n = 3) and (Pos('still being read', Line) > 0))
  else
    WriteLn('       (the database was read before the command came; the refusal was not seen)');
  WaitLoad;

  { ProfileDays: an account nobody played on for that long is emptied; its number stays and the
    next new player takes it }
  OldDb := ExpandFileName('afaudit-old.dat');
  if FileExists(OldDb) then DeleteFile(OldDb);
  UseIni(['ProfileDays = 1', 'JournalSeconds = 0']);
  StartLoad(PChar(OldDb)); WaitLoad;
  for i := 1 to 7 do
    LoginPlayer(PChar('Old ' + IntToStr(i)), PChar('S-OLD-' + IntToStr(i)), PChar('HW-OLD-' + IntToStr(i)),
      PChar('47.1.1.' + IntToStr(i)), True);
  StartSave(PChar(OldDb)); WaitSave;
  AgeFile(OldDb, 10);
  UseIni(['ProfileDays = 1', 'JournalSeconds = 0', 'Engine = mysq']);
  StartLoad(PChar(OldDb)); WaitLoad;
  Maint(True);
  Check('a run that does not know how this server should work empties nobody: ' + StrPas(MaintReport()),
    (ProfileCount() = 7) and (Pos('; 0 unused profiles dropped', StrPas(MaintReport())) > 0));
  UseIni(['ProfileDays = 1', 'JournalSeconds = 0']);
  Maint(True);
  Check('accounts nobody played on for ProfileDays are emptied: ' + StrPas(MaintReport()),
    (not LoadFailed()) and (Pos('and 7 unused profiles dropped', StrPas(MaintReport())) > 0) and
    (ProfileCount() = 7) and (BySteam(PChar('S-OLD-1')) < 0));
  i := LoginPlayer('After', '', 'HW-AFTER', '47.7.7.7', True);
  Check('their numbers stay, and the next new player takes the first of them', (i = 0) and (ProfileCount() = 7));
  StartTask(1, 8 {TASK_LIST}, 0, 0, -1, 0, '', False, False, False, False, False);
  n := 0;
  while (n < 500) and not TaskDone(1) do begin Sleep(20); Inc(n); end;
  SelectResult(1);
  Check('the list of accounts leaves the emptied ones out', ResultCount() = 1);
  LoadIni(PChar('does-not-exist.ini'));
  DeleteFile(OldDb);

  { ---- round 3 of 2026-09-23: /listprofiles in any order, !lastvisitors for the players, names
    that look like the forms, and how long a load takes ---- }
  ClearOnline := TSelect(GetProcedureAddress(Lib, 'Clear_Online'));
  ClearResult := TSelect(GetProcedureAddress(Lib, 'Clear_Task_Result'));
  Check('the exports of round 3 are found', Assigned(StartedTask) and Assigned(ClearOnline));
  ClearOnline(7);
  UseIni(['CommandCooldownSeconds = 0', 'HeavyCooldownSeconds = 0', 'MaxListsPerSecond = 60',
    'JournalSeconds = 0', 'PlayerProfiles = all']);
  R3Db := ExpandFileName('afround3.dat');
  if FileExists(R3Db) then DeleteFile(R3Db);
  StartLoad(PChar(R3Db)); WaitLoad;
  Check('round 3 starts on an empty database', (not LoadFailed()) and (ProfileCount() = 0));
  if Assigned(LoadMillis) then
    Check(Format('the library says how long the load took (%d ms)', [LoadMillis()]),
      (LoadMillis() >= 0) and (LoadMillis() < 60000))
  else
    Check('the library says how long the load took', False);
  { five accounts, each different in everything: the first one is emptied and taken again last,
    so its number is the lowest and its first visit the newest }
  RGhost := LoginPlayer('Ghost', '', 'HW-R3-G', '51.0.0.9', True);
  Sleep(40);
  RDelta := LoginPlayer('Delta', '', 'HW-R3-D', '51.0.0.1', True);
  Sleep(40);
  for n := 1 to 4 do RAlpha := LoginPlayer('alpha', 'S-R3-A', 'HW-R3-A', '51.0.0.2', True);
  Sleep(40);
  RCharlie := LoginPlayer('Charlie2', 'S-R3-C', 'HW-R3-C', '51.0.0.3', True);
  LoginPlayer('Charlie3', 'S-R3-C', 'HW-R3-C2', '51.0.0.4', True);
  LoginPlayer('Charlie', 'S-R3-C', 'HW-R3-C', '51.0.0.5', True);
  Sleep(40);
  RBravo := LoginPlayer('bravo', '', 'HW-R3-B', '51.0.0.6', True);
  LoginPlayer('bravo', '', 'HW-R3-B', '51.0.0.6', True);
  Rollback(RGhost, 'Ghost', 'HW-R3-G', '51.0.0.9', 1 or 4 or 8);
  Sleep(40);
  REcho := LoginPlayer('Echo', '', 'HW-R3-E', '51.0.0.7', True);
  Check('five accounts, the emptied number taken again by the last one',
    (REcho = 0) and (RDelta = 1) and (RAlpha = 2) and (RCharlie = 3) and (RBravo = 4) and (ProfileCount() = 5));
  AddTime(RCharlie, 900, 0); Sleep(40);
  AddTime(REcho, 600, 0); Sleep(40);
  AddTime(RBravo, 50, 0); Sleep(40);
  AddTime(RDelta, 300, 0); Sleep(40);
  AddTime(RAlpha, 100, 0);

  Said := AskAll(24, 'listprofiles', '', True);
  Check('/listprofiles alone: by number, lowest first, as it always was',
    InOrder(Said, ['Echo', 'Delta', 'alpha', 'Charlie', 'bravo']) and
    (Pos('by account number, lowest first', Said) > 0) and (Pos('Logins', Said) = 0));
  Said := AskAll(24, 'listprofiles', 'time', True);
  Check('a sort alone goes down: the most time first',
    InOrder(Said, ['Charlie', 'Echo', 'Delta', 'alpha', 'bravo']) and
    (Pos('by time played, highest first', Said) > 0));
  Said := AskAll(24, 'listprofiles', 'played asc', True);
  Check('asc turns it round (played is the time)', InOrder(Said, ['bravo', 'alpha', 'Delta', 'Echo', 'Charlie']));
  Said := AskAll(24, 'listprofiles', 'asc', True);
  Check('asc alone keeps the number', InOrder(Said, ['Echo', 'Delta', 'alpha', 'Charlie', 'bravo']));
  Said := AskAll(24, 'listprofiles', 'desc', True);
  Check('desc alone: by number, highest first', InOrder(Said, ['bravo', 'Charlie', 'alpha', 'Delta', 'Echo']));
  Said := AskAll(24, 'listprofiles', 'name', True);
  Check('by name: the end of the alphabet first, big and small letters alike',
    InOrder(Said, ['Echo', 'Delta', 'Charlie', 'bravo', 'alpha']));
  Said := AskAll(24, 'listprofiles', 'nick asc', True);
  Check('nick asc: A to Z', InOrder(Said, ['alpha', 'bravo', 'Charlie', 'Delta', 'Echo']));
  Said := AskAll(24, 'listprofiles', 'logins', True);
  Line := TrimRight(LineWith(Said, '| alpha '));
  Check('by logins, the most first, one number as many by account number, the logins shown',
    InOrder(Said, ['alpha', 'Charlie', 'bravo', 'Echo', 'Delta']) and (Pos('Logins', Said) > 0) and
    (Copy(Line, Length(Line) - 1, 2) = ' 4'));
  Said := AskAll(24, 'listprofiles', 'joins asc', True);
  Check('joins asc', InOrder(Said, ['Echo', 'Delta', 'bravo', 'Charlie', 'alpha']));
  Said := AskAll(24, 'listprofiles', 'first', True);
  Check('by the first visit, the newest first (a number taken again is new), the date shown',
    InOrder(Said, ['Echo', 'bravo', 'Charlie', 'alpha', 'Delta']) and (Pos('First seen', Said) > 0) and
    (Pos(FormatDateTime('yyyy-mm-dd', Now), Said) > 0));
  Said := AskAll(24, 'listprofiles', 'registered asc', True);
  Check('registered asc: the oldest first', InOrder(Said, ['Delta', 'alpha', 'Charlie', 'bravo', 'Echo']));
  Said := AskAll(24, 'listprofiles', 'new', True);
  Check('new is the first visit as well', InOrder(Said, ['Echo', 'bravo', 'Charlie', 'alpha', 'Delta']));
  Said := AskAll(24, 'listprofiles', 'last', True);
  Check('by the last visit, the newest first, the date shown',
    InOrder(Said, ['alpha', 'Delta', 'bravo', 'Echo', 'Charlie']) and (Pos('Last seen', Said) > 0));
  Said := AskAll(24, 'listprofiles', 'seen asc', True);
  Check('seen asc', InOrder(Said, ['Charlie', 'Echo', 'bravo', 'Delta', 'alpha']));
  Said := AskAll(24, 'listprofiles', 'names', True);
  Check('by the number of names', InOrder(Said, ['Charlie', 'Echo', 'Delta', 'alpha', 'bravo']));
  Said := AskAll(24, 'listprofiles', 'addresses', True);
  Check('by the number of addresses', InOrder(Said, ['Charlie', 'Echo', 'Delta', 'alpha', 'bravo']));
  Said := AskAll(24, 'listprofiles', 'ips asc', True);
  Check('ips asc', InOrder(Said, ['Echo', 'Delta', 'alpha', 'bravo', 'Charlie']));
  Said := AskAll(24, 'listprofiles', 'computers', True);
  Check('by the number of computers', InOrder(Said, ['Charlie', 'Echo', 'Delta', 'alpha', 'bravo']));
  Said := AskAll(24, 'listprofiles', 'hwids asc', True);
  Check('hwids asc', InOrder(Said, ['Echo', 'Delta', 'alpha', 'bravo', 'Charlie']));
  Said := AskAll(24, 'listprofiles', 'steam', True);
  Check('by the number of Steam ids', InOrder(Said, ['alpha', 'Charlie', 'Echo', 'Delta', 'bravo']));
  Said := AskAll(24, 'listprofiles', 'time+', True);
  Check('the old time+ still sorts up', InOrder(Said, ['bravo', 'alpha', 'Delta', 'Echo', 'Charlie']));
  Said := AskAll(24, 'listprofiles', 'id-', True);
  Check('the old id- still sorts down', InOrder(Said, ['bravo', 'Charlie', 'alpha', 'Delta', 'Echo']));
  Said := AskAll(24, 'listprofiles', 'count', True);
  Check('the old count is the logins (it sorted by nothing the list held)',
    InOrder(Said, ['alpha', 'Charlie', 'bravo', 'Echo', 'Delta']));
  Said := AskAll(24, 'listprofiles', 'latest', True);
  Check('the old latest is the last visit', InOrder(Said, ['alpha', 'Delta', 'bravo', 'Echo', 'Charlie']));
  Said := AskAll(24, 'listprofiles', 'foo', True);
  Check('a word that is no sort is said, with the sorts there are',
    (Pos('Not a sort: foo.', Said) > 0) and (Pos('sort = id, name, time', Said) > 0) and (Pos('| alpha ', Said) = 0));
  Said := AskAll(24, 'listprofiles', 'time name', True);
  Check('two sorts at once are refused', Pos('One sort at a time', Said) > 0);
  AskAll(24, 'listprofiles', 'time', True);
  Said := AskAll(24, 'statusap', '1', True);
  Check('<command>p takes the row the sorted list shows',
    Pos('Account #' + IntToStr(RCharlie) + ': Charlie', Said) > 0);
  Said := AskAll(25, '!listprofiles', 'time asc', False);
  Check('a player asks the same way in the chat (PlayerProfiles = all)',
    InOrder(Said, ['bravo', 'alpha', 'Delta', 'Echo', 'Charlie']));
  Said := AskAll(25, 'af_next', '', False);
  Check('and the page after it is drawn in the same order', InOrder(Said, ['bravo', 'alpha', 'Delta', 'Echo', 'Charlie']));

  { the visitors of the server: who, when and for how long for the players; the whole table for
    an admin who asks with / }
  VisitNote(RDelta, PChar('Delta'), PChar('HW-R3-D'), PChar('51.0.0.1'), 120);
  VisitNote(RAlpha, PChar('alpha'), PChar('HW-R3-A'), PChar('51.0.0.2'), 60);
  VisitNote(RCharlie, PChar('Charlie'), PChar('HW-R3-C'), PChar('51.0.0.5'), 300);
  UseIni(['CommandCooldownSeconds = 0', 'HeavyCooldownSeconds = 0', 'MaxListsPerSecond = 60']);
  Check('PlayerLastVisitors is "all" when settings.ini says nothing', SettingInt(PChar('playerlastvisitors')) = 2);
  Said := AskAll(26, '!lastvisitors', '', False);
  Check('a player gets who came, when and for how long - no address, no place',
    (Pos('Last visit', Said) > 0) and (Pos('| Charlie', Said) > 0) and (Pos('Address', Said) = 0) and
    (Pos('51.0.', Said) = 0) and (Pos('Unknown', Said) = 0));
  Said := AskAll(26, 'lastvisitors', '', False);
  Check('the same with / (PlayerCommands)', (Pos('Last visit', Said) > 0) and (Pos('51.0.', Said) = 0));
  Said := AskAll(27, '!lastvisitors', '', True);
  Check('an admin who asks in the chat gets the same simple list',
    (Pos('| Charlie', Said) > 0) and (Pos('Address', Said) = 0) and (Pos('51.0.', Said) = 0));
  Said := AskAll(27, 'lastvisitors', '', True);
  Check('/lastvisitors of an admin stays the whole table', (Pos('Address', Said) > 0) and (Pos('51.0.0.5', Said) > 0));
  Said := AskAll(33, 'lastvisitors', '', True);
  Check('and so does it for the console', Pos('51.0.0.5', Said) > 0);
  Said := AskAll(27, '!lastvisitors', 'masked', True);
  Check('an admin keeps the filters in the chat (no visit here came through a VPN)', Pos('No results', Said) > 0);
  Said := AskAll(26, '!lastvisitors', 'masked', False);
  Check('a player does not: which visitors used a VPN is a place too', Pos('| Charlie', Said) > 0);
  Said := AskAll(26, '!lastvisitors', 'alpha', False);
  Check('a player who may ask only about themselves cannot name somebody in it',
    Pos('only about yourself', Said) > 0);
  Said := AskAll(26, 'antifake', '', False);
  Check('the help of a player offers !lastvisitors', Pos('!lastvisitors [range]', Said) > 0);
  UseIni(['CommandCooldownSeconds = 0', 'HeavyCooldownSeconds = 0', 'PlayerLastVisitors = off']);
  Said := AskAll(26, '!lastvisitors', '', False);
  Check('PlayerLastVisitors = off keeps it for the admins', (Pos('for admins', Said) > 0) and (Pos('| Charlie', Said) = 0));
  Said := AskAll(26, 'antifake', '', False);
  Check('and the help does not offer it then', Pos('!lastvisitors', Said) = 0);
  UseIni(['CommandCooldownSeconds = 0', 'HeavyCooldownSeconds = 0', 'PlayerLastVisitors = self']);
  Said := AskAll(26, '!lastvisitors', '', False);
  Check('self means admins only: the list is about the others',
    (SettingInt(PChar('playerlastvisitors')) = 1) and (Pos('for admins', Said) > 0));
  UseIni(['PlayerLastVisitors = bogus']);
  Check('a word it does not know keeps "all" and is counted',
    (SettingInt(PChar('playerlastvisitors')) = 2) and (Pos('(1 out of range', StrPas(SettingStr(PChar('message')))) > 0));

  { names that look like the forms: "#1", "#Kowal", "@2", "^1", "top", "count", two words }
  RHash1 := LoginPlayer('#1', '', 'HW-R3-H1', '52.0.0.1', True);
  RHashKowal := LoginPlayer('#Kowal', '', 'HW-R3-HK', '52.0.0.2', True);
  RAt2 := LoginPlayer('@2', '', 'HW-R3-AT', '52.0.0.3', True);
  RCaret1 := LoginPlayer('^1', '', 'HW-R3-CA', '52.0.0.4', True);
  RTopGun := LoginPlayer('Top Gun', '', 'HW-R3-TG', '52.0.0.5', True);
  RTop := LoginPlayer('top', '', 'HW-R3-TP', '52.0.0.6', True);
  RCount := LoginPlayer('count', '', 'HW-R3-CN', '52.0.0.7', True);
  RBigTime := LoginPlayer('Big Time', '', 'HW-R3-BT', '52.0.0.8', True);
  RBig := LoginPlayer('Big', '', 'HW-R3-BG', '52.0.0.9', True);
  RHash99 := LoginPlayer('#99999', '', 'HW-R3-H9', '52.0.0.10', True);
  Check('ten accounts named like the forms', (RHash99 = RHash1 + 9) and (RCount > RTop));
  UseIni(['CommandCooldownSeconds = 0', 'HeavyCooldownSeconds = 0', 'MaxListsPerSecond = 60']);
  Said := AskAll(28, 'multi', '#1', True);
  Check('#1 is still account 1, and the player named #1 is pointed out',
    (Pos('#1 is account #1 (Delta).', Said) > 0) and
    (Pos('The player named #1 is account #' + IntToStr(RHash1) + ': write "#1" to mean them.', Said) > 0) and
    (Pos('Account #1 ', Said) > 0));
  Said := AskAll(28, 'multi', '"#1"', True);
  Check('"#1" in double quotes is the player named #1, with no word about account 1',
    (Pos('Account #' + IntToStr(RHash1) + ' ', Said) > 0) and (Pos('is account #1', Said) = 0));
  Said := AskAll(28, 'statusa', '"#1"', True);
  Check('the same for /statusa', Pos('Account #' + IntToStr(RHash1) + ': #1', Said) > 0);

  { the ties of an account are what /multi tells: PlayerMulti decides who sees them in a status,
    not PlayerStatus (a player saw the accounts of strangers from one school address) }
  RSchoolA := LoginPlayer('SchoolA', '', 'HW-R3-SA', '53.0.0.1', True);
  RSchoolB := LoginPlayer('SchoolB', '', 'HW-R3-SB', '53.0.0.1', True);
  SetOnline(20, RSchoolA, PChar('SchoolA'), PChar('53.0.0.1'), PChar('HW-R3-SA'), False);
  UseIni(['CommandCooldownSeconds = 0', 'HeavyCooldownSeconds = 0', 'MaxListsPerSecond = 60',
    'PlayerStatus = self', 'PlayerMulti = off']);
  Said := AskAll(20, '!mystatus', '', False);
  Check('!mystatus of a player without /multi says nothing of the accounts tied to theirs',
    (Pos('Account #' + IntToStr(RSchoolA) + ': SchoolA', Said) > 0) and (Pos('SchoolB', Said) = 0) and
    (Pos('Looks like one person', Said) = 0) and (Pos('Tied to other accounts', Said) = 0) and
    (Pos('share something', Said) = 0));
  Said := AskAll(28, 'statusa', '#' + IntToStr(RSchoolA), True);
  Check('an admin sees them', Pos('SchoolB', Said) > 0);
  UseIni(['CommandCooldownSeconds = 0', 'HeavyCooldownSeconds = 0', 'MaxListsPerSecond = 60',
    'PlayerStatus = self', 'PlayerMulti = self']);
  Said := AskAll(20, '!mystatus', '', False);
  Check('with PlayerMulti = self the player sees the account behind the same address (from the index)',
    Pos('SchoolB', Said) > 0);
  { but only what /multi would tell: an address more accounts share than MultiAccountMaxShared is
    a public one, and with MultiAccountByAddress = 0 no address ties anybody }
  LoginPlayer('SchoolC', '', 'HW-R3-SC', '53.0.0.1', True);
  UseIni(['CommandCooldownSeconds = 0', 'HeavyCooldownSeconds = 0', 'MaxListsPerSecond = 60',
    'PlayerStatus = self', 'PlayerMulti = self', 'MultiAccountMaxShared = 2']);
  Said := AskAll(20, '!mystatus', '', False);
  Check('an address shared by more accounts than MultiAccountMaxShared names nobody in a player''s status',
    (Pos('Account #' + IntToStr(RSchoolA) + ': SchoolA', Said) > 0) and (Pos('SchoolB', Said) = 0));
  UseIni(['CommandCooldownSeconds = 0', 'HeavyCooldownSeconds = 0', 'MaxListsPerSecond = 60',
    'PlayerStatus = self', 'PlayerMulti = self', 'MultiAccountByAddress = 0']);
  Said := AskAll(20, '!mystatus', '', False);
  Check('nor any address with MultiAccountByAddress = 0',
    (Pos('Account #' + IntToStr(RSchoolA) + ': SchoolA', Said) > 0) and (Pos('SchoolB', Said) = 0));
  Said := AskAll(28, 'statusa', '#' + IntToStr(RSchoolA), True);
  Check('an admin still sees the account of the same address', Pos('SchoolB', Said) > 0);
  ClearOnline(20);

  { the game console draws one byte per letter in the code page of the player's Windows: a Polish
    letter goes out as its byte of 1250 (UTF-8 was drawn as two letters, "Poland, ?wilcza") }
  n := LoginPlayer('SwTest', '', 'HW-SWT', '10.9.8.7', True);
  VisitNote(n, PChar(#$C5#$9A'wilcza'), PChar('HW-SWT'), PChar('10.9.8.7'), 60);
  Said := AskAll(29, 'visits', '#' + IntToStr(n), True);
  Check('a Polish letter reaches the console as its byte of code page 1250',
    (Pos(Chr($8C) + 'wilcza', Said) > 0) and (Pos(#$C5#$9A'wilcza', Said) = 0));
  Said := AskAll(28, 'multi', '#99999', True);
  Check('a #number no account has takes the player of that name, and says so',
    (Pos('There is no account #99999: the player named #99999 (account #' + IntToStr(RHash99) + ') was taken.', Said) > 0) and
    (Pos('Account #' + IntToStr(RHash99) + ' ', Said) > 0));
  Said := AskAll(28, 'multi', '#Kowal', True);
  Check('a name that begins with # is a name (it could not be named at all)',
    Pos('Account #' + IntToStr(RHashKowal) + ' ', Said) > 0);
  Said := AskAll(28, 'multi', '@2', True);
  Check('@2 typed is a name, not row 2 of the last list', Pos('Account #' + IntToStr(RAt2) + ' ', Said) > 0);
  Said := AskAll(28, 'multi', '^1', True);
  Check('^1 typed is a name, not position 1 of ZitroStats', Pos('Account #' + IntToStr(RCaret1) + ' ', Said) > 0);
  Said := AskAll(28, 'multi', 'Top Gun', True);
  Check('/multi Top Gun is the player, not the computers of the top',
    Pos('Account #' + IntToStr(RTopGun) + ' ', Said) > 0);
  Said := AskAll(28, 'multi', '"top"', True);
  Check('/multi "top" is the player named top', Pos('Account #' + IntToStr(RTop) + ' ', Said) > 0);
  Said := AskAll(28, 'multi', 'top', True);
  Check('/multi top is still the computers the most accounts played from',
    Pos('The computers that the most accounts', Said) > 0);
  Said := AskAll(33, 'privacy', 'n count', True);
  Check('/privacy n count: a word alone is the name, also one that looks like a sort',
    (Pos('no account of its own', Said) = 0) and (Pos('| count ', Said) > 0));
  Said := AskAll(33, 'privacy', 'n count count', True);
  Check('and a sort behind the name still sorts', Pos('| count ', Said) > 0);
  Said := AskAll(33, 'privacyall', 'n "count"', True);
  Check('a name in double quotes for /privacyall', Pos('| count ', Said) > 0);
  VisitNote(RBigTime, PChar('Big Time'), PChar('HW-R3-BT'), PChar('52.0.0.8'), 60);
  VisitNote(RBig, PChar('Big'), PChar('HW-R3-BG'), PChar('52.0.0.9'), 60);
  Said := AskAll(29, 'visits', 'Big Time', True);
  Check('/visits takes a name of two words whole ("Big Time" was "Big")', Pos('Big Time', Said) > 0);
  Said := AskAll(29, 'visits', '"Big Time" 7d', True);
  Check('and in double quotes with a range behind it', Pos('Big Time', Said) > 0);
  RDots := LoginPlayer('a..b', '', 'HW-R3-DT', '52.0.0.11', True);
  VisitNote(RDots, PChar('a..b'), PChar('HW-R3-DT'), PChar('52.0.0.11'), 60);
  Said := AskAll(29, 'visits', '"a..b"', True);
  Check('a name in double quotes with ".." in it is a name, not a range of days', Pos('| a..b ', Said) > 0);
  Said := AskAll(30, 'visits', '7d Big', False);
  Check('a range in front of a name no longer lets a "self" player ask about somebody',
    Pos('only about yourself', Said) > 0);
  Said := AskAll(29, 'checkd', 'n "Big Time"', True);
  Check('/checkd looks for a value in double quotes without them', Pos('| Big Time', Said) > 0);
  Said := AskAll(29, 'af_search', '"#1"', True);
  Check('/af_search looks for a text in double quotes without them',
    Pos('#' + IntToStr(RHash1) + ' | #1 ', Said) > 0);
  SetOnline(31, RHash1, PChar('#1'), PChar('52.0.0.1'), PChar('HW-R3-H1'), False);
  Said := AskAll(29, 'locate', '"#1"', True);
  Check('/locate "#1" is the player named #1', Pos('  31 | #1', Said) > 0);
  Said := AskAll(29, 'locate', '#1', True);
  Check('/locate #1 is account 1, and says who is named #1',
    (Pos('Account #1 is not on the server.', Said) > 0) and (Pos('The player named #1 is account #', Said) > 0));
  Said := AskAll(28, 'multiid', '31', True);
  Check('a slot form means its account and says nothing about names',
    (Pos('Account #' + IntToStr(RHash1) + ' ', Said) > 0) and (Pos('The player named', Said) = 0));
  ClearOnline(31);
  Said := AskAll(29, 'visitsof', 'United Kingdom', True);
  Check('/visitsof takes a country of two words whole', Pos('Nobody here came from United Kingdom', Said) > 0);
  Said := AskAll(29, 'visitsof', '"United Kingdom" 30d', True);
  Check('also in double quotes with a range behind it', Pos('Nobody here came from United Kingdom', Said) > 0);
  Check('a command from the chat comes with its !, and ! alone is nothing',
    (RunCmd(32, PChar('!nosuchcommand'), PChar(''), True, PChar('test')) = 0) and
    (RunCmd(32, PChar('!'), PChar(''), True, PChar('test')) = 0));
  Said := AskAll(28, 'antifake', '', True);
  Check('the help says how to name a player whose name looks like #1, and the sorts of the list',
    (Pos('a name in double quotes is always a name', Said) > 0) and
    (Pos('/listprofiles [sort] [asc|desc]', Said) > 0) and (Pos('listprofiles sort = id, name', Said) > 0));
  { a player whose login waits for Steam: on the list without an account, and told what is waited for }
  SetOnline(19, -1, PChar('Waiter'), PChar('54.0.0.1'), PChar('HW-WAIT'), False);
  Said := AskAll(28, 'online', '', True);
  Check('a player who waits for Steam is in /online without an account', Pos(' ... |', LineWith(Said, 'Waiter')) > 0);
  Check('the own commands say that Steam is waited for',
    (Pos('Waiting for Steam to confirm your account', AskAll(19, '!mystatus', '', False)) > 0) and
    (Pos('Waiting for Steam to confirm your account', AskAll(19, '!mynames', '', False)) > 0) and
    (Pos('Waiting for Steam to confirm your account', AskAll(19, '!af_days', '', False)) > 0) and
    (Pos('Waiting for Steam to confirm your account', AskAll(19, '!af_balance', '', False)) > 0));
  ClearOnline(19);
  Check('and without a place on the list that the account is not ready',
    (Pos('Your account is not ready yet.', AskAll(19, '!mystatus', '', False)) > 0) and
    (Pos('Your account is not ready yet.', AskAll(19, '!mynames', '', False)) > 0) and
    (Pos('Your account is not ready yet.', AskAll(19, '!af_days', '', False)) > 0) and
    (Pos('Your account is not ready yet.', AskAll(19, '!af_balance', '', False)) > 0));

  { /multiset says why a pair cannot be judged, and a new decision is always the newer one }
  RGone := LoginPlayer('Gone', '', 'HW-R3-GO', '54.0.0.9', True);
  SetVerdict(RDelta, RGone, 2, PChar('test'));
  Rollback(RGone, 'Gone', 'HW-R3-GO', '54.0.0.9', 1 or 4 or 8);
  Said := AskAll(28, 'multiset', '#1 #999999 same', True);
  Check('/multiset says there is no such account', Pos('There is no account #999999.', Said) > 0);
  Said := AskAll(28, 'multiset', '#' + IntToStr(RAlpha) + ' #' + IntToStr(RGone) + ' same', True);
  Check('/multiset says an account is empty', Pos('Account #' + IntToStr(RGone) + ' is empty.', Said) > 0);
  Said := AskAll(28, 'multiset', '#' + IntToStr(RDelta) + ' #' + IntToStr(RGone) + ' clear', True);
  Check('a decision about an account emptied since can be taken back',
    (Pos('Cleared what was said', Said) > 0) and (StrPas(GetVerdict(RDelta, RGone)) = ''));
  for n := 1 to 130 do SetVerdict(RDelta, RAlpha, 1 + n mod 2, PChar('test'));
  Check('a decision is dated after the one it replaces, whatever the clock says',
    Copy(StrPas(GetVerdict(RDelta, RAlpha)), 8, 16) > FormatDateTime('yyyy-mm-dd hh:nn', Now + 1 / 1440));
  SetVerdict(RDelta, RAlpha, 0, PChar('test'));

  { the commands the lines tell name the account by its number, also when a nick is that number }
  UseIni(['CommandCooldownSeconds = 0', 'HeavyCooldownSeconds = 0', 'MaxListsPerSecond = 60']);
  TiedA := LoginPlayer('Tied One', 'S-TIED-A', 'HW-TIED', '55.0.1.1', True);
  TiedB := LoginPlayer('Quite Else', 'S-TIED-B', 'HW-TIED', '55.0.2.2', True);
  TiedC := LoginPlayer(PChar(IntToStr(TiedA)), '', 'HW-TIED-NICK', '55.0.3.3', True);
  Check('two accounts of one computer and a player whose nick is the number of the first',
    (TiedA <> TiedB) and (TiedC <> TiedA) and (Pos('|' + IntToStr(TiedB) + ':1:', StrPas(MultiLinks(TiedA, 50))) > 0));
  Said := AskAll(28, 'multi', IntToStr(TiedA), True);
  Check('a number alone is a nick for /multi', Pos('Account #' + IntToStr(TiedC) + ' ', Said) > 0);
  Said := AskAll(28, 'statusa', '#' + IntToStr(TiedA), True);
  Check('/statusa of a pair the admins hear about: one person, and the command of the whole list',
    (Pos('Looks like one person with', Said) > 0) and (Pos('multi #' + IntToStr(TiedA) + ' for the whole list', Said) > 0));
  Said := AskAll(28, 'multi', '#' + IntToStr(TiedA), True);
  Check('and the hint under /multi names the account the same way',
    (Pos('Account #' + IntToStr(TiedA) + ' ', Said) > 0) and (Pos('multiset #' + IntToStr(TiedA) + ' <id>', Said) > 0));
  Said := AskAll(28, 'af_pair', IntToStr(TiedA) + ' ' + IntToStr(TiedB), True);
  Check('/af_pair takes two numbers as they are', Pos(Format('#%d and #%d: 60/100', [TiedA, TiedB]), Said) > 0);
  Said := AskAll(28, 'af_pair', '"' + IntToStr(TiedA) + '" #' + IntToStr(TiedB), True);
  Check('and a number in double quotes as a nick', Pos(Format('#%d and #%d', [TiedC, TiedB]), Said) > 0);
  AskAll(28, 'multiset', '#' + IntToStr(TiedA) + ' #' + IntToStr(TiedB) + ' family', True);
  Said := AskAll(28, 'statusa', '#' + IntToStr(TiedA), True);
  Check('a pair an admin has judged is told with what was said, not as one person',
    (Pos('Looks like one person', Said) = 0) and (Pos('Tied to other accounts', Said) > 0) and
    (Pos('): one family', LineWith(Said, 'closest #')) > 0));
  Said := AskAll(28, 'statusa', '#' + IntToStr(RSchoolA), True);
  Check('and so is a pair of one address', (Pos('Looks like one person', Said) = 0) and
    (Pos('Tied to other accounts', Said) > 0));

  { /multi strong lists what the notices tell: here a pair of 60 points on one signal and one of 55
    on two }
  StrongA := LoginPlayer('Strong', 'S-STRONG-A', 'HW-STRONG', '55.1.1.1', True);
  StrongB := LoginPlayer('Weaker Tie', 'S-STRONG-B', 'HW-STRONG', '55.1.2.2', True);
  StrongC := LoginPlayer('Strong', '', 'HW-STRONG-C', '55.1.1.1', True);
  UseIni(['CommandCooldownSeconds = 0', 'HeavyCooldownSeconds = 0', 'MaxListsPerSecond = 60',
    'MultiAccountMinSignals = 2']);
  Said := AskAll(28, 'multi', 'strong', True);
  Line := LineWith(Said, '#' + IntToStr(StrongA) + ' | Strong');
  WriteLn('       ', Line);
  Check('/multi strong finds the pair with two signals behind a higher one with one',
    Pos('#' + IntToStr(StrongC) + ' Strong', Line) > 0);
  UseIni(['CommandCooldownSeconds = 0', 'HeavyCooldownSeconds = 0', 'MaxListsPerSecond = 60']);
  Said := AskAll(28, 'multi', 'strong', True);
  Check('the closest pair first', Pos('#' + IntToStr(StrongB) + ' Weaker Tie',
    LineWith(Said, '#' + IntToStr(StrongA) + ' | Strong')) > 0);
  SetVerdict(StrongA, StrongB, 2, PChar('test'));
  Said := AskAll(28, 'multi', 'strong', True);
  Check('and one an admin has judged behind the others', Pos('#' + IntToStr(StrongC) + ' Strong',
    LineWith(Said, '#' + IntToStr(StrongA) + ' | Strong')) > 0);

  { names of signs alone: two different ones are not the same name }
  SignsA := LoginPlayer('***', '', 'HW-SIGNS-A', '55.2.1.1', True);
  SignsB := LoginPlayer('-=-', '', 'HW-SIGNS-B', '55.2.1.1', True);
  Check('two different names of signs alone add nothing to a shared address',
    Pos('|' + IntToStr(SignsB) + ':2:25:1:', StrPas(MultiLinks(SignsA, 50))) > 0);

  { capital Polish letters side by side look like UTF-8 in the code page 1250: a visit keeps them }
  Letters := True;
  for n := 0 to High(CAPITALS) do
  begin
    i := LoginPlayer(PChar(CAPITALS[n]), '', PChar('HW-CAPS-' + IntToStr(n)), PChar('56.0.0.' + IntToStr(n + 1)), True);
    VisitNote(i, PChar(CAPITALS[n]), PChar('HW-CAPS-' + IntToStr(n)), PChar('56.0.0.' + IntToStr(n + 1)), 60);
    if (Pos(' ' + CAPITALS[n] + ' ', AskAll(29, 'visits', '#' + IntToStr(i), True)) = 0) or
       (Pos(' ' + CAPITALS[n] + ' ', AskAll(29, 'lastvisitors', '', True)) = 0) then Letters := False;
  end;
  Check('nicks with capital Polish letters side by side stay as they are in the visits', Letters);

  { two people at one computer: the one without Steam stays on the account without Steam, whoever
    else played there last, also after the file was read again }
  HomeA := LoginPlayer('Home', '', 'HW-HOME', '57.0.0.1', True);
  HomeB := LoginPlayer('Friend', 'S-HOME-B', 'HW-FRIEND', '57.0.0.2', True);
  LoginPlayer('Friend', 'S-HOME-B', 'HW-HOME', '57.0.0.1', True);
  Check('a player without Steam keeps the account without Steam',
    (HomeA <> HomeB) and (LoginPlayer('Home', '', 'HW-HOME', '57.0.0.1', True) = HomeA));
  LoginPlayer('Friend', 'S-HOME-B', 'HW-HOME', '57.0.0.1', True);
  StartSave(PChar(R3Db)); WaitSave;
  StartLoad(PChar(R3Db)); WaitLoad;
  Check('and after the file was read again', LoginPlayer('Home', '', 'HW-HOME', '57.0.0.1', True) = HomeA);
  Check('a new Steam account of that computer takes the account without Steam, the next one a new one',
    (LoginPlayer('Home', 'S-HOME-A', 'HW-HOME', '57.0.0.1', True) = HomeA) and
    (LoginPlayer('Third', 'S-HOME-C', 'HW-HOME', '57.0.0.1', True) > HomeB));
  Sleep(40);
  LoginPlayer('Friend', 'S-HOME-B', 'HW-HOME', '57.0.0.1', True);
  Check('with Steam accounts alone it is the one that played there last',
    LoginPlayer('Nobody', '', 'HW-HOME', '57.0.0.1', True) = HomeB);

  { another command while a search runs: both answers come, in this order }
  RunCmd(27, PChar('multi'), PChar(''), True, PChar('test'));
  WaitSlot(27);
  Check('a search is on its way', StartedTask(27));
  RunCmd(27, PChar('online'), PChar(''), True, PChar('test'));
  WaitSlot(27);
  Said := '';
  for n := 0 to OutCount(27) - 1 do Said := Said + StrPas(OutLine(27, n)) + #10;
  Check('the second command is answered, and the search is not forgotten',
    ((Pos('Players on the server', Said) > 0) or (Pos('Nobody is playing', Said) > 0)) and StartedTask(27));
  n := 0;
  while (n < 500) and not TaskDone(27) do begin Sleep(10); Inc(n); end;
  RenderRes(27);
  WaitSlot(27);
  Said := '';
  for n := 0 to OutCount(27) - 1 do Said := Said + StrPas(OutLine(27, n)) + #10;
  Check('its table comes after that', (Pos('Closest', Said) > 0) and not StartedTask(27));
  { a result that was cleared is gone whole, and so is the mark of the search }
  AskAll(27, 'multi', '', True);
  RunCmd(27, PChar('multi'), PChar(''), True, PChar('test'));
  WaitSlot(27);
  ClearResult(27);
  Said := AskAll(27, 'af_next', '', True);
  Check('after a clearing the next page says that the result is gone',
    (Pos('That result is gone, please ask again.', Said) > 0) and (Pos('Closest', Said) = 0) and not StartedTask(27));
  { a player leaves while the command works: the next one on the slot gets nothing of it }
  Letters := True;
  for n := 1 to 200 do
  begin
    RunCmd(26, PChar('multi'), PChar(''), True, PChar('test'));
    if n mod 3 = 0 then Sleep(n mod 7);
    ClearResult(26);
    ClearOnline(26);
    SetOnline(26, RAlpha, PChar('alpha'), PChar('51.0.0.2'), PChar('HW-R3-A'), False);
    WaitSlot(26);
    if StartedTask(26) then Letters := False;
    Said := AskAll(26, 'af_next', '', False);
    if (Pos('Closest', Said) > 0) or (Pos('That result is gone', Said) = 0) then Letters := False;
  end;
  ClearOnline(26);
  Check('a player who leaves while a command works leaves nothing to the next one on the slot', Letters);

  { the help explains every command by the name it is typed with, in the sign of the one who asks }
  UseIni(['CommandCooldownSeconds = 0', 'HeavyCooldownSeconds = 0', 'MaxListsPerSecond = 60',
    'PlayerVisits = all', 'PlayerStatus = all', 'PlayerNames = all', 'PlayerSteam = all', 'PlayerLocate = all',
    'PlayerVisitsOf = all', 'PlayerProfiles = all', 'PlayerSearch = all', 'PlayerMulti = all']);
  SetOnline(26, RAlpha, PChar('alpha'), PChar('51.0.0.2'), PChar('HW-R3-A'), False);
  Letters := True;
  for n := 0 to High(EVERY_COMMAND) + High(EVERY_FORM) + 1 do
  begin
    if n <= High(EVERY_COMMAND) then Line := EVERY_COMMAND[n]
    else Line := EVERY_FORM[n - High(EVERY_COMMAND) - 1];
    for i := 0 to 1 do
    begin
      if (i = 0) and (Pos(' ' + Line + ' ', ' af_pair afpair multiset setmulti storage afstorage steamstatus af_forget afforget ') > 0) then
        Continue;
      if i = 0 then Said := AskAll(26, 'af_help', Line, False) else Said := AskAll(27, 'af_help', Line, True);
      if (Pos(Copy('!/', i + 1, 1) + Line + ' ', Said) <> 1) or (Pos(' | ', Said) = 0) or (Pos('see ', Said) > 0) or
         (Pos(' ' + Copy('/!', i + 1, 1), Said) > 0) or TooWide(Said, 100) then
      begin
        WriteLn('       ', Line, ': ', Said);
        Letters := False;
      end;
    end;
  end;
  Check('/af_help explains every command and every form, by the name that is typed', Letters);
  Check('and a player who may ask only about themselves gets no form of it',
    Pos('No help for visitsp here', AskSelf(26, 'af_help', 'visitsp')) > 0);

  { a list, its pages and its hints carry the sign that works for the one who asked }
  UseIni(['CommandCooldownSeconds = 0', 'HeavyCooldownSeconds = 0', 'MaxListsPerSecond = 60', 'ResultsPerPage = 5']);
  Said := AskAll(26, '!lastvisitors', '', False);
  Check('the pages of a list of a player are told with !', (Pos('!af_next', Said) > 0) and (Pos('/af_', Said) = 0));
  Said := AskAll(27, 'lastvisitors', '', True);
  Check('those of an admin with /', (Pos('/af_next', Said) > 0) and (Pos('!af_', Said) = 0));
  Said := AskAll(27, '!lastvisitors', '', True);
  Check('and with ! when the list was asked for in the chat', (Pos('!af_next', Said) > 0) and (Pos('/af_', Said) = 0));
  Said := AskAll(26, 'mystatus', '', False);
  Check('a player who may not ask /multi is not sent to it', Pos('multi #', Said) = 0);
  UseIni(['CommandCooldownSeconds = 0', 'HeavyCooldownSeconds = 0', 'MaxListsPerSecond = 60', 'ResultsPerPage = 5',
    'PublicCommands = 0', 'PlayerCommands = 1']);
  Said := AskAll(26, 'lastvisitors', '', False);
  Check('without the ! commands a player is told the / ones', (Pos('/af_next', Said) > 0) and (Pos('!af_', Said) = 0));
  Said := AskAll(26, 'antifake', '', False);
  Check('in the help as well', (Pos('/mystatus', Said) > 0) and (Pos('!mystatus', Said) = 0));

  { a nick nobody has any more }
  UseIni(['CommandCooldownSeconds = 0', 'HeavyCooldownSeconds = 0', 'MaxListsPerSecond = 60']);
  i := LoginPlayer('Quondam Nick', '', 'HW-QUONDAM', '58.0.0.1', True);
  LoginPlayer('Hodie', '', 'HW-QUONDAM', '58.0.0.1', True);
  Said := AskAll(27, 'statusa', 'Quondam Nick', True);
  Check('an older name is not found, and the answer says what finds it',
    (Pos('No account found for: Quondam Nick', Said) > 0) and (Pos('/searchall Quondam Nick looks through', Said) > 0) and
    (Pos('| Hodie', AskAll(27, 'searchall', 'Quondam Nick', True)) > 0));
  Check('nor by the other commands that take a name',
    (Pos('/searchall Quondam Nick looks', AskAll(27, 'multi', 'Quondam Nick', True)) > 0) and
    (Pos('/searchall Quondam Nick looks', AskAll(27, 'checkp', 'n Quondam Nick', True)) > 0) and
    (Pos('/searchall Quondam Nick looks', AskAll(27, 'showlocate', 'n Quondam Nick', True)) > 0));
  Check('a number has no older names', Pos('searchall', AskAll(27, 'statusa', '#999999', True)) = 0);
  LoginPlayer('Vulpine Foxhunter', '', 'HW-FOX', '58.0.0.2', True);
  LoginPlayer('Fox', '', 'HW-FOX', '58.0.0.2', True);
  LoginPlayer('Fox', '', 'HW-FOX', '58.0.0.2', True);
  LoginPlayer('Renard', '', 'HW-FOX', '58.0.0.2', True);
  Said := AskAll(27, 'searchall', 'fox', True);
  Check('/searchall shows the name it found, the closest one', (Pos('| Name found ', Said) > 0) and
    (Pos('| Fox  ', LineWith(Said, '| Renard ')) > 0));
  Said := AskAll(27, 'privacy', 'n Renard count', True);
  Check('the rows of /privacy are numbered from 1 in any order', (RowsInOrder(Said, 1, True) = 3) and (Pos(#10 + '  1 | Fox ', Said) > 0) and
    (Pos(#10 + '  0 | ', Said) = 0));

  { two pairs: the one that looks less like one person has the lower numbers }
  LoginPlayer('Weakling', 'S-R3-W1', 'HW-R3-W1', '59.0.0.1', True);
  LoginPlayer('Stranger', 'S-R3-W2', 'HW-R3-W2', '59.0.0.1', True);
  LoginPlayer('Zwilling', 'S-R3-W3', 'HW-R3-W3', '59.0.0.2', True);
  LoginPlayer('Zwilling2', 'S-R3-W4', 'HW-R3-W4', '59.0.0.2', True);
  LoginPlayer('Zwilling2', 'S-R3-W4', 'HW-R3-W3', '59.0.0.2', True);
  Said := AskAll(27, 'multi', '', True);
  Check('/multi puts the closest pairs first, and says what the score is', (RowsInOrder(Said, 5, False) >= 4) and
    (RowsInOrder(Said, 2, True) = 0) and (Pos('Score = points of 100', Said) > 0));
  Check('/multi id goes by the number of the account', RowsInOrder(AskAll(27, 'multi', 'id', True), 2, True) >= 4);
  Check('/multi id- the other way', RowsInOrder(AskAll(27, 'multi', 'id-', True), 2, False) >= 4);
  Check('/multi strong puts the closest first as well', RowsInOrder(AskAll(27, 'multi', 'strong', True), 5, False) >= 2);

  { a visit on each of the last eight days: seven days of the calendar have seven of them }
  for n := 7 downto 0 do
    if n = 7 then VisitNote(RAlpha, PChar('alpha'), PChar('HW-R3-A'), PChar('61.0.0.7'), 7 * 86400 - 60)
    else VisitNote(RAlpha, PChar('alpha'), PChar('HW-R3-A'), PChar(AnsiString('61.0.0.' + IntToStr(n))), n * 86400 + 5);
  Said := AskAll(26, '!af_days', '7d', False);
  Check('seven days are seven days', Pos('7 days | began a visit on 7 of them', Said) > 0);
  Check('the console is told that it has no account', Pos('The console has no account of its own.', AskAll(33, 'af_days', '', True)) > 0);
  UseIni(['CommandCooldownSeconds = 0', 'HeavyCooldownSeconds = 0', 'MaxListsPerSecond = 60', 'ResultsPerPage = 5']);
  Said := AskAll(26, '!visits', '', False);
  Check('what the words of a list of visits mean stands under its first page', Occurs('Sure = how sure the place is', Said) = 1);
  Check('and not under the others', Pos('Sure = ', AskAll(26, '!af_next', '', False)) = 0);
  UseIni(['CommandCooldownSeconds = 0', 'HeavyCooldownSeconds = 0', 'MaxListsPerSecond = 60']);
  Check('a player who meant the days hears that too', Pos('7d means the last 7 days.', AskAll(26, '!visits', '7', False)) > 0);

  { a player who may ask only about themselves is refused by every command that takes a name }
  Letters := True;
  for n := 0 to High(OWN_COMMANDS) do
    if Pos('ask only about yourself: !' + OWN_COMMANDS[n] + ' without a name', AskAll(26, '!' + OWN_COMMANDS[n], 'Hodie', False)) = 0 then
    begin
      WriteLn('       not refused: ', OWN_COMMANDS[n]);
      Letters := False;
    end;
  Check('a player who names somebody is told so, not shown their own data', Letters);
  Check('also with a form, by the name that was typed',
    Pos('!af_status without a name', AskAll(26, '!af_statusid', '3', False)) > 0);
  Check('the own answers stay', (Pos('Account #' + IntToStr(RAlpha) + ': ', AskAll(26, '!mystatus', 'Hodie', False)) > 0) and
    (Pos('Account #' + IntToStr(RAlpha) + ': ', AskAll(26, '!af_status', '', False)) > 0));
  ClearOnline(26);

  { the file of the database is held by another program, for a moment and for good }
  AdminWarning := TReport(GetProcedureAddress(Lib, 'Admin_Warning'));
  Check('nothing waits for an admin', StrPas(AdminWarning()) = '');
  i := ProfileCount();
  StartSave(PChar(R3Db)); WaitSave;
  Held := TFileStream.Create(R3Db, fmOpenRead or fmShareExclusive);
  StartLoad(PChar(R3Db));
  Sleep(700);
  Held.Free;
  WaitLoad;
  Check('a database file held for a moment is read all the same', (not LoadFailed()) and (ProfileCount() = i));
  Held := TFileStream.Create(R3Db, fmOpenRead or fmShareExclusive);
  try
    StartLoad(PChar(R3Db)); WaitLoad;
    WriteLn('       ', StrPas(LoadNote()));
    Check('one that stays held could not be read, and the note has the reason of the system',
      LoadFailed() and (Pos('the file could not be opened (', StrPas(LoadNote())) = 1) and
      (Length(StrPas(LoadNote())) > 45) and (Pos('last good copy', StrPas(LoadNote())) = 0));
    Said := StrPas(AdminWarning());
    Check('the admins are warned in one line', (Pos('could not read its database', Said) > 0) and (Length(Said) <= 100));
    Said := AskAll(27, 'statusa', 'Hodie', True);
    Check('nobody is "not found" when there is no database', (Pos('could not be read', Said) > 0) and
      (Pos('No account found', Said) = 0));
    Check('a player hears it too', Pos('AntiFake has no database right now', AskAll(26, '!mystatus', '', False)) > 0);
    Said := AskAll(27, 'storage', '', True);
    Check('/storage works, with the reason to its end', (Pos('the file could not be opened (', Said) > 0) and
      (Pos('until the next start', Said) > 0) and not TooWide(Said, 100));
    Check('and so does the help', Pos('/storage restore', AskAll(27, 'antifake', '', True)) > 0);
  finally Held.Free; end;
  with TFileStream.Create('broken.dat', fmCreate) do Free;
  StartLoad(PChar('broken.dat')); WaitLoad;
  Check('a file whose content is broken has the advice to take a copy', LoadFailed() and
    (Pos('take the last good copy (broken.dat.bak', StrPas(LoadNote())) > 0));
  DeleteFile('broken.dat');
  StartLoad(PChar(R3Db)); WaitLoad;
  Check('and everything answers again', (not LoadFailed()) and (ProfileCount() = i) and (StrPas(AdminWarning()) = '') and
    (Pos('Account #', AskAll(27, 'statusa', 'Hodie', True)) > 0));
  { a copy put back stops the writes, not the answers }
  Said := AskAll(27, 'storage', 'restore', True);
  Check('/storage restore alone says how a copy is named', Pos('storage restore <name from', Said) > 0);
  Said := AskAll(27, 'storage', 'backup', True);
  Check('a word /storage does not know is told', (Pos('Not a /storage word: backup', Said) > 0) and (Pos('State', Said) > 0));
  UseIni(['Engine = mysqll']);
  Said := StrPas(AdminWarning());
  Check('a mistake in settings.ini waits for an admin too', (Pos('settings.ini: Engine = mysqll', Said) = 1) and (Length(Said) <= 100));
  UseIni(['AddressDays = many']);
  Said := StrPas(AdminWarning());
  Check('and so does a limit without a valid value', (Pos('nothing is cut', Said) > 0) and (Length(Said) <= 100));
  { what went wrong with Steam (the curl that is not there, above) is long as well, and its end says what }
  UseIni(['SteamApiKey = 0000000000000000000000000000TEST']);
  Said := AskAll(27, 'steamstatus', '', True);
  Check('/steamstatus shows a long problem to its end', (Pos('aftest-no-such-curl-anywhere.exe)', Said) > 0) and not TooWide(Said, 100));
  UseIni(['CommandCooldownSeconds = 0', 'HeavyCooldownSeconds = 0', 'MaxListsPerSecond = 60']);

  { AFW-11: a control character (an escape sequence of a terminal) in a log line is written as ?,
    so whoever reads the log with cat or tail sees no lines painted over }
  LogLine := TPathProc(GetProcedureAddress(Lib, 'Log_Line'));
  LogMark := 'afw11-' + IntToStr(GetTickCount64);
  LogLine(PChar(LogMark + ' x' + #27 + '[2K' + #7 + 'y'));
  LogText := '';
  for LogWait := 1 to 60 do
  begin
    Sleep(100);
    try
      with TStringList.Create do
      try
        LoadFromFile('logs' + DirectorySeparator + 'antifake' + DirectorySeparator + 'antifake.log');
        LogText := Text;
      finally Free; end;
    except
      LogText := '';
    end;
    if Pos(LogMark, LogText) > 0 then Break;
  end;
  Check('a control character of a log line is written as ? (no escape sequence in antifake.log)',
    (Pos(LogMark + ' x?[2K?y', LogText) > 0) and (Pos(#27, LogText) = 0));

  { the months of the log: the file of the last one gets a name of its own, once }
  UseIni(['LogKeepDays = 0']);
  LogPath := 'logs' + DirectorySeparator + 'antifake' + DirectorySeparator;
  OldLog := LogPath + 'antifake-' + FormatDateTime('yyyy-mm', IncMonth(Now, -1)) + '.log';
  DeleteFile(OldLog);
  LogLine(PChar(LogMark + ' before'));
  Check('the log is written', LogGets(LogPath + 'antifake.log', LogMark + ' before'));
  FileSetDate(LogPath + 'antifake.log', DateTimeToFileDate(IncMonth(Now, -1)));
  LogLine(PChar(LogMark + ' after'));
  Check('a line of a new month begins a new file', LogGets(LogPath + 'antifake.log', LogMark + ' after') and
    not LogHas(LogPath + 'antifake.log', LogMark + ' before') and LogHas(OldLog, LogMark + ' before'));
  FileSetDate(LogPath + 'antifake.log', DateTimeToFileDate(IncMonth(Now, -1)));
  LogLine(PChar(LogMark + ' same'));
  Check('and never takes the place of a file that is there', LogGets(LogPath + 'antifake.log', LogMark + ' same') and
    LogHas(LogPath + 'antifake.log', LogMark + ' after') and LogHas(OldLog, LogMark + ' before') and
    not LogHas(OldLog, LogMark + ' after'));

  { and how long they are kept }
  LogOut := LogPath + 'antifake-' + FormatDateTime('yyyy-mm', IncMonth(Now, -14)) + '.log';
  LogIn := LogPath + 'antifake-' + FormatDateTime('yyyy-mm', IncMonth(Now, -11)) + '.log';
  TFileStream.Create(LogOut, fmCreate).Free;
  TFileStream.Create(LogIn, fmCreate).Free;
  TFileStream.Create(LogPath + 'antifake-foo.log', fmCreate).Free;
  TFileStream.Create(LogPath + 'antifake-2001-1a.log', fmCreate).Free;
  LogLine(PChar(LogMark + ' keep all'));
  Check('without LogKeepDays every month stays', LogGets(LogPath + 'antifake.log', LogMark + ' keep all') and FileExists(LogOut));
  UseIni(['LogKeepDays = abc']);
  LogLine(PChar(LogMark + ' keep abc'));
  Check('nor does a value that is no number delete one', (SettingInt(PChar('logkeepdays')) = 0) and
    LogGets(LogPath + 'antifake.log', LogMark + ' keep abc') and FileExists(LogOut));
  UseIni(['LogKeepDays = 365']);
  LogLine(PChar(LogMark + ' keep 365'));
  Check('LogKeepDays deletes the months that ended longer ago, and the log says which',
    LogGets(LogPath + 'antifake.log', 'deleted ' + ExtractFileName(LogOut)) and not FileExists(LogOut));
  Check('and nothing else', FileExists(LogIn) and FileExists(OldLog) and FileExists(LogPath + 'antifake-foo.log') and
    FileExists(LogPath + 'antifake-2001-1a.log'));
  DeleteFile(LogIn);
  DeleteFile(OldLog);
  DeleteFile(LogPath + 'antifake-foo.log');
  DeleteFile(LogPath + 'antifake-2001-1a.log');

  { the key of a database: "localhost." leads to this machine, but the login takes it for another one }
  Db := TFakeDb.Create;
  UseIni(['Engine = mysql', 'MysqlHost = localhost.', 'MysqlPort = ' + IntToStr(Db.Port), 'MysqlUser = test', 'MysqlPassword = secret']);
  StartLoad(PChar('nokey.dat')); WaitLoad;
  Check('a database on another machine is not asked for its key', (Db.Logins = 1) and (Db.Asked = 0) and (Db.Sent = 0));
  Line := StrPas(LoadNote());
  Check('the start says in one line what to do (' + Line + ')', (Pos('copy its public_key.pem here and name the file in MysqlServerKey', Line) > 0) and
    (Pos(' - this run works from the file alone', Line) > 0));
  Said := StringReplace(AskAll(27, 'storage', '', True), #10, ' ', [rfReplaceAll]);
  while Pos('  ', Said) > 0 do Said := StringReplace(Said, '  ', ' ', [rfReplaceAll]);
  Check('and so does /storage', Pos('copy its public_key.pem here and name the file in MysqlServerKey', Said) > 0);
  Check('/af_forget removes nobody in such a run, the database would bring them back',
    Pos('would bring the account back', AskAll(27, 'af_forget', '#0', True)) > 0);
  with TStringList.Create do
  try
    Add('-----BEGIN PUBLIC KEY-----');
    Add('MFwwDQYJKoZIhvcNAQEBBQADSwAwSAJBAN8TRFHYoB1e6P3i4EM4yb6yPDkmWJyJ');
    Add('MtPRnTHmfPdl4XNCKqPEJD48S2uGKAb7JV45YBghAsEi31y3yr8JXmcCAwEAAQ==');
    Add('-----END PUBLIC KEY-----');
    SaveToFile('nokey.pem');
  finally Free; end;
  UseIni(['Engine = mysql', 'MysqlHost = localhost.', 'MysqlPort = ' + IntToStr(Db.Port), 'MysqlUser = test', 'MysqlPassword = secret',
    'MysqlServerKey = nokey.pem']);
  StartLoad(PChar('nokey.dat')); WaitLoad;
  Check('with its key in settings.ini the password goes out encrypted with that', (Db.Logins = 2) and (Db.Asked = 0) and (Db.Sent = 1));
  UseIni(['Engine = mysql', 'MysqlHost = 127.0.0.1', 'MysqlPort = ' + IntToStr(Db.Port), 'MysqlUser = test', 'MysqlPassword = secret']);
  StartLoad(PChar('nokey.dat')); WaitLoad;
  Check('a database on this machine is asked for its key', (Db.Logins = 3) and (Db.Asked = 1));
  Db.Free;
  UseIni([]);

  { /af_forget: one account goes out of the file, its .bak, the journal and the copies, and nothing
    of anybody else. The first copy is of another time: the account had another number there, and
    its own was somebody else's. }
  UseIni(['JournalSeconds = 5', 'BackupHours = 0']);
  ForceDirectories('forget' + PathDelim + 'backup');
  FgDb := 'forget' + PathDelim + 'antifake.dat';
  for S in TStringArray.Create(FgDb, FgDb + '.bak', 'forget' + PathDelim + 'antifake.jrn', FgDb + '.replaced-20200103-000000') do
    if FileExists(S) then DeleteFile(S);
  FgOld := 'forget' + PathDelim + 'backup' + PathDelim + 'antifake-20200101-000000.dat';
  FgBad := 'forget' + PathDelim + 'backup' + PathDelim + 'antifake-20200102-000000.dat';
  StartLoad(PChar(FgDb)); WaitLoad;
  LoginPlayer('Leaver', 'S-LEAVER', 'HW-LEAVER', '9.8.7.6', True);
  LoginPlayer('Stayer', 'S-STAYER', 'HW-STAYER', '9.8.7.1', True);
  LoginPlayer('Leaver', 'S-LEAVER', 'HW-LEAVER', '9.8.7.7', True);
  SetVerdict(0, 1, 2, 'test');
  StartSave(PChar(FgDb)); WaitSave;
  AddPlaces(FgDb, ['9.8.7.6', '9.8.7.1', '9.8.7.7']);
  RenameFile(FgDb, FgOld);
  FileSetDate(FgOld, DateTimeToFileDate(EncodeDate(2020, 1, 1)));
  StartLoad(PChar(FgDb)); WaitLoad;
  Check('the test starts with an empty database', (not LoadFailed()) and (ProfileCount() = 0));
  UseIni(['JournalSeconds = 5', 'BackupHours = 24', 'BackupKeep = 7']);
  LoginPlayer('Stayer', 'S-STAYER', 'HW-STAYER', '9.8.7.1', True);
  LoginPlayer('Leaver', 'S-LEAVER', 'HW-LEAVER', '9.8.7.6', True);
  LoginPlayer('Leaver', 'S-LEAVER', 'HW-LEAVER', '9.8.7.1', True);
  LoginPlayer('Third', 'S-THIRD', 'HW-THIRD', '9.8.7.3', True);
  VisitNote(1, 'Leaver', 'HW-LEAVER', '9.8.7.8', 60);
  VisitNote(2, 'Third', 'HW-THIRD', '9.8.7.3', 60);
  SetVerdict(0, 1, 1, 'test');
  SetVerdict(0, 2, 2, 'test');
  StartSave(PChar(FgDb)); WaitSave;
  AddPlaces(FgDb, ['9.8.7.6', '9.8.7.1', '9.8.7.8', '9.8.7.3']);
  StartLoad(PChar(FgDb)); WaitLoad;
  { a file that is no copy, and one set aside: they are named }
  TFileStream.Create(FgBad, fmCreate).Free;
  TFileStream.Create(FgDb + '.replaced-20200103-000000', fmCreate).Free;
  StartSave(PChar(FgDb)); WaitSave;
  Said := StrPas(BackupList());
  FgNew := 'forget' + PathDelim + 'backup' + PathDelim + Copy(Said, Length(Said) - 27, 28);
  Check('the files of the account hold it (' + FgNew + ')', (Pos('Leaver', FileText(FgOld)) > 0) and (Pos('Leaver', FileText(FgNew)) > 0) and
    (Pos('Leaver', FileText(FgDb)) > 0) and (Pos('9.8.7.8', FileText(FgDb)) > 0));

  Check('/af_forget is for admins', Pos('is for admins', AskAll(26, '!af_forget', '#1', False)) > 0);
  Said := AskAll(27, 'af_forget', 'Leaver', True);
  Check('/af_forget takes a number, not a name', Pos('Usage: /af_forget <#id> [code]', Said) > 0);
  Check('and the log does not keep the name', LogGets(LogPath + 'antifake.log', 'test: /af_forget') and
    not LogHas(LogPath + 'antifake.log', '/af_forget Leaver'));
  Check('an account that is not there', Pos('There is no account #77', AskAll(27, 'af_forget', '77', True)) > 0);
  Said := AskAll(27, 'af_forget', '#1', True);
  Check('the first time it shows the account, a code and nothing of its addresses (' + Trim(Said) + ')', (Pos('#1 Leaver | Steam S-LEAVER', Said) > 0) and
    (Pos('2 addresses, 1 visits, 1 decisions', Said) > 0) and (Pos('9.8.7', Said) = 0) and not TooWide(Said, 100));
  FgCode := Trim(Copy(Said, Pos('/af_forget #1 ', Said) + 14, 5));
  Said := AskAll(27, 'af_forget', '#1 ' + StringReplace(FgCode, FgCode[4], Chr(Ord('A') + Ord(FgCode[4] = 'A')), []), True);
  Check('another code removes nothing', (Pos('not the code', Said) > 0) and (StrPas(ProfileName(1)) = 'Leaver'));
  SetOnline(5, 1, 'Leaver', '9.8.7.6', 'HW-LEAVER', False);
  Check('nor does anything while the player is here', (Pos('is playing here', AskAll(27, 'af_forget', '#1 ' + FgCode, True)) > 0) and
    (StrPas(ProfileName(1)) = 'Leaver'));
  ClearOnline(5);
  Said := AskAll(27, 'af_forget', '#1 ' + FgCode, True);
  Check('the code removes it (' + Trim(Said) + ')', Pos('Removing account #1', Said) > 0);
  { nothing starts the full writes yet: a stop right now has to ask for one }
  i := 0;
  while (i < 500) and (StrPas(ProfileName(1)) <> '') do begin Sleep(10); Inc(i); end;
  Sleep(50);
  Check('a stop before the full write asks for it', not JournalFinal());
  Check('one account at a time, and no copy is put back meanwhile', not RestoreBackup(PChar(ExtractFileName(FgOld))));
  Said := Heard(27, 'Logs are not touched');
  Check('who asked hears what is done (' + Trim(Said) + ')', Pos('Account #1 is removed from the database, its .bak, the journal and 2 copies.', Said) > 0);
  Check('and which files still hold it, and until when', (Pos('Not from 1 copies (antifake-20200102-000000.dat ...): they hold it for up to 7 day(s).', Said) > 0) and
    (Pos('Set aside, they hold it until you delete them: antifake.dat.replaced-20200103-000000.', Said) > 0) and not TooWide(Said, 114));
  for S in TStringArray.Create(FgDb, FgDb + '.bak', 'forget' + PathDelim + 'antifake.jrn', FgOld, FgNew) do
  begin
    Line := FileText(S);
    Check(S + ' holds nothing of the account', (Line <> '') and (Pos('Leaver', Line) = 0) and (Pos('LEAVER', Line) = 0) and
      (Pos('9.8.7.6', Line) = 0) and (Pos('9.8.7.7', Line) = 0) and (Pos('9.8.7.8', Line) = 0));
  end;
  Check('and the copies hold the others: a head, an entry and a place, and a head, an entry and a visit',
    (Occurs('9.8.7.1', FileText(FgOld)) = 3) and (Pos('Stayer', FileText(FgOld)) > 0) and
    (Occurs('9.8.7.3', FileText(FgNew)) = 3) and (Pos('Third', FileText(FgNew)) > 0));
  Check('a copy keeps its age', FileAge(FgOld) = DateTimeToFileDate(EncodeDate(2020, 1, 1)));
  Check('nobody finds the account any more', (BySteam('S-LEAVER') < 0) and (ByHwid('HW-LEAVER') < 0) and (StrPas(GetVerdict(0, 1)) = '') and
    (Copy(StrPas(GetVerdict(0, 2)), 1, 7) = '2|test|'));
  Check('the log says that somebody was removed, and not who', LogGets(LogPath + 'antifake.log', 'account #1 was removed (/af_forget, test)') and
    not LogHas(LogPath + 'antifake.log', 'Leaver'));
  Check('a second time there is nobody', Pos('There is no account #1', AskAll(27, 'af_forget', '#1 ' + FgCode, True)) > 0);
  StartLoad(PChar(FgDb)); WaitLoad;
  Check('the next start has it empty and the others whole', (not LoadFailed()) and (ProfileCount() = 3) and (StrPas(ProfileName(1)) = '') and
    (StrPas(ProfileName(0)) = 'Stayer') and (StrPas(ProfileName(2)) = 'Third') and (VisitCount(2) = 1) and
    (Copy(StrPas(GetVerdict(0, 2)), 1, 7) = '2|test|'));
  RestoreBackup(PChar(ExtractFileName(FgOld)));
  StartLoad(PChar(FgDb)); WaitLoad;
  Check('a copy without the account can be put back', (not LoadFailed()) and (ProfileCount() = 2) and (StrPas(ProfileName(0)) = '') and
    (StrPas(ProfileName(1)) = 'Stayer') and (StrPas(GetVerdict(0, 1)) = ''));

  { a reader that holds the log for a moment costs no line }
  Held := TFileStream.Create(LogPath + 'antifake.log', fmOpenRead or fmShareDenyWrite);
  LogLine(PChar(LogMark + ' held'));
  Sleep(400);
  Held.Free;
  Check('a line written while a reader holds the log is not lost', LogGets(LogPath + 'antifake.log', LogMark + ' held'));

  LoadIni(PChar('does-not-exist.ini'));
  if FileExists(R3Db) then DeleteFile(R3Db);

  if FileExists(AuditIni) then DeleteFile(AuditIni);

  if Failures = 0 then
    WriteLn('ALL TESTS PASSED')
  else
    WriteLn(Failures, ' TEST(S) FAILED');
  Halt(Failures);
end.
