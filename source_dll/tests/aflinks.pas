program aflinks;

{ The links between accounts, for a website: made-up accounts written into a fresh shared database, and what the
  library says about each of them.
    aflinks <antifake_dll.dll> <host> <port> <db> <user> <password> <file>
  writes links.json: the rows of af_db_profiles and af_db_verdicts as the library wrote them (data as Base64) and its
  answer of Get_Multi_Links for every account, "count|other:bits:score:signals:verdict:name|..." (other = the number in
  the game, one less than the number in the database). ZitroStats counts the same links in PHP from those rows
  (tests/website/antifake_links.php), so its rules can be checked against the library's.
  The accounts reach every limit of CollectLinks with a handful of them: MultiAccountMaxShared 3,
  MultiAccountMaxSharedComputer 3, MultiAccountMaxLinks 6. The dates in the file are those of the run; the answers stay
  the same as long as the rules do, and the test runner compares them with the file in tests/fixtures.
  Works as server 21 and drops its tables at the end: give it a database of its own.

  Built from the library folder (source_dll) with FPC 3.2.2:
    fpc -Mobjfpc -Sh -O2 -Fu. -FUbuild/test -FEbuild/test tests/aflinks.pas }

{$mode objfpc}{$H+}

uses
  SysUtils, Classes, dynlibs, fpjson, mysqlwire;

type
  TLoadIni = function(Path: PChar): Boolean; cdecl;
  TPathProc = procedure(Path: PChar); cdecl;
  TFlag = function: Boolean; cdecl;
  TLogin = function(Name, Steam, Hwid, IP: PChar; IncLogin: Boolean): LongInt; cdecl;
  TAddTime = procedure(Index, Played, Spec: LongInt); cdecl;
  TSetVerdict = function(A, B, Verdict: LongInt; Who: PChar): Boolean; cdecl;
  TMultiLinks = function(ProfileIdx, MaxNames: Integer): PChar; cdecl;
  TPlain = procedure; cdecl;

  TMadeUp = record
    Name, Steam, Computer: string;
    Addresses: string;             { one login from each, separated by spaces }
  end;

