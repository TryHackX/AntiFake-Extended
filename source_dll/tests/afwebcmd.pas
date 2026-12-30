program afwebcmd;

{ The commands typed in the chat of a website ([Website] WebCommands): the files the worker beside the server leaves and
  takes, played by this program. The list the library writes, a player's and an admin's commands with their states, the
  pages of a list (each person has their own), a person's own account by way of ZitroStats (a made-up library,
  afzitro.pas), more people at once than there are slots, and files that are broken or old. No database server, no network.
    afwebcmd <antifake library> <the stand-in of the ZitroStats library>

  Built from the library folder (source_dll) with FPC 3.2.2:
    fpc -Mobjfpc -Sh -O2 -Fu. -FUbuild/test -FEbuild/test tests/afwebcmd.pas }

{$mode objfpc}{$H+}

uses
  SysUtils, Classes, DateUtils, dynlibs, fpjson, jsonparser;

type
  TLoadIni = function(Path: PChar): Boolean; cdecl;
  TPathProc = procedure(Path: PChar); cdecl;
  TFlag = function: Boolean; cdecl;
  TText = function: PChar; cdecl;
  TLogin = function(Name, Steam, Hwid, IP: PChar; IncLogin: Boolean): LongInt; cdecl;
  TVisitNote = procedure(Index: LongInt; Name, Hwid, IP: PChar; AddSeconds: LongInt); cdecl;
  TPlain = procedure; cdecl;
  TRunCmd = function(Slot: LongInt; Cmd, Params: PChar; IsAdmin: Boolean; Who: PChar): LongInt; cdecl;
  TMayRun = function(Slot: LongInt; Cmd: PChar): Boolean; cdecl;
  TConfirmed = procedure(Slot: LongInt; Steam: PChar); cdecl;
  TSlotFlag = function(Slot: LongInt): Boolean; cdecl;
  TSlotCount = function(Slot: LongInt): LongInt; cdecl;
  TSlotLine = function(Slot, Index: LongInt): PChar; cdecl;
  TSelect = procedure(Slot: LongInt); cdecl;

const
  { ten accounts more than a page holds, for the pages of a list }
  CROWD = 25;

var
  Lib, Zitro: TLibHandle;
  LoadIni: TLoadIni;
  StartLoad, WebCommands: TPathProc;
  LoadDone, LoadFailed: TFlag;
  NoticeLine: TText;
  Login: TLogin;
  VisitNote: TVisitNote;
  Cleanup: TPlain;
  RunCmd: TRunCmd;
  MayRun: TMayRun;
  Confirmed: TConfirmed;
  SlotBusy, StartedTask, TaskDone: TSlotFlag;
  OutCount: TSlotCount;
  OutLine: TSlotLine;
  RenderRes: TSelect;
  Box: string;
  Failed, Asked, i: Integer;

procedure Check(const What: string; Ok: Boolean);
begin
  if Ok then WriteLn('[ OK ] ', What) else begin WriteLn('[FAIL] ', What); Inc(Failed); end;
end;

function Bind(const Name: string): Pointer;
begin
  Result := GetProcedureAddress(Lib, Name);
  if Result = nil then begin WriteLn('[FAIL] the library has no ', Name); Halt(1); end;
end;

function ReadText(const Path: string): string;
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

procedure WriteText(const Path, Text: string);
var
  F: TFileStream;
begin
  F := TFileStream.Create(Path, fmCreate);
  try
    if Text <> '' then F.WriteBuffer(Text[1], Length(Text));
  finally F.Free; end;
end;

{ the settings, and the state after them: the first call writes the list or takes it away }
procedure Settings(Level: Integer; const More: string);
begin
  WriteText('afwebcmd.ini', '[MySQL]' + LineEnding + 'MysqlCodepage = 1250' + LineEnding + '[Commands]' + LineEnding +
    'CommandCooldownSeconds = 30' + LineEnding + 'HeavyCooldownSeconds = 0' + LineEnding + 'MaxListsPerSecond = 50' + LineEnding +
    More + '[Website]' + LineEnding + 'WebCommands = ' + IntToStr(Level) + LineEnding);
  LoadIni(PChar(ExpandFileName('afwebcmd.ini')));
  Sleep(300);
  WebCommands(PChar(Box));
end;

