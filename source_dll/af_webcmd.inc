{ ---------------------------------------------------------------------------------------
  AntiFake Extended - the commands typed in the chat of a website ([Website] WebCommands).

  The website of ZitroStats (7.30.0 and later) hands a command typed in its chat to its worker beside the game
  server (tools/map_rotation.py). webcmd.json in the folder of the script tells which commands there are; the
  worker leaves webcmd-<id>.txt there and takes webcmd-<id>.ans back. No database and nothing else of the website
  is needed, and nobody reaches these files over the network.

  Whoever asks has a slot of their own after the console's and keeps it until somebody else needs it, so /af_next
  goes on in their last list. Everything else is the way of a command in the game: RunCommandOn holds the rights
  and the pauses, a worker answers, and the table of a search is drawn when it is done.

  webcmd-<id>.txt, a line each: 1; admin or player; the time; the account in ZitroStats (0 = none); the key the
  website knows the person by; the name for the log; the command as it was typed (UTF-8).
  --------------------------------------------------------------------------------------- }

const
  { how often the folder is looked at, the files taken at once, and how long a command may take: the worker
    waits 12 seconds }
  WEB_CMD_MS = 250;
  WEB_CMD_FILES = 16;
  WEB_CMD_GIVEN_UP_MS = 10000;