const
  SERVER = 21;
  { the numbers in the game are the places in this table }
  ACCOUNTS: array[0..42] of TMadeUp = (
    { a computer of two accounts with alike names }
    (Name: 'Kowal'; Steam: 'S9000001'; Computer: 'HWPC000000000001'; Addresses: '10.0.1.1'),
    (Name: 'Kowal2'; Steam: 'S9000002'; Computer: 'HWPC000000000001'; Addresses: '10.0.2.1'),
    { a computer of three: exactly the limit }
    (Name: 'Zenek'; Steam: 'S9000003'; Computer: 'HWPC000000000002'; Addresses: '10.0.3.1'),
    (Name: 'Rambo'; Steam: 'S9000004'; Computer: 'HWPC000000000002'; Addresses: '10.0.4.1'),
    (Name: 'Lucky'; Steam: 'S9000005'; Computer: 'HWPC000000000002'; Addresses: '10.0.5.1'),
    { a computer of four: over it }
    (Name: 'Fox'; Steam: 'S9000006'; Computer: 'HWPC000000000003'; Addresses: '10.0.6.1'),
    (Name: 'Gus'; Steam: 'S9000007'; Computer: 'HWPC000000000003'; Addresses: '10.0.7.1'),
    (Name: 'Hal'; Steam: 'S9000008'; Computer: 'HWPC000000000003'; Addresses: '10.0.8.1'),
    (Name: 'Ivy'; Steam: 'S9000009'; Computer: 'HWPC000000000003'; Addresses: '10.0.9.1'),
    { an address of two, of three with alike names, and of four }
    (Name: 'Jan'; Steam: 'S9000010'; Computer: 'HWJ0000000000001'; Addresses: '172.16.1.5'),
    (Name: 'Kuba'; Steam: 'S9000011'; Computer: 'HWK0000000000001'; Addresses: '172.16.1.5'),
    (Name: 'Przemyslaw'; Steam: 'S9000012'; Computer: 'HWL0000000000001'; Addresses: '172.16.2.7'),
    (Name: 'Przemyslaw1'; Steam: 'S9000013'; Computer: 'HWM0000000000001'; Addresses: '172.16.2.7'),
    (Name: 'Nina'; Steam: 'S9000014'; Computer: 'HWN0000000000001'; Addresses: '172.16.2.7'),
    (Name: 'Ola'; Steam: 'S9000015'; Computer: 'HWO0000000000001'; Addresses: '172.16.3.9'),
    (Name: 'Piotr'; Steam: 'S9000016'; Computer: 'HWP0000000000001'; Addresses: '172.16.3.9'),
    (Name: 'Quinn'; Steam: 'S9000017'; Computer: 'HWQ0000000000001'; Addresses: '172.16.3.9'),
    (Name: 'Rafal'; Steam: 'S9000018'; Computer: 'HWR0000000000001'; Addresses: '172.16.3.9'),
    { a network of two accounts; of two, one with four addresses in it; of two with three }
    (Name: 'Stan'; Steam: 'S9000019'; Computer: 'HWS0000000000001'; Addresses: '192.168.50.10'),
    (Name: 'Stas'; Steam: 'S9000020'; Computer: 'HWT0000000000001'; Addresses: '192.168.50.20'),
    (Name: 'Ula'; Steam: 'S9000021'; Computer: 'HWU0000000000001'; Addresses: '192.168.60.1 192.168.60.2 192.168.60.3 192.168.60.4'),
    (Name: 'Vik'; Steam: 'S9000022'; Computer: 'HWV0000000000001'; Addresses: '192.168.60.9'),
    (Name: 'Wera'; Steam: 'S9000023'; Computer: 'HWW0000000000001'; Addresses: '192.168.70.1 192.168.70.2'),
    (Name: 'Xena'; Steam: 'S9000024'; Computer: 'HWX0000000000001'; Addresses: '192.168.70.3'),
    { more links than MultiAccountMaxLinks }
    (Name: 'Hub'; Steam: 'S9000025'; Computer: 'HWHUB00000000001'; Addresses: '10.20.1.1 10.20.2.1 10.20.3.1 10.20.4.1 10.20.5.1 10.20.6.1 10.20.7.1'),
    (Name: 'Spoke1'; Steam: 'S9000101'; Computer: 'HWSPOKE000000001'; Addresses: '10.20.1.1'),
    (Name: 'Spoke2'; Steam: 'S9000102'; Computer: 'HWSPOKE000000002'; Addresses: '10.20.2.1'),
    (Name: 'Spoke3'; Steam: 'S9000103'; Computer: 'HWSPOKE000000003'; Addresses: '10.20.3.1'),
    (Name: 'Spoke4'; Steam: 'S9000104'; Computer: 'HWSPOKE000000004'; Addresses: '10.20.4.1'),
    (Name: 'Spoke5'; Steam: 'S9000105'; Computer: 'HWSPOKE000000005'; Addresses: '10.20.5.1'),
    (Name: 'Spoke6'; Steam: 'S9000106'; Computer: 'HWSPOKE000000006'; Addresses: '10.20.6.1'),
    (Name: 'Spoke7'; Steam: 'S9000107'; Computer: 'HWSPOKE000000007'; Addresses: '10.20.7.1'),
    { a computer and an address together; nothing shared }
    (Name: 'Both1'; Steam: 'S9000040'; Computer: 'HWBOTH0000000001'; Addresses: '10.30.1.1'),
    (Name: 'Both2'; Steam: 'S9000041'; Computer: 'HWBOTH0000000001'; Addresses: '10.30.1.1'),
    (Name: 'Alone'; Steam: 'S9000042'; Computer: 'HWALONE000000001'; Addresses: '10.40.1.1'),
    { a network of three accounts and one of four: at the limit and over it }
    (Name: 'Adam'; Steam: 'S9000051'; Computer: 'HWNET00000000001'; Addresses: '192.168.80.1 192.168.80.2'),
    (Name: 'Bruno'; Steam: 'S9000052'; Computer: 'HWNET00000000002'; Addresses: '192.168.80.3 192.168.90.1'),
    (Name: 'Czarek'; Steam: 'S9000053'; Computer: 'HWNET00000000003'; Addresses: '192.168.80.4 192.168.90.2'),
    (Name: 'Darek'; Steam: 'S9000054'; Computer: 'HWNET00000000004'; Addresses: '192.168.90.3'),
    (Name: 'Edek'; Steam: 'S9000055'; Computer: 'HWNET00000000005'; Addresses: '192.168.90.4'),
    { an address of three names of signs alone, two of them the same }
    (Name: '***'; Steam: 'S9000061'; Computer: 'HWSIG00000000001'; Addresses: '10.50.1.1'),
    (Name: '***'; Steam: 'S9000062'; Computer: 'HWSIG00000000002'; Addresses: '10.50.1.1'),
    (Name: '-=-'; Steam: 'S9000063'; Computer: 'HWSIG00000000003'; Addresses: '10.50.1.1'));