{ a request as the worker writes it; its number. Page: the page of its list, 0 = none is named }
function Ask(const Who, Text: string; Admin: Boolean = False; Viewer: Integer = 0; Age: Integer = 0;
  Page: Integer = 0): string;
var
  L, P: string;
begin
  P := '';
  if Page > 0 then P := IntToStr(Page) + #10;
  Inc(Asked);
  Result := IntToHex(Asked, 32);
  Result := LowerCase(Result);
  if Admin then L := 'admin' else L := 'player';
  WriteText(Box + 'webcmd-' + Result + '.txt', '1'#10 + L + #10 + IntToStr(DateTimeToUnix(LocalTimeToUniversal(Now)) - Age) + #10 +
    IntToStr(Viewer) + #10 + Who + #10 + 'Tester'#10 + Text + #10 + P);
end;

{ the answer to a request, nil when none comes within Seconds }
function Answer(const Id: string; Seconds: Integer = 6): TJSONObject;
var
  T: Integer;
  Path: string;
  D: TJSONData;
begin
  Result := nil;
  Path := Box + 'webcmd-' + Id + '.ans';
  for T := 1 to Seconds * 50 do
  begin
    WebCommands(PChar(Box));
    NoticeLine();
    if FileExists(Path) then
    begin
      D := GetJSON(ReadText(Path));
      DeleteFile(Path);
      if D is TJSONObject then Result := TJSONObject(D) else D.Free;
      Exit;
    end;
    Sleep(20);
  end;
end;

{ the answer as one text: state, page/pages, the lines }
function Said(const Id: string): string;
var
  A: TJSONObject;
  k: Integer;
begin
  A := Answer(Id);
  if A = nil then Exit('(no answer)');
  try
    Result := A.Strings['state'] + ' ' + IntToStr(A.Integers['page']) + '/' + IntToStr(A.Integers['pages']);
    for k := 0 to A.Arrays['lines'].Count - 1 do
      Result := Result + #10 + A.Arrays['lines'].Arrays[k].Strings[1];
  finally A.Free; end;
end;

function Has(const Text, Part: string): Boolean;
begin
  Result := Pos(Part, Text) > 0;
end;

{ the answer holds Part; what it was when it does not }
procedure Expect(const What, Text, Part: string);
begin
  Check(What, Has(Text, Part));
  if not Has(Text, Part) then WriteLn('       ', Copy(StringReplace(Text, #10, ' | ', [rfReplaceAll]), 1, 300));
end;

{ an answer without how long its search took }
function Timeless(const Text: string): string;
var
  q: Integer;
begin
  Result := Text;
  q := Pos(' rows in ', Result);
  if q > 0 then Delete(Result, q + 9, Pos(' s', Copy(Result, q + 9, MaxInt)));
end;

{ two answers are the same; both when they are not }
procedure Same(const What, A, B: string);
begin
  Check(What, Timeless(A) = Timeless(B));
  if Timeless(A) <> Timeless(B) then
  begin
    WriteLn('       ', Copy(StringReplace(A, #10, ' | ', [rfReplaceAll]), 1, 400));
    WriteLn('       ', Copy(StringReplace(B, #10, ' | ', [rfReplaceAll]), 1, 400));
  end;
end;

{ the kinds of a command in webcmd.json ("q", "qa", "a", "x"), '' when it is not there; Usage of the last one }
function Kinds(const Name: string; out Usage: string): string;
var
  O: TJSONObject;
  Row: TJSONObject;
  k, n: Integer;
begin
  Result := '';
  Usage := '';
  O := TJSONObject(GetJSON(ReadText(Box + 'webcmd.json')));
  try
    for k := 0 to O.Arrays['commands'].Count - 1 do
    begin
      Row := O.Arrays['commands'].Objects[k];
      for n := 0 to Row.Arrays['n'].Count - 1 do
        if Row.Arrays['n'].Strings[n] = Name then
        begin
          Result := Result + Row.Strings['k'];
          Usage := Row.Strings['u'];
        end;
    end;
  finally O.Free; end;
end;

procedure TheList;
var
  O: TJSONObject;
  U, Wrong: string;
  Names, Ids: TStringList;
  k, n: Integer;
begin
  Settings(2, '[PlayerCommands]' + LineEnding + 'PlayerVisits = self' + LineEnding + 'PlayerSearch = off' + LineEnding);
  Check('webcmd.json is written', FileExists(Box + 'webcmd.json'));
  O := TJSONObject(GetJSON(ReadText(Box + 'webcmd.json')));
  try
    Check('it says whose it is and how far it goes', (O.Integers['v'] = 1) and (O.Strings['script'] = 'af') and (O.Integers['level'] = 2));
    { every name in it is a command: none is unknown (each asked by somebody else, so they run side by side) }
    Names := TStringList.Create;
    Ids := TStringList.Create;
    for k := 0 to O.Arrays['commands'].Count - 1 do
      for n := 0 to O.Arrays['commands'].Objects[k].Arrays['n'].Count - 1 do
      begin
        Names.Add(O.Arrays['commands'].Objects[k].Arrays['n'].Strings[n]);
        Ids.Add(Ask('list' + IntToStr(Names.Count), '/' + Names[Names.Count - 1], True));
      end;
    Wrong := '';
    for k := 0 to Names.Count - 1 do
    begin
      U := Copy(Said(Ids[k]), 1, 7);
      if (U = 'unknown') or (U = '(no ans') then Wrong := Wrong + ' ' + Names[k];
    end;
    Check(Format('every one of the %d names is a command', [Names.Count]) + Wrong, (Wrong = '') and (Names.Count > 40));
    Names.Free;
    Ids.Free;
  finally O.Free; end;
  Check('a command about oneself is a player''s, the whole of it an admin''s', (Kinds('visits', U) = 'qa') and (U = 'visits [name/#id] [range]'));
  Check('a search is an admin''s while PlayerSearch is off', Kinds('af_search', U) = 'a');
  Check('the short form of a name is listed as well', Kinds('afsearch', U) = 'a');
  Check('the removal of an account belongs to the console', Kinds('af_forget', U) = 'x');
  { 2.7.1: "/af help", the words of a sort and of a time, a page of a list }
  Check('/af is the help as well', (Kinds('af', U) = 'q') and (U = 'af_help [command]'));
  U := ReadText(Box + 'webcmd.json');
  Check('the words of a time and of a sort stand in it', Has(U, '"range":["today","yesterday","7d","30d","all"]') and
    Has(U, '"sort":["id","count","time","latest","first"]') and Has(U, '"accounts":["id","name",') and
    Has(U, '"u":"listprofiles [sort] [asc|desc]"') and Has(U, '"s":"accounts"') and Has(U, '"s":"sort"'));
  Check('a request may name a page', Has(U, '"paging":true'));
  Settings(1, '[PlayerCommands]' + LineEnding + 'PlayerVisits = all' + LineEnding);
  Check('WebCommands = 1: nothing of the admins', (Kinds('visits', U) = 'q') and (U = 'visits [name/#id] [range]') and (Kinds('storage', U) = ''));
end;

procedure TheStates;
var
  Id: string;
begin
  Check('an admin''s command with WebCommands = 1', Copy(Said(Ask('boss', '/online', True)), 1, 5) = 'admin');
  Settings(0, '');
  Check('WebCommands = 0 takes the list away', not FileExists(Box + 'webcmd.json'));
  Check('and answers nothing', Copy(Said(Ask('p1', '!af_help')), 1, 3) = 'off');
  Settings(2, '');
  Check('a name nobody knows', Copy(Said(Ask('p1', '!nothing')), 1, 7) = 'unknown');
  Check('the removal of an account only in the console', Copy(Said(Ask('boss', '/af_forget #1', True)), 1, 5) = 'panel');
  Check('an old copy of the database only in the console', Copy(Said(Ask('boss', '/storage restore x.dat', True)), 1, 5) = 'panel');
  Check('the same behind /af', (Copy(Said(Ask('boss', '/af storage restore x.dat', True)), 1, 5) = 'panel') and
    (Copy(Said(Ask('boss', '/af forget #1', True)), 1, 5) = 'panel') and
    (Copy(Said(Ask('p1', '!af forget #1')), 1, 5) = 'admin'));
  Check('a player hears that a search is an admin''s', Has(Said(Ask('p1', '/af_search a')), 'admins'));
  Id := 'ffffffffffffffffffffffffffffffff';
  WriteText(Box + 'webcmd-' + Id + '.txt', 'no request');
  Check('a broken file', Copy(Said(Id), 1, 6) = 'failed');
  Id := Ask('p1', '!af_help', False, 0, 600);
  Check('an old request is thrown away', (Answer(Id, 1) = nil) and not FileExists(Box + 'webcmd-' + Id + '.txt'));
end;

procedure TheAnswers;
var
  A: TJSONObject;
  First, Second, Other, S: string;
  Ids: array[1..12] of string;
  k, n: Integer;
begin
  A := Answer(Ask('p1', '!af_help'));
  Check('the help has its lines with their colours', (A <> nil) and (A.Strings['state'] = 'ok') and (A.Strings['cmd'] = 'af_help') and
    (A.Arrays['lines'].Count > 10) and (Length(A.Arrays['lines'].Arrays[0].Strings[0]) = 6));
  A.Free;
  S := Said(Ask('p1', '!af_help visits'));
  Check('a player''s ! stands in the answer', Has(S, '!visits'));
  { the pause between two commands is the website''s: the second one of the same person goes at once }
  Check('no pause of the game between two commands', Has(Said(Ask('p1', '!af_help')), 'AntiFake'));

  First := Said(Ask('boss', '/af_search tlum', True));
  Check('a search of an admin, page 1', Copy(First, 1, 6) = 'ok 1/3');
  Other := Said(Ask('other', '/af_next', True));
  Check('somebody else has no list to go on in', Copy(Other, 1, 6) = 'ok 0/0');
  Second := Said(Ask('boss', '/af_next', True));
  Check('/af_next goes on in the list of the one who asked', (Copy(Second, 1, 6) = 'ok 2/3') and (Second <> First));
  Check('the same person asking as a player has no list', Copy(Said(Ask('boss', '!af_next')), 1, 6) = 'ok 0/0');

  { 2.7.1: any page at once, with what the list shows over it }
  S := Said(Ask('boss', '/af_search tlum', True, 0, 0, 3));
  Check('page 3 at once', (Copy(S, 1, 6) = 'ok 3/3') and Has(S, 'Accounts with "tlum" in their name (page 3/3)'));
  Same('the page before goes on from there', Said(Ask('boss', '/af_prev', True)), Second);
  Same('a page past the end is the last one', Said(Ask('boss', '/af_search tlum', True, 0, 0, 99)), S);
  Same('without a page the first one', Said(Ask('boss', '/af search tlum', True)), First);
  S := Said(Ask('boss', '/af help', True));
  Check('/af help of an admin tells the commands of the admins', Has(S, '/af_pair') and (S = Said(Ask('boss', '/af_help', True))));
  S := Said(Ask('p1', '!af help'));
  Check('that of a player does not', Has(S, 'AntiFake') and not Has(S, 'af_pair'));
  Expect('/af with a word that is no command', Said(Ask('boss', '/af nothing', True)), 'No AntiFake command nothing');
  Same('/af with the name of a command', Said(Ask('boss', '/af checkp n Anna', True)), Said(Ask('boss', '/checkp n Anna', True)));

  { a comparison that finds nobody tells what was compared; an account where a value belongs is compared }
  S := Said(Ask('boss', '/checkp h Anna', True));
  Expect('/checkp names the account', S, 'Accounts that share a computer with #');
  Expect('and says how much it compared', Said(Ask('boss', '/checkp n Anna', True)), 'has used 1 name, and no other account has it.');
  Expect('with the way on', Said(Ask('boss', '/checkp n Anna', True)), '/privacyall n #');
  First := Copy(S, Pos('#', S), 12);
  First := Copy(First, 1, Pos(' ', First) - 1);
  Same('/checkd with an account does the same', Said(Ask('boss', '/checkd h ' + First, True)), S);
  Expect('/checkd that finds nobody', Said(Ask('boss', '/checkd h nothing', True)), 'No account has it.');
  Expect('and names /checkp', Said(Ask('boss', '/checkd h nothing', True)), '/checkp h <name/#id>');
  Expect('what was said before the search is not lost', Said(Ask('boss', '/checkp h "#99"', True)), 'No account found');

  Expect('their own account, by the computer', Said(Ask('anna', '!mystatus', False, 11)), 'Anna');
  Expect('a Steam account of their computer is not theirs', Said(Ask('dorota', '!mystatus', False, 14)), 'no account of yours');
  Expect('their own account, by the SteamID', Said(Ask('basia', '!mystatus', False, 12)), 'Basia');
  Expect('somebody who never played here', Said(Ask('celina', '!mystatus', False, 13)), 'no account of yours');
  Expect('somebody without an account of the game', Said(Ask('nobody', '!mystatus')), 'no account of yours');
  Expect('the visits of one''s own', Said(Ask('anna', '!visits', False, 11)), '10.9.0.1');
  Expect('about somebody else a player asks in vain', Said(Ask('anna', '!visits #1', False, 11)), 'only about yourself');

  { more people at once than there are slots: the rest waits for its turn }
  for k := 1 to High(Ids) do Ids[k] := Ask('crowd' + IntToStr(k), '/af_search tlum0' + IntToStr(k mod 9), True);
  n := 0;
  for k := 1 to High(Ids) do if Copy(Said(Ids[k]), 1, 3) = 'ok ' then Inc(n);
  Check(Format('twelve people at once (%d answers)', [n]), n = High(Ids));
  Check('the database is written when an admin asks', Has(Said(Ask('boss', '/storage save', True)), 'Writing'));
end;

{ [Rights] (2.8.0): commands of the admins for people who are no admins of the server, by the SteamID Steam has confirmed - as
  ZitroStats says (afzitro) and as settings.ini names them }
procedure TheRights;
const
  ALL_OF_IT = '[Rights]'#10 + 'Admins = STEAM_0:0:3500001, nobody'#10 +
    'Moderators = https://steamcommunity.com/profiles/76561197967265731/ [U:1:7000004]'#10 +
    'CommandsOfModerators = /whofrom, multi'#10;
var
  S: string;

  { a / command of a player as the script hands it over; "!" in front: typed in the chat. Its lines and the table of its search }
  function Run(Slot: Integer; const C, P: string): string;
  var
    T: Integer;

    procedure Take;
    var
      k: Integer;
    begin
      T := 0;
      while (T < 500) and SlotBusy(Slot) do begin Sleep(10); Inc(T); end;
      for k := 0 to OutCount(Slot) - 1 do Result := Result + string(OutLine(Slot, k)) + #10;
    end;

  begin
    Result := '';
    if RunCmd(Slot, PChar(C), PChar(P), False, PChar('Tester')) = 0 then Exit;
    Take;
    if not StartedTask(Slot) then Exit;
    T := 0;
    while (T < 500) and not TaskDone(Slot) do begin Sleep(10); Inc(T); end;
    RenderRes(Slot);
    Take;
  end;

  function May(Slot: Integer; const Yes, No: string): Boolean;
  var
    W: TStringList;
    k: Integer;
  begin
    Result := True;
    W := TStringList.Create;
    try
      W.Delimiter := ' ';
      W.DelimitedText := Yes;
      for k := 0 to W.Count - 1 do
        if not MayRun(Slot, PChar(W[k])) then begin Result := False; WriteLn('        not: ', W[k]); end;
      W.DelimitedText := No;
      for k := 0 to W.Count - 1 do
        if MayRun(Slot, PChar(W[k])) then begin Result := False; WriteLn('        given: ', W[k]); end;
    finally W.Free; end;
  end;

begin
  Settings(2, '');
  Check('a player gets none of the admins'' commands', May(4, '', 'searchall storage af af_help af_next login visits') and
    Has(Run(4, 'searchall', 'tlum'), 'for admins on this server'));
  Check('ZitroStats gives two of them: by every name and form', May(5, 'searchall multi multiaccounts multip multiid af af_help',
    'storage af_search privacy af_forget login af_next'));
  S := Run(5, 'searchall', 'tlum');
  { which of the forty stand on the first page depends on who came last, and all of them came within a moment }
  if not Has(S, 'Tlum') then WriteLn(S);
  Check('it runs as an admin''s', Has(S, 'Tlum') and not Has(S, 'for admins on this server'));
  Check('and so do the pages of its list', May(5, 'af_next af_page', '') and Has(Run(5, 'af_next', ''), 'Tlum'));
  Check('"/af searchall" too', Has(Run(5, 'af', 'searchall tlum01'), 'Tlum01'));
  Check('another one is refused', Has(Run(5, 'storage', ''), 'for admins on this server'));
  S := Run(5, 'af_help', '');
  Check('the help lists those the player has', Has(S, '/searchall t*') and Has(S, '/multi strong') and Has(S, 'Admin: who is who') and
    not Has(S, '/privacy k*') and not Has(S, '/storage') and not Has(S, 'Admin: the database') and not Has(S, 'Admin: visits'));
  Run(5, '!mystatus', '');
  Check('a list of a player is none of theirs', May(5, '', 'af_next'));
  Check('the database only by its name', May(6, 'storage afstorage', 'searchall af_forget'));

  Settings(2, ALL_OF_IT);
  Check('[Rights] count for nobody Steam has not confirmed', May(7, '', 'searchall af_help'));
  Confirmed(7, PChar('S7000002'));
  Confirmed(8, PChar('76561197967265731'));
  Confirmed(9, PChar('S7000004'));
  Confirmed(10, PChar('S7000005'));
  Check('STEAM_0:0:3500001: every command but those of the database', May(7, 'searchall privacy checkp visitsp af_help',
    'storage af_forget login'));
  Check('the address of a profile: the named ones, by any of their names', May(8, 'visitsof whofrom multi', 'searchall storage'));
  Check('[U:1:7000004] too', May(9, 'whofrom', 'searchall'));
  Check('and nobody else', May(10, '', 'whofrom multi af_help'));
  Check('an address in full, as for an admin', Has(Run(7, 'privacy', 'i Anna'), '10.9.0.1'));
  Confirmed(7, PChar(''));
  Check('gone with the player', May(7, '', 'searchall af_help af_next'));
  Settings(2, '');
  Check('and with the line of settings.ini', May(8, '', 'whofrom multi'));
end;

begin
  if ParamCount < 2 then
  begin
    WriteLn('Usage: afwebcmd <antifake library> <the stand-in of the ZitroStats library>');
    Halt(2);
  end;
  Failed := 0;
  Asked := 0;
  Box := ExpandFileName('box') + PathDelim;
  ForceDirectories(Box);
  { loaded as the server loads it: AntiFake finds it among the libraries of the process }
  Zitro := LoadLibrary(ExpandFileName(ParamStr(2)));
  Lib := LoadLibrary(ExpandFileName(ParamStr(1)));
  if (Zitro = NilHandle) or (Lib = NilHandle) then begin WriteLn('[FAIL] the libraries do not load'); Halt(1); end;
  LoadIni := TLoadIni(Bind('Load_Settings'));
  StartLoad := TPathProc(Bind('Start_Load_Binary'));
  WebCommands := TPathProc(Bind('Web_Commands'));
  LoadDone := TFlag(Bind('Is_Load_Complete'));
  LoadFailed := TFlag(Bind('Is_Load_Error'));
  NoticeLine := TText(Bind('Notice_Line'));
  Login := TLogin(Bind('Login_Player'));
  VisitNote := TVisitNote(Bind('Visit_Note'));
  Cleanup := TPlain(Bind('Cleanup'));
  RunCmd := TRunCmd(Bind('Run_Command'));
  MayRun := TMayRun(Bind('May_Run'));
  Confirmed := TConfirmed(Bind('Steam_Confirmed'));
  SlotBusy := TSlotFlag(Bind('Command_Busy'));
  StartedTask := TSlotFlag(Bind('Command_Started_Task'));
  TaskDone := TSlotFlag(Bind('Is_Task_Complete'));
  OutCount := TSlotCount(Bind('Out_Count'));
  OutLine := TSlotLine(Bind('Out_Line'));
  RenderRes := TSelect(Bind('Render_Result'));

  Settings(2, '');
  StartLoad(PChar(ExpandFileName('afwebcmd.dat')));
  i := 0;
  while not LoadDone() and (i < 400) do begin Sleep(25); Inc(i); end;
  Check('an empty database', LoadDone() and not LoadFailed());
  Login(PChar('Basia'), PChar('S7000002'), PChar('HWWEB00000000001'), PChar('10.9.0.2'), True);
  i := Login(PChar('Anna'), PChar(''), PChar('HWWEB00000000002'), PChar('10.9.0.1'), True);
  VisitNote(i, PChar('Anna'), PChar('HWWEB00000000002'), PChar('10.9.0.1'), 600);
  for i := 1 to CROWD do
    Login(PChar(Format('Tlum%.2d', [i])), PChar('S71000' + IntToStr(100 + i)), PChar(Format('HWCROWD0000000%.2d', [i])),
      PChar('10.8.0.' + IntToStr(i)), True);

  TheList;
  TheStates;
  TheAnswers;
  TheRights;
  Cleanup();
  FreeLibrary(Lib);
  if Failed > 0 then begin WriteLn(Failed, ' FAILED'); Halt(1); end;
  WriteLn('The commands of the website OK');
end.