type
  TWebAsker = record
    Key: string;          { whose slot it is: the key of the person and how they asked; '' = nobody's yet }
    Name: string;
    Viewer: Integer;      { their account in ZitroStats }
    Id: string;           { the request that is being answered, '' = none }
    Cmd: string;
    Started, Used: QWord;
  end;

var
  { the game thread alone writes here, and nothing of a slot changes while its command runs }
  WebAskers: array[WEB_SLOT..MAX_SLOTS] of TWebAsker;
  WebCmdNext: QWord = 0;
  WebListText: string = '';   { what webcmd.json holds; '-' = there is none }

{ the account of who asks: ZitroStats names the SteamID and the computer of the account they use on the website,
  and the account here is found by them. On the worker of the command. }
procedure WebOwnAccount(Slot: Integer);
type
  TAccountCopy = function(Id: LongInt; Buf: PChar; Size: LongInt): LongInt; cdecl;
var
  Path, S, Name, Steam: string;
  H: TLibHandle;
  F: TAccountCopy;
  Buf: array[0..511] of Char;
  n, q, Acc: Integer;
begin
  Acc := -1;
  Name := WebAskers[Slot].Name;
  n := 0;
  if WebAskers[Slot].Viewer > 0 then
  begin
    Path := ZitroLibraryPath;
    if Path <> '' then
    begin
      H := LoadLibrary(Path);
      if H <> NilHandle then
      try
        F := TAccountCopy(GetProcedureAddress(H, 'ZS_API_Account_Copy'));
        if Assigned(F) then n := F(WebAskers[Slot].Viewer, @Buf[0], SizeOf(Buf));
      finally
        UnloadLibrary(H);
      end;
    end;
  end;
  if n > 0 then
  begin
    { name, tab, SteamID, tab, computer }
    SetString(S, PChar(@Buf[0]), n);
    q := Pos(#9, S);
    if q > 0 then
    begin
      Name := Copy(S, 1, q - 1);
      Delete(S, 1, q);
      q := Pos(#9, S + #9);
      Steam := Trim(Copy(S, 1, q - 1));
      if Steam = '0' then Steam := '';
      Delete(S, 1, q);
      q := Pos(#9, S + #9);
      Acc := AccountOfPlayer(Name, Steam, Trim(Copy(S, 1, q - 1)), True);
    end;
  end;
  { whose slot it is, without being in the game (OnlineHere stays as it is: False) }
  EnterCriticalSection(OnlineCS);
  try
    OnlineProfile[Slot] := Acc;
    OnlineName[Slot] := Name;
  finally LeaveCriticalSection(OnlineCS); end;
end;

{ ---------------- the list of the commands ---------------- }

{ What a website may offer, by the settings: a player's commands (q: the answer is for the one who asks) and with
  WebCommands = 2 those of the admins (a), a row for each command: its names as they are typed, its use, what it
  answers. The removal of an account asks for its code in the game or in the console (x). }
function WebCommandList: string;
var
  k, n: Integer;
  W: TStringList;
  First, Names, Topic, Args, What: string;
  Mine: Boolean;

  procedure Row(Kind: Char; const RowArgs, RowWhat: string);
  begin
    if Result <> '' then Result := Result + ',';
    Result := Result + '{"n":[' + Names + '],"u":' + AfJsonStr(Trim(TypedName(First) + ' ' + RowArgs)) + ',"w":' +
      AfJsonStr(RowWhat) + ',"t":"' + Topic + '","k":"' + Kind + '"}';
  end;

  procedure Add(const Name: string);
  begin
    if Names <> '' then Names := Names + ',';
    Names := Names + '"' + Name + '"';
  end;

begin
  Result := '';
  W := TStringList.Create;
  try
    for k := 0 to High(COMMAND_HELP) do
    begin
      SplitWords(COMMAND_HELP[k].Names, W);
      First := W[0];
      { the places come from the lookups of the addresses }
      if not Settings.GeoEnabled and (Pos(' ' + First + ' ', ' locate locateall showlocate geosearch ') > 0) then
        Continue;
      Names := '';
      for n := 0 to W.Count - 1 do
      begin
        Add(TypedName(W[n]));
        if Copy(TypedName(W[n]), 1, 3) = 'af_' then Add(StringReplace(TypedName(W[n]), '_', '', []));
      end;
      if (First = 'next') or (First = 'prev') or (First = 'page') then Topic := 'page' else Topic := 'antifake';
      Mine := ScopeOfCommand(First) > Ord(NeedsFullScope(First));
      Args := COMMAND_HELP[k].Args;
      What := COMMAND_HELP[k].What;
      if Mine and (ScopeOfCommand(First) = 1) then
      begin
        Args := COMMAND_HELP[k].OwnArgs;
        if COMMAND_HELP[k].OwnWhat <> '' then What := COMMAND_HELP[k].OwnWhat;
      end;
      if Mine then Row('q', Args, What);
      if (Settings.WebCommands > 1) and (not Mine or (Args <> COMMAND_HELP[k].Args)) then
        if First = 'af_forget' then Row('x', COMMAND_HELP[k].Args, COMMAND_HELP[k].What)
        else Row('a', COMMAND_HELP[k].Args, COMMAND_HELP[k].What);
    end;
  finally W.Free; end;
  Result := '{"v":1,"script":"af","level":' + IntToStr(Settings.WebCommands) + ',"version":"' + AF_VERSION +
    '","commands":[' + Result + ']}';
end;

{ A small file for the worker beside the server: written whole under another name first, and readable by the user of
  the server alone (an answer may hold addresses). Nothing waits for the disk: this runs on the game thread. }
function WebWriteFile(const Path, Text: string): Boolean;
var
  F: TFileStream;
begin
  Result := False;
  try
    F := TFileStream.Create(Path + '.tmp', fmCreate, 384);
    try
      if Text <> '' then F.WriteBuffer(Text[1], Length(Text));
    finally F.Free; end;
    {$IFDEF WINDOWS}
    Result := AfMoveFileEx(PWideChar(UnicodeString(Path + '.tmp')), PWideChar(UnicodeString(Path)), 1);
    {$ELSE}
    Result := FpRename(PChar(Path + '.tmp'), PChar(Path)) = 0;
    {$ENDIF}
    if not Result then DeleteFile(Path + '.tmp');
  except
    Result := False;
  end;
end;

{ ---------------- the answers ---------------- }

{ State: ok with the lines of the slot, or what kept the command from running: off, admin, panel, unknown, timeout }
procedure WebAnswer(const Folder, Id, State, Cmd: string; Slot: Integer);
var
  S: string;
  k, Page, Pages: Integer;
  Cut: Boolean;
begin
  S := '';
  Page := 0;
  Pages := 0;
  Cut := False;
  if Slot > 0 then
  begin
    EnterCriticalSection(OutCS);
    try
      Cut := Outp[Slot].Cut;
      for k := 0 to Outp[Slot].Lines.Count - 1 do
      begin
        if k > 0 then S := S + ',';
        S := S + '["' + LowerCase(IntToHex(PtrInt(Outp[Slot].Lines.Objects[k]) and $FFFFFF, 6)) + '",' +
          AfJsonStr(Outp[Slot].Lines[k]) + ']';
      end;
    finally LeaveCriticalSection(OutCS); end;
    OutClear(Slot);
    if ViewPages[Slot] > 0 then
    begin
      Page := ViewPage[Slot];
      Pages := ViewPages[Slot];
    end;
  end;
  WebWriteFile(Folder + 'webcmd-' + Id + '.ans', '{"v":1,"state":"' + State + '","cmd":' + AfJsonStr(Cmd) +
    ',"page":' + IntToStr(Page) + ',"pages":' + IntToStr(Pages) + ',"who":[],"cut":' +
    BoolToStr(Cut, 'true', 'false') + ',"lines":[' + S + ']}' + #10);
end;

{ the command of a slot, looked at again: its lines are given out, a finished search is drawn, and one that takes
  too long is given up as the script does it }
procedure WebCollect(const Folder: string; Slot: Integer);
begin
  if WebAskers[Slot].Id = '' then Exit;
  if not Command_Busy(Slot) then
  begin
    if not Command_Started_Task(Slot) then
    begin
      WebAnswer(Folder, WebAskers[Slot].Id, 'ok', WebAskers[Slot].Cmd, Slot);
      WebAskers[Slot].Id := '';
      Exit;
    end;
    if Is_Task_Complete(Slot) then
    begin
      Render_Result(Slot);
      Exit;
    end;
  end;
  if GetTickCount64 - WebAskers[Slot].Started < WEB_CMD_GIVEN_UP_MS then Exit;
  Clear_Task_Result(Slot);
  WebAnswer(Folder, WebAskers[Slot].Id, 'timeout', WebAskers[Slot].Cmd, 0);
  WebAskers[Slot].Id := '';
end;

{ ---------------- the requests ---------------- }

function WebSlotFree(Slot: Integer): Boolean;
begin
  Result := (WebAskers[Slot].Id = '') and not Command_Busy(Slot);
end;

{ The slot of a person: the one they had, else the one used longest ago, with nothing left of the one before;
  0 = theirs is busy, or all of them }
function WebSlotFor(const Key: string): Integer;
var
  s: Integer;
begin
  Result := 0;
  for s := WEB_SLOT to MAX_SLOTS do
    if WebAskers[s].Key = Key then
    begin
      if WebSlotFree(s) then Result := s;
      Exit;
    end;
  for s := WEB_SLOT to MAX_SLOTS do
    if WebSlotFree(s) then
      if (Result = 0) or (WebAskers[s].Used < WebAskers[Result].Used) then Result := s;
  if Result = 0 then Exit;
  Clear_Task_Result(Result);
  Clear_Online(Result);
  WebAskers[Result].Key := Key;
end;

{ One request. It stays where it is while the slot of the person is busy, and goes away before its command runs, so
  none runs twice; one older than a minute (nobody was here to take it) is thrown away. }
procedure WebTake(const Folder, FileName: string);
var
  L: TStringList;
  Admin: Boolean;
  Slot, q: Integer;
  Id, Line, Cmd, Bare, Params, State: string;
  Text: AnsiString;
begin
  { webcmd-<id>.txt }
  Id := Copy(FileName, 8, Length(FileName) - 11);
  L := TStringList.Create;
  try
    if AfReadFileBytes(Folder + FileName, Text, 4096) then L.Text := Text;
    if (L.Count < 7) or (L[0] <> '1') then
    begin
      if DeleteFile(Folder + FileName) then WebAnswer(Folder, Id, 'failed', '', 0);
      Exit;
    end;
    if Abs(DateTimeToUnix(NowUtc) - StrToInt64Def(L[2], 0)) > 60 then
    begin
      DeleteFile(Folder + FileName);
      Exit;
    end;
    Admin := L[1] = 'admin';
    Line := Trim(Utf8ToCodepage(L[6], Settings.MysqlCodepage));
    q := Pos(' ', Line + ' ');
    Cmd := LowerCase(Copy(Line, 1, q - 1));
    Params := Trim(Copy(Line, q + 1, Length(Line)));
    { "/visits" comes to RunCommandOn without its sign, "!visits" with it, as from the game }
    if Copy(Cmd, 1, 1) = '/' then Delete(Cmd, 1, 1);
    Bare := Cmd;
    if Copy(Bare, 1, 1) = '!' then Delete(Bare, 1, 1);
    State := '';
    if Settings.WebCommands < 1 then State := 'off'
    else if Admin and (Settings.WebCommands < 2) then State := 'admin'
    { what removes an account or puts an old copy back is done in the game or in the console }
    else if (InternalName(Bare) = 'af_forget') or (((Bare = 'storage') or (Bare = 'afstorage')) and
      (Pos('restore', LowerCase(Params)) = 1)) then State := BoolToStr(Admin, 'panel', 'admin');
    if State <> '' then
    begin
      if DeleteFile(Folder + FileName) then WebAnswer(Folder, Id, State, Bare, 0);
      Exit;
    end;
    Slot := WebSlotFor(Copy(L[4], 1, 64) + BoolToStr(Admin, ' admin', ' player'));
    if Slot = 0 then Exit;
    if not DeleteFile(Folder + FileName) then Exit;
    WebAskers[Slot].Name := Copy(Trim(Utf8ToCodepage(L[5], Settings.MysqlCodepage)), 1, 40);
    WebAskers[Slot].Viewer := StrToIntDef(L[3], 0);
    WebAskers[Slot].Cmd := Bare;
    WebAskers[Slot].Started := GetTickCount64;
    WebAskers[Slot].Used := WebAskers[Slot].Started;
    ViewPages[Slot] := 0;
    Line := LowerCase(Params);
    if Admin and ((Bare = 'storage') or (Bare = 'afstorage')) and ((Line = 'save') or (Line = 'now')) then
    begin
      { in the game the script writes the file (StartStorageSave); Notice_Line does it here }
      OutClear(Slot);
      if LoadFailed or LoadInProgress then
        Say(Slot, CLR_WARN, 'The database is not read, so nothing is written.')
      else if SaveInProgress or SaveWanted then
        Say(Slot, CLR_WARN, 'The database is being written already.')
      else
      begin
        SaveWanted := True;
        LogEvent(WebAskers[Slot].Name + ' (website): /storage save');
        Say(Slot, Settings.ColGood, 'Writing the whole database now.');
      end;
      WebAnswer(Folder, Id, 'ok', Bare, Slot);
      Exit;
    end;
    q := Run_Command(Slot, PChar(Cmd), PChar(Params), Admin, PChar(WebAskers[Slot].Name + ' (website)'));
    if q = CMD_TASK then WebAskers[Slot].Id := Id
    else if q = CMD_UNKNOWN then WebAnswer(Folder, Id, 'unknown', Bare, 0)
    else WebAnswer(Folder, Id, 'ok', Bare, Slot);
  finally L.Free; end;
end;

{ The script calls it ten times a second with its folder: what is ready is given out, and four times a second the
  folder is looked at }
procedure Web_Commands(Folder: PChar); cdecl;
var
  Dir, List: string;
  Files: TStringList;
  Info: TSearchRec;
  k: Integer;
begin
  try
    if ShuttingDown then Exit;
    Dir := string(Folder);
    for k := WEB_SLOT to MAX_SLOTS do WebCollect(Dir, k);
    if GetTickCount64 < WebCmdNext then Exit;
    WebCmdNext := GetTickCount64 + WEB_CMD_MS;
    if Settings.WebCommands > 0 then List := WebCommandList else List := '-';
    if List <> WebListText then
      if List = '-' then
      begin
        DeleteFile(Dir + 'webcmd.json');
        WebListText := List;
      end
      else if WebWriteFile(Dir + 'webcmd.json', List) then WebListText := List;
    Files := TStringList.Create;
    try
      if FindFirst(Dir + 'webcmd-*.txt', faAnyFile, Info) = 0 then
      try
        repeat
          if Info.Attr and faDirectory = 0 then Files.Add(Info.Name);
        until (Files.Count >= WEB_CMD_FILES) or (FindNext(Info) <> 0);
      finally FindClose(Info); end;
      for k := 0 to Files.Count - 1 do WebTake(Dir, Files[k]);
    finally Files.Free; end;
  except
    ExportFailed('Web_Commands');
  end;
end;