var
  Lib: TLibHandle;
  LoadIni: TLoadIni;
  StartLoad, StartSave: TPathProc;
  LoadDone, LoadFailed, SaveBusy, SaveAfterLoad: TFlag;
  Login: TLogin;
  AddTime: TAddTime;
  SetVerdict: TSetVerdict;
  MultiLinks: TMultiLinks;
  Cleanup: TPlain;
  C: TMyConnection;
  Ini, Db: string;
  Answers, Rows, Verdicts: TJSONArray;
  Limits, Meta, All: TJSONObject;
  Address: TStringList;
  i, k: Integer;
  F: TFileStream;
  S: AnsiString;

procedure Stop(const Why: string);
begin
  WriteLn('[FAIL] ', Why);
  Halt(1);
end;

function Bind(const Name: string): Pointer;
begin
  Result := GetProcedureAddress(Lib, Name);
  if Result = nil then Stop('the library has no ' + Name);
end;

procedure Wait(const Done: TFlag; Want: Boolean; const What: string);
var
  T: Integer;
begin
  T := 0;
  while (T < 1200) and (Done() <> Want) do begin Sleep(50); Inc(T); end;
  if Done() <> Want then Stop(What);
end;

procedure DropTables;
const
  TABLES: array[0..6] of string = ('af_db_profiles', 'af_db_verdicts', 'af_db_geo', 'af_db_meta', 'af_web_servers',
    'af_web_requests', 'af_web_shared');
var
  T: string;
begin
  for T in TABLES do C.Exec('DROP TABLE IF EXISTS ' + T);
end;

function Scalar(const SQL: AnsiString): AnsiString;
var
  R: TMyResult;
begin
  R := C.Query(SQL);
  try
    if R.RowCount > 0 then Result := R.Str(0, 0) else Result := '';
  finally R.Free; end;
end;

{ the rows of a query as JSON objects: what is in Numbers as a number, the rest as text }
function RowsOf(const SQL, Columns, Numbers: string): TJSONArray;
var
  R: TMyResult;
  Names: TStringList;
  O: TJSONObject;
  i, n: Integer;
begin
  Result := TJSONArray.Create;
  Names := TStringList.Create;
  Names.CommaText := Columns;
  R := C.Query(SQL);
  try
    for i := 0 to R.RowCount - 1 do
    begin
      O := TJSONObject.Create;
      for n := 0 to Names.Count - 1 do
        if Names[n] = 'decided' then O.Add(Names[n], R.Float(i, n))
        else if Pos(',' + Names[n] + ',', ',' + Numbers + ',') > 0 then O.Add(Names[n], R.Int(i, n))
        else O.Add(Names[n], R.Str(i, n));
      Result.Add(O);
    end;
  finally
    R.Free;
    Names.Free;
  end;
end;

procedure WriteIni;
var
  L: TStringList;
begin
  L := TStringList.Create;
  try
    L.Add('[MultiAccounts]');
    L.Add('MultiAccountMaxShared = 3');
    L.Add('MultiAccountMaxSharedComputer = 3');
    L.Add('MultiAccountMaxLinks = 6');
    L.Add('MultiAccountMinLinks = 1');
    L.Add('MultiAccountByAddress = 1');
    L.Add('[MySQL]');
    L.Add('Engine = mysql');
    L.Add('MysqlHost = ' + ParamStr(2));
    L.Add('MysqlPort = ' + ParamStr(3));
    L.Add('MysqlDatabase = ' + ParamStr(4));
    L.Add('MysqlUser = ' + ParamStr(5));
    L.Add('MysqlPassword = ' + ParamStr(6));
    L.Add('MysqlServerId = ' + IntToStr(SERVER));
    L.Add('MysqlCodepage = 1250');
    L.Add('SyncSeconds = 1');
    L.SaveToFile(Ini);
  finally L.Free; end;
end;

begin
  if ParamCount < 7 then
  begin
    WriteLn('Usage: aflinks <antifake library> <host> <port> <db> <user> <password> <file>');
    Halt(2);
  end;
  DefaultFormatSettings.DecimalSeparator := '.';
  Ini := ExpandFileName('aflinks.ini');
  Db := ExpandFileName('aflinks.dat');
  DeleteFile(Db);
  WriteIni;
  C := TMyConnection.Create;
  C.Host := ParamStr(2);
  C.Port := StrToIntDef(ParamStr(3), 3306);
  C.Database := ParamStr(4);
  C.User := ParamStr(5);
  C.Password := ParamStr(6);
  C.Connect;
  DropTables;

  Lib := LoadLibrary(ExpandFileName(ParamStr(1)));
  if Lib = NilHandle then Stop('the library ' + ParamStr(1) + ' does not load');
  LoadIni := TLoadIni(Bind('Load_Settings'));
  StartLoad := TPathProc(Bind('Start_Load_Binary'));
  StartSave := TPathProc(Bind('Start_Save_Binary'));
  LoadDone := TFlag(Bind('Is_Load_Complete'));
  LoadFailed := TFlag(Bind('Is_Load_Error'));
  SaveBusy := TFlag(Bind('Is_Save_In_Progress'));
  SaveAfterLoad := TFlag(Bind('Save_After_Load'));
  Login := TLogin(Bind('Login_Player'));
  AddTime := TAddTime(Bind('Add_Profile_Time'));
  SetVerdict := TSetVerdict(Bind('Set_Multi_Verdict'));
  MultiLinks := TMultiLinks(Bind('Get_Multi_Links'));
  Cleanup := TPlain(Bind('Cleanup'));

  LoadIni(PChar(Ini));
  StartLoad(PChar(Db));
  Wait(LoadDone, True, 'the library does not load');
  if LoadFailed() then Stop('the library does not load');
  if SaveAfterLoad() then
  begin
    StartSave(PChar(Db));
    Sleep(50);
    Wait(SaveBusy, False, 'the file is not written');
  end;

  Address := TStringList.Create;
  Address.Delimiter := ' ';
  for i := 0 to High(ACCOUNTS) do
  begin
    Address.DelimitedText := ACCOUNTS[i].Addresses;
    for k := 0 to Address.Count - 1 do
      if Login(PChar(ACCOUNTS[i].Name), PChar(ACCOUNTS[i].Steam), PChar(ACCOUNTS[i].Computer), PChar(Address[k]), True) <> i then
        Stop(Format('%s is not account #%d', [ACCOUNTS[i].Name, i]));
    AddTime(i, 600, 0);
  end;
  Address.Free;
  { a verdict taken back, the same person, two people }
  SetVerdict(0, 1, 2, PChar('tester'));
  SetVerdict(0, 1, 0, PChar('tester'));
  SetVerdict(2, 3, 1, PChar('tester'));
  SetVerdict(9, 10, 3, PChar('tester'));

  Answers := TJSONArray.Create;
  for i := 0 to High(ACCOUNTS) do Answers.Add(StrPas(MultiLinks(i, 50)));

  { the way the script stops: a full write, then the last exchange }
  StartSave(PChar(Db));
  Sleep(50);
  Wait(SaveBusy, False, 'the file is not written');
  Cleanup();
  FreeLibrary(Lib);

  if Scalar('SELECT COUNT(*) FROM af_db_profiles WHERE data IS NOT NULL') <> IntToStr(Length(ACCOUNTS)) then
    Stop('not every account reached the database');
  Rows := RowsOf('SELECT id, name, steam, computer, address, last_played, time_played, REPLACE(TO_BASE64(data), CHAR(10), ''''), ' +
    'version, seq, updated_by, updated_at FROM af_db_profiles ORDER BY id',
    'id,name,steam,computer,address,last_played,time_played,data,version,seq,updated_by,updated_at', 'id,time_played,version,seq,updated_by');
  Verdicts := RowsOf('SELECT a, b, verdict, decided, decided_by, seq, updated_by FROM af_db_verdicts ORDER BY a, b',
    'a,b,verdict,decided,decided_by,seq,updated_by', 'a,b,verdict,seq,updated_by');
  Meta := TJSONObject.Create;
  for i := 0 to 3 do
  begin
    S := '';
    case i of
      0: S := 'format';
      1: S := 'joined_' + IntToStr(SERVER);
      2: S := 'next_profile';
      3: S := 'seq';
    end;
    Meta.Add(S, StrToInt64Def(Scalar('SELECT value FROM af_db_meta WHERE name = ''' + S + ''''), -1));
  end;
  Limits := TJSONObject.Create(['maxshared', 3, 'maxsharedpc', 3, 'maxlinks', 6, 'minlinks', 1, 'byaddress', 1]);
  All := TJSONObject.Create(['about', 'Made-up accounts written by AntiFake (Engine = mysql) and its answers of Get_Multi_Links for each ' +
    'of them (aflinks of its tests): the number in the game => "count|other:bits:score:signals:verdict:name|...", other = the number in ' +
    'the game, id - 1. The limits of settings.ini in settings.',
    'settings', Limits, 'export', Answers, 'meta', Meta, 'profiles', Rows, 'verdicts', Verdicts]);
  DropTables;
  C.Free;
  S := All.FormatJSON([], 1) + #10;
  F := TFileStream.Create(ParamStr(7), fmCreate);
  try
    for I := 1 to Length(S) do   // the same file on Windows and Linux
      if S[I] <> #13 then F.WriteByte(Ord(S[I]));
  finally F.Free; end;
  DeleteFile(Ini);
  DeleteFile(Db);
  WriteLn(Format('%d accounts and what the library says about them written to %s', [Length(ACCOUNTS), ParamStr(7)]));
end.
