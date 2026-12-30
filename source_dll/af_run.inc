{ ---------------------------------------------------------------------------------------
  AntiFake Extended - the one door the script knocks on.

  Run_Command takes the slot, the word the player typed and its arguments, and either fills
  the slot's line buffer with the answer or starts a search whose answer comes later. The
  script never decides anything: it only prints what it finds in the buffer.
  --------------------------------------------------------------------------------------- }

{ the heavy commands: the ones that read every profile }
function IsHeavyCommand(const Cmd: string): Boolean;
const
  List = ' search searchall smartsearch advancedsearch checkp checkd listprofiles geosearch' +
         ' visitstats visitsof whofrom multi multiaccounts locateall showlocate' +
         ' status statusa mystatus lastvisits lastvisitors ';
begin
  Result := Pos(' ' + Cmd + ' ', List) > 0;
end;

{ Start a search and tell the script the answer comes later; a search of this slot that is still
  running keeps its turn, and the player hears so instead of getting its old answer. The mark for
  the script goes up before the start and comes down only when nothing was started: put up after it,
  it would stay behind a Clear_Task_Result that comes in between, and the next player on the slot
  would wait for nothing. When the one who asked has left, nothing is said: somebody else would read
  it. }
function StartTaskFor(Slot, TaskType, Kind, SortMethod, Target, MaxResults: Integer;
  const Phrase: string; SearchAll, Partial, FFirst, FLast: Boolean): Integer;
var
  Got: Integer;
begin
  Result := CMD_ANSWERED;
  MarkStartedTask(Slot, True);
  try
    Got := StartSearch(Slot, TaskType, Kind, SortMethod, Target, MaxResults, Phrase,
      SearchAll, Partial, FFirst, FLast, CmdGen[Slot]);
  except
    MarkStartedTask(Slot, False);
    raise;
  end;
  if (Got = SEARCH_GONE) or (Got = SEARCH_STOPPING) then MarkStartedTask(Slot, False);
  if Got = SEARCH_STOPPING then
    Say(Slot, CLR_WARN, 'The server is shutting down.')
  else if Got = SEARCH_BUSY then
    Say(Slot, CLR_WARN, 'Your last search is still running; ask again when it has answered.');
  if Got <> SEARCH_STARTED then Exit;
  { how its table is to be drawn goes with this search }
  ViewPage[Slot] := 1;
  BindView(Slot);
  Result := CMD_TASK;
end;

{ True, and the asker hears how a time is said, when the one of a visit list is wrong. Text is the
  time it covers, for the line above the list. }
function VisitRangeBad(Slot: Integer; const Phrase: string; out Text: string): Boolean;
var
  F, T: Double;
begin
  ParseVisitRange(Phrase, F, T, Result);
  Text := VisitRangeText(F, T);
  if Result then SayNoSuchTime(Slot, LastTimeWord(Phrase));
end;

{ ServerWide: /lastvisits and /lastvisitors - the newest visits of everybody, or one row per
  account, at most LastVisitsRows rows. A player named after them gets that player's visits.
  Simple: the list of visitors without addresses and places (!lastvisitors); a player gets no
  filter of it either - which of them came through a VPN is a place too. }
function RunVisits(Slot: Integer; const Params: string; IsAdmin: Boolean;
  Unique, StatsOnly, ServerWide, Simple: Boolean): Integer;
var
  W: TStringList;
  i, Idx, Kind, Sort, TaskType, Rows: Integer;
  Target, Range, Word1, Order, Why: string;
  Masked, Clean, ByCountry: Boolean;
begin
  Result := CMD_ANSWERED;
  Why := '';
  W := TStringList.Create;
  try
    SplitWords(Trim(Params), W);
    Target := '';
    Range := '';
    Masked := False;
    Clean := False;
    ByCountry := False;
    Sort := SORT_LATEST_DOWN;
    Order := 'newest first';
    for i := 0 to W.Count - 1 do
    begin
      Word1 := LowerCase(W[i]);
      if Word1 = 'masked' then Masked := True
      else if Word1 = 'clean' then Clean := True
      else if Word1 = 'bycountry' then ByCountry := True
      else if Word1 = 'byip' then ByCountry := False
      { nothing lists the visits by name: the word is left out, and the range that came before it
        stays ("7d byname") }
      else if Word1 = 'byname' then Continue
      else if Pos('sort:', Word1) = 1 then
      begin
        Delete(Word1, 1, 5);
        Sort := ParseSortWord(Word1);
        if Sort < 0 then
        begin
          Say(Slot, CLR_WARN, 'Not a sort: ' + ShownText(Word1) + '. Use sort: with ' + SORT_WORDS + '.');
          Exit;
        end;
        if Sort = SORT_LATEST_DOWN then Order := 'newest first' else Order := 'sorted by ' + Word1;
      end
      else if IsTimeWord(Word1) then Range := Word1
      else
      begin
        { every other word is a part of the name ("zz two"), and a name in double quotes is one word
          ("all" in quotes is a player) }
        if Target <> '' then Target := Target + ' ';
        Target := Target + W[i];
      end;
    end;
    if VisitRangeBad(Slot, Range, Why) then Exit;
    NextView[Slot].ByFirst := (Sort = SORT_FIRST_UP) or (Sort = SORT_FIRST_DOWN);

    Rows := 0;
    if StatsOnly then
    begin
      if Target <> '' then
      begin
        SayNoSuchTime(Slot, Target);
        Exit;
      end;
      Idx := -1;
      TaskType := TASK_VISIT_STATS;
      Kind := 0;
      SayTitle(Slot, 'The visits of the server by country (' + Why + ')');
    end
    else if ServerWide and (Target = '') then
    begin
      Idx := -1;
      Rows := Settings.LastVisitsRows;
      if Unique then
      begin
        TaskType := TASK_UNIQUE_VISITS;
        Kind := 2;
        if Simple then
        begin
          NextView[Slot].Simple := True;
          if not IsAdmin then
          begin
            Masked := False;
            Clean := False;
          end;
        end;
        SayTitle(Slot, 'Who came to the server, ' + Order + ' (' + Why + '; at most ' + IntToStr(Rows) + ')');
      end
      else
      begin
        TaskType := TASK_VISITS;
        Kind := 0;
        { another order is that of the newest ones: they are chosen first }
        if Sort = SORT_LATEST_DOWN then Order := '' else Order := ', ' + Order;
        SayTitle(Slot, 'The newest visits of the server (' + Why + '; at most ' + IntToStr(Rows) + ')' + Order);
      end;
    end
    else
    begin
      if not TargetOf(Slot, Target, Idx) then
      begin
        SayDaysHint(Slot, Target);
        Exit;
      end;
      if Unique then TaskType := TASK_UNIQUE_VISITS else TaskType := TASK_VISITS;
      if ByCountry then Kind := 1 else Kind := 0;
      Word1 := '';
      if Unique and ByCountry then Word1 := ' by country' else if Unique then Word1 := ' by address';
      SayTitle(Slot, 'Visits of #' + IntToStr(Idx) + ' ' + GetProfileActiveNameSafe(Idx) + Word1 + ', ' + Order +
          ' (' + Why + ')');
    end;
    Result := StartTaskFor(Slot, TaskType, Kind, Sort, Idx, Rows, Range,
      False, False, Masked, Clean);
  finally W.Free; end;
end;

function RunMulti(Slot: Integer; const Params: string): Integer;
var
  Word1, Rest: string;
  Idx, Sort: Integer;
begin
  Result := CMD_ANSWERED;
  Rest := Trim(Params);
  { a word of its own (stats, top, strong, a sort) says what to list; a longer text is a name ("Top
    Gun"), and a name in double quotes is always one ("top") }
  if Pos(' ', Rest) > 0 then Word1 := '' else Word1 := LowerCase(Rest);

  if (Word1 = 'stats') or (Word1 = 'summary') then
  begin
    Say(Slot, CLR_INFO, 'Multi accounts: ' + MultiStatsText);
    Exit;
  end;
  if (Word1 = 'top') or (Word1 = 'topcomputers') or (Word1 = 'toppc') then
  begin
    SayTitle(Slot, 'The computers that the most accounts have played from');
    Result := StartTaskFor(Slot, TASK_MULTI_TOP, 0, SORT_COUNT_DOWN, -1, 0, '',
      False, False, False, False);
    Exit;
  end;
  if (Word1 = 'topaddresses') or (Word1 = 'topip') or (Word1 = 'topaddr') then
  begin
    SayTitle(Slot, 'The addresses that the most accounts have played from');
    Result := StartTaskFor(Slot, TASK_MULTI_TOP, 1, SORT_COUNT_DOWN, -1, 0, '',
      False, False, False, False);
    Exit;
  end;
  if (Word1 = 'strong') or (Word1 = 'report') then
  begin
    SayTitle(Slot, 'Accounts worth a look (' + IntToStr(Settings.MultiReportScore) + ' points or more)');
    Result := StartTaskFor(Slot, TASK_MULTI, 1, SORT_CLOSEST, -1, 0, '',
      False, False, False, False);
    Exit;
  end;
  if Rest <> '' then
  begin
    Sort := ParseSortWord(Word1);
    if Sort >= 0 then
    begin
      SayTitle(Slot, 'Accounts that share a computer or an address');
      Result := StartTaskFor(Slot, TASK_MULTI, 0, Sort, -1, 0, '',
        False, False, False, False);
      Exit;
    end;
    Idx := ResolveProfileFor(Slot, Rest);
    if Idx < 0 then
    begin
      SayNoAccount(Slot, Rest);
      Exit;
    end;
    ViewMultiOf(Slot, Idx);
    Exit;
  end;
  SayTitle(Slot, 'Accounts that share a computer or an address');
  Result := StartTaskFor(Slot, TASK_MULTI, 0, SORT_CLOSEST, -1, 0, '',
    False, False, False, False);
end;

function RunMultiSet(Slot: Integer; const Params, Who: string): Integer;
var
  W: TStringList;
  A, B, V: Integer;
  Word3, Why: string;
begin
  Result := CMD_ANSWERED;
  W := TStringList.Create;
  try
    SplitWords(Trim(Params), W);
    if W.Count < 3 then
    begin
      Say(Slot, CLR_WARN, 'Usage: ' + CMD_PREFIX + 'multiset <id> <id> same|family|ignore|clear');
      Exit;
    end;
    A := AccountNumberOf(W[0]);
    B := AccountNumberOf(W[1]);
    Word3 := LowerCase(W[2]);
    if Word3 = 'same' then V := VERDICT_SAME
    else if (Word3 = 'family') or (Word3 = 'house') then V := VERDICT_FAMILY
    else if Word3 = 'ignore' then V := VERDICT_IGNORE
    else if (Word3 = 'clear') or (Word3 = 'none') then V := VERDICT_NONE
    else
    begin
      Say(Slot, CLR_WARN, 'Say one of: same, family, ignore, clear.');
      Exit;
    end;
    if (A < 0) or (B < 0) or (A = B) then
    begin
      Say(Slot, CLR_WARN, 'Two different account numbers, please.');
      Exit;
    end;
    LockProfiles;
    try
      Why := DecideVerdict(A, B, V, Who);
    finally UnlockProfiles; end;
    if Why <> '' then
      Say(Slot, CLR_ERROR, Why)
    else if V = VERDICT_NONE then
      Say(Slot, CLR_INFO, 'Cleared what was said about #' + IntToStr(A) + ' and #' + IntToStr(B) + '.')
    else
      Say(Slot, CLR_INFO, '#' + IntToStr(A) + ' and #' + IntToStr(B) + ': ' + VerdictText(V) + '.');
  finally W.Free; end;
end;

function RunSmartSearch(Slot: Integer; const Params: string): Integer;
var
  W: TStringList;
  i, Algo, MinLevel: Integer;
  Phrase, Word1: string;
  SearchAll: Boolean;
begin
  Result := CMD_ANSWERED;
  W := TStringList.Create;
  try
    SplitWords(Trim(Params), W);
    if W.Count = 0 then
    begin
      Say(Slot, CLR_INFO, '=== Fuzzy name search ===');
      SayUsage(Slot, 'smartsearch');
      Say(Slot, CLR_DATA, '  lev   - typos and changed letters (the default)');
      Say(Slot, CLR_DATA, '  jaro  - short names and common beginnings');
      Say(Slot, CLR_DATA, '  token - the same words in another order');
      Exit;
    end;
    Algo := ALGO_LEVENSHTEIN;
    MinLevel := 80;
    SearchAll := False;
    Phrase := '';
    i := 0;
    if i < W.Count then
    begin
      Word1 := LowerCase(W[i]);
      if Word1 = 'jaro' then begin Algo := ALGO_JARO_WINKLER; Inc(i); end
      else if (Word1 = 'token') or (Word1 = 'smart') then begin Algo := ALGO_TOKEN_SORT; Inc(i); end
      else if Word1 = 'lev' then begin Algo := ALGO_LEVENSHTEIN; Inc(i); end;
    end;
    if i < W.Count then
      if (StrToIntDef(W[i], -1) >= 0) and (StrToIntDef(W[i], -1) <= 100) then
      begin
        MinLevel := StrToInt(W[i]);
        Inc(i);
      end;
    if i < W.Count then
    begin
      Word1 := LowerCase(W[i]);
      if Word1 = 'all' then begin SearchAll := True; Inc(i); end
      else if Word1 = 'actual' then begin SearchAll := False; Inc(i); end;
    end;
    while i < W.Count do
    begin
      if Phrase <> '' then Phrase := Phrase + ' ';
      Phrase := Phrase + W[i];
      Inc(i);
    end;
    { a name in double quotes is the name, even one that looks like a method or a number }
    Phrase := UnquotedText(Phrase);
    if Phrase = '' then
    begin
      Say(Slot, CLR_WARN, 'Type a name or a part of it.');
      Exit;
    end;
    { the method by the name the usage gives it }
    case Algo of
      1: Word1 := 'jaro';
      2: Word1 := 'token';
    else Word1 := 'lev';
    end;
    SayTitle(Slot, 'Fuzzy search: "' + Phrase + '" (' + Word1 + ', at least ' + IntToStr(MinLevel) + '%)');
    Result := StartTaskFor(Slot, TASK_ADVANCED_SEARCH, Algo, MinLevel, -1, 50, Phrase,
      SearchAll, False, False, False);
  finally W.Free; end;
end;

{ /visitsof: the search reads its first word as the country, so a country of several words
  ("United Kingdom", or one in double quotes) is looked up here and handed over as its code; the
  words of a range stay behind it. Shown is the country as the asker reads it; Known is False
  for a name of several words that no place located so far has. }
function CountryPhrase(const Params: string; out Shown: string; out Known: Boolean): string;
var
  W: TStringList;
  k, g: Integer;
  Country, Ranges, Code: string;
  Two: Boolean;
begin
  Country := '';
  Ranges := '';
  Known := True;
  W := TStringList.Create;
  try
    SplitWords(Trim(Params), W);
    for k := 0 to W.Count - 1 do
      if IsVisitKeyword(LowerCase(W[k])) then Ranges := Ranges + ' ' + W[k]
      else
      begin
        if Country <> '' then Country := Country + ' ';
        Country := Country + UnquotedText(W[k]);
      end;
  finally W.Free; end;
  Shown := Country;
  Result := Country + Ranges;
  if Pos(' ', Country) = 0 then Exit;
  { the code of the country of that name: the whole name first, else the one country that
    holds it }
  Code := '';
  Two := False;
  if GrabLock(GeoCritSec, DrawWait(1000)) then
  try
    for g := 0 to GeoCount - 1 do
      if SameText(string(GeoCache[g].Country), Country) then
      begin
        Code := string(GeoCache[g].CountryCode);
        Break;
      end;
    if Code = '' then
      for g := 0 to GeoCount - 1 do
        if ContainsText(string(GeoCache[g].Country), Country) then
        begin
          if (Code <> '') and not SameText(Code, string(GeoCache[g].CountryCode)) then Two := True;
          Code := string(GeoCache[g].CountryCode);
        end;
  finally LeaveCriticalSection(GeoCritSec); end;
  if (Length(Code) <> 2) or Two then
  begin
    Known := False;
    Exit;
  end;
  Result := UpperCase(Code) + Ranges;
  Shown := Country + ' (' + UpperCase(Code) + ')';
end;

{ ---------------- the door ---------------- }

{ Everything below runs on a worker thread. Nothing in here may be called from the game
  thread: a name that is looked up by hand, a directory that is read, a file that is copied -
  any of them would sit in the middle of a server tick. Chat: the command was typed in the chat
  with the ! of the players (the script says so). }
function DispatchCommand(Slot: Integer; const Cmd, Params, Who: string;
  IsAdmin, Chat: Boolean): Integer;
var
  C, P, Why, Word1, Rest: string;
  Idx, Kind, Sort, q, k, Ties: Integer;
  W: TStringList;
  Desc, Known: Boolean;
begin
  C := Cmd;
  P := Params;
  Why := '';
  Idx := -1;
  OutClear(Slot);
  Result := CMD_ANSWERED;
  if (Slot >= 0) and (Slot <= MAX_SLOTS) then
  begin
    ViewerAdmin[Slot] := IsAdmin;
    ViewerSign[Slot] := SignOf(Chat, IsAdmin);
  end;
  ClearNextView(Slot);

  { ---- the pages of the last list ---- }
  if C = 'next' then
  begin
    RenderPage(Slot, ViewPage[Slot] + 1);
    Exit;
  end;
  if C = 'prev' then
  begin
    RenderPage(Slot, ViewPage[Slot] - 1);
    Exit;
  end;
  if C = 'page' then
  begin
    RenderPage(Slot, StrToIntDef(P, 1));
    Exit;
  end;

  if (C = 'antifake') or (C = 'help') then
  begin
    { !af_help <command> explains one }
    if Trim(P) <> '' then
      ViewCommandHelp(Slot, IsAdmin, P)
    else
      ViewHelp(Slot, IsAdmin);
    Exit;
  end;

  { <command>p <row> and <command>i <position>: the account in that row of the last list, or
    at that position of the ZitroStats ranking (ExpandTargetForm) }
  if Pos(' ' + C + ' ', ' visits uniquevisits uvisits locations statusa status steam multi' +
     ' multiaccounts locate privacy privacyall checkp showlocate ') > 0 then
  begin
    if not RowTargets(Slot, P, Why) then
    begin
      Say(Slot, CLR_WARN, Why);
      Exit;
    end;
    if not RankTargets(P, Why) then
    begin
      Say(Slot, CLR_WARN, Why);
      Exit;
    end;
    { taken by the name only }
    if Why <> '' then Say(Slot, CLR_WARN, Why);
  end;

  { ---- what somebody is ---- }
  { a text in double quotes is looked for as it stands, quotes left out }
  if C = 'search' then
  begin
    Rest := UnquotedText(P);
    if Rest = '' then begin SayUsage(Slot, C); Exit; end;
    SayTitle(Slot, 'Accounts with "' + Rest + '" in their name');
    Result := StartTaskFor(Slot, TASK_SEARCH, 0, SORT_ID_UP, -1, 0, Rest, False, True,
      False, False);
    Exit;
  end;
  if C = 'searchall' then
  begin
    Rest := UnquotedText(P);
    if Rest = '' then begin SayUsage(Slot, C); Exit; end;
    SayTitle(Slot, 'Accounts with "' + Rest + '" in any name they ever used');
    Result := StartTaskFor(Slot, TASK_SEARCHID, 0, SORT_ID_UP, -1, 0, Rest, True, True,
      False, False);
    Exit;
  end;
  if (C = 'smartsearch') or (C = 'advancedsearch') then
  begin
    Result := RunSmartSearch(Slot, P);
    Exit;
  end;
  if (C = 'statusa') or (C = 'status') or (C = 'mystatus') then
  begin
    if C = 'mystatus' then P := '';
    if not TargetOf(Slot, P, Idx) then Exit;
    { the ties of an account are what /multi says: PlayerMulti decides who sees them, not
      PlayerStatus (a player saw the accounts of strangers from the same school address) }
    if IsAdmin then Ties := STATUS_TIES_ALL
    else if (Settings.CmdMulti = 2) or ((Settings.CmdMulti = 1) and (Idx = OnlineProfileOf(Slot))) then
      Ties := STATUS_TIES_KEYS
    else
      Ties := STATUS_TIES_NONE;
    Result := StartTaskFor(Slot, TASK_STATUSA, Ties, 0, Idx, 0, '', False, False,
      False, False);
    Exit;
  end;
  if (C = 'privacy') or (C = 'privacyall') or (C = 'mynames') then
  begin
    if C = 'mynames' then
    begin
      Kind := KIND_NAME;
      Rest := '';
      Sort := ParseSortWord(P);
      if Sort < 0 then Sort := SORT_ID_UP;
      Idx := OnlineProfileOf(Slot);
      if Idx < 0 then
      begin
        Say(Slot, CLR_WARN, NotReadyText(Slot));
        Exit;
      end;
    end
    else
    begin
      W := TStringList.Create;
      try
        SplitWords(P, W);
        if W.Count < 1 then
        begin
          SayUsage(Slot, C);
          Exit;
        end;
        Kind := ParseKindLetter(W[0]);
        if Kind < 0 then
        begin
          Say(Slot, CLR_WARN, 'The kind is one of n (name), s (steam), h (hwid), i (ip).');
          Exit;
        end;
        Rest := '';
        Sort := SORT_ID_UP;
        { the sort comes last (/privacy n Kowal count), behind a name; a word alone is the name,
          also one that looks like a sort ("count"), and a name in double quotes is always one ("Mr
          Count"). }
        q := W.Count - 1;
        if (q >= 2) and (ParseSortWord(W[q]) >= 0) then
        begin
          Sort := ParseSortWord(W[q]);
          Dec(q);
        end;
        for k := 1 to q do
        begin
          if Rest <> '' then Rest := Rest + ' ';
          Rest := Rest + W[k];
        end;
      finally W.Free; end;
      if not TargetOf(Slot, Rest, Idx) then Exit;
    end;
    if C = 'privacyall' then q := TASK_PRIVACYID else q := TASK_PRIVACY;
    { "The addresses #12 Kowal uses now", without the number of them }
    Rest := Copy(KindWord(Kind, 2), 3, 20) + ' #' + IntToStr(Idx) + ' ' + GetProfileActiveNameSafe(Idx);
    if C = 'privacyall' then Rest := Rest + ' ever used' else Rest := Rest + ' uses now';
    SayTitle(Slot, 'The ' + Rest, False);
    Result := StartTaskFor(Slot, q, Kind, Sort, Idx, 200, '', False, False,
      False, False);
    Exit;
  end;
  if C = 'checkd' then
  begin
    W := TStringList.Create;
    try
      SplitWords(P, W);
      if W.Count < 2 then
      begin
        SayUsage(Slot, C);
        Exit;
      end;
      Kind := ParseKindLetter(W[0]);
      if Kind < 0 then
      begin
        Say(Slot, CLR_WARN, 'The kind is one of n, s, h, i.');
        Exit;
      end;
      { a value in double quotes is looked for without them }
      Rest := UnquotedText(Copy(P, Pos(' ', P) + 1, Length(P)));
    finally W.Free; end;
    if Rest = '' then
    begin
      SayUsage(Slot, C);
      Exit;
    end;
    { "/checkd h #12": an account where a value belongs. No Steam id, computer or address looks like that, so
      the account is compared, as /checkp does it }
    if (Kind <> KIND_NAME) and IsAccountForm(Rest, Idx, Known) then
      C := 'checkp'
    else
    begin
      SayTitle(Slot, 'Accounts with the ' + Copy(KindWord(Kind, 1), 3, 20) + ' ' + Rest);
      { with the asker's own account, whose address is compared whole }
      Result := StartTaskFor(Slot, TASK_CHECKD, Kind, SORT_ID_UP, OnlineProfileOf(Slot), 0, Rest,
        False, True, False, False);
      Exit;
    end;
  end;
  if C = 'checkp' then
  begin
    W := TStringList.Create;
    try
      SplitWords(P, W);
      if W.Count < 2 then
      begin
        SayUsage(Slot, C);
        Exit;
      end;
      Kind := ParseKindLetter(W[0]);
      { a kind that is none of them is not taken for a name: "/checkp computer Kowal" must not
        compare names }
      if Kind < 0 then
      begin
        Say(Slot, CLR_WARN, 'The kind is one of n, s, h, i.');
        Exit;
      end;
      Rest := Trim(Copy(P, Pos(' ', P) + 1, Length(P)));
    finally W.Free; end;
    Idx := ResolveProfileFor(Slot, Rest);
    if Idx < 0 then
    begin
      SayNoAccount(Slot, Rest);
      Exit;
    end;
    SayTitle(Slot, 'Accounts that share ' + KindWord(Kind) + ' with #' + IntToStr(Idx) + ' ' +
      GetProfileActiveNameSafe(Idx));
    Result := StartTaskFor(Slot, TASK_CHECKP, Kind, SORT_ID_UP, Idx, 0, '',
      False, False, False, False);
    Exit;
  end;
  if C = 'listprofiles' then
  begin
    { the search gives the accounts by number; the order asked for is made before the first
      page is drawn (PrepareList). "count" and "first" of before sorted by what the rows of
      this list never held, and came back in no order at all. }
    if not ParseListSort(P, Kind, Desc, Why) then
    begin
      Say(Slot, CLR_WARN, Why);
      SayUsage(Slot, C);
      Say(Slot, CLR_DATA, 'sort = ' + LIST_SORT_WORDS + '; alone it puts the most or the newest first');
      Exit;
    end;
    NextView[Slot].ListKey := Kind;
    NextView[Slot].ListDesc := Desc;
    SayTitle(Slot, 'All accounts, ' + ListOrderText(Kind, Desc));
    Result := StartTaskFor(Slot, TASK_LIST, 0, SORT_ID_UP, -1, 0, '', False, False,
      False, False);
    Exit;
  end;
  if (C = 'online') or (C = 'listprofilesonline') or (C = 'listonline') or
     (C = 'showid') or (C = 'showprofileid') then
  begin
    ViewOnline(Slot, IsAdmin);
    Exit;
  end;

  { ---- visits and places ---- }
  if (C = 'visits') then begin Result := RunVisits(Slot, P, IsAdmin, False, False, False, False); Exit; end;
  if (C = 'uniquevisits') or (C = 'uvisits') then
  begin
    Result := RunVisits(Slot, P, IsAdmin, True, False, False, False);
    Exit;
  end;
  if C = 'locations' then
  begin
    { in front: a name in quotes that is never closed takes every word behind it }
    Result := RunVisits(Slot, 'bycountry ' + P, IsAdmin, True, False, False, False);
    Exit;
  end;
  if C = 'lastvisits' then
  begin
    Result := RunVisits(Slot, P, IsAdmin, False, False, True, False);
    Exit;
  end;
  if C = 'lastvisitors' then
  begin
    { the players get it without addresses and places, and so does an admin who asks in the
      chat; /lastvisitors of an admin is the whole table }
    Result := RunVisits(Slot, P, IsAdmin, True, False, True, Chat or not IsAdmin);
    Exit;
  end;
  if (C = 'visitstats') or (C = 'visitmetrics') then
  begin
    if LowerCase(Copy(Trim(P), 1, 8)) = 'coverage' then
    begin
      if not IsAdmin then
      begin
        Say(Slot, CLR_WARN, 'Only admins can see this.');
        Result := CMD_REFUSED;
        Exit;
      end;
      ViewVisitCoverage(Slot, Copy(Trim(P), 9, MaxInt));
      Exit;
    end;
    Result := RunVisits(Slot, P, IsAdmin, False, True, False, False);
    Exit;
  end;
  if (C = 'visitsof') or (C = 'whofrom') then
  begin
    Rest := CountryPhrase(P, Word1, Known);
    if Word1 = '' then
    begin
      SayUsage(Slot, C);
      Say(Slot, CLR_DATA, 'For example: ' + PrefixFor(Slot) + 'visitsof PL 30d, or ' +
          PrefixFor(Slot) + 'visitsof Poland');
      Exit;
    end;
    if not Known then
    begin
      Say(Slot, CLR_WARN, 'Nobody here came from ' + Word1 + ' (no place located so far has that name).');
      SayDaysHint(Slot, Word1);
      Exit;
    end;
    if VisitRangeBad(Slot, Rest, Why) then Exit;
    SayTitle(Slot, 'Players who come from ' + Word1 + ' (' + Why + ')');
    Result := StartTaskFor(Slot, TASK_VISITS_OF, 0, SORT_COUNT_DOWN, -1, 0, Rest,
      False, False, False, False);
    Exit;
  end;
  if C = 'locate' then
  begin
    { an admin without a name sees everybody; a player without a name sees themselves (and
      with PlayerLocate = self the name was taken away before this point) }
    if P <> '' then ViewLocate(Slot, P, LOCATE_NAME)
    else if IsAdmin then ViewLocate(Slot, '', LOCATE_ALL)
    else ViewLocate(Slot, '', LOCATE_SELF);
    Exit;
  end;
  if C = 'locateall' then
  begin
    ViewLocate(Slot, '', LOCATE_ALL);
    Exit;
  end;
  if C = 'showlocate' then
  begin
    W := TStringList.Create;
    try
      SplitWords(P, W);
      if W.Count < 2 then
      begin
        SayUsage(Slot, C);
        Exit;
      end;
      Kind := ParseKindLetter(W[0]);
      { the same for a kind that is none of them }
      if Kind < 0 then
      begin
        Say(Slot, CLR_WARN, 'The kind is one of n, s, h, i.');
        Exit;
      end;
      Rest := Trim(Copy(P, Pos(' ', P) + 1, Length(P)));
    finally W.Free; end;
    Idx := ResolveProfileFor(Slot, Rest);
    if Idx < 0 then
    begin
      SayNoAccount(Slot, Rest);
      Exit;
    end;
    case Kind of
      KIND_NAME: Rest := GetProfileActiveNameSafe(Idx);
      KIND_STEAM: Rest := GetProfileActiveSteamSafe(Idx);
      KIND_HWID: Rest := GetProfileActiveHWIDSafe(Idx);
    else Rest := GetProfileActiveIPSafe(Idx);
    end;
    SayTitle(Slot, 'The places of account #' + IntToStr(Idx) + ' and of every account with the same ' +
        Copy(KindWord(Kind, 1), 3, 20));
    Result := StartTaskFor(Slot, TASK_LOCATE_ALL, Kind, SORT_ID_UP, Idx, 0, Rest,
      False, False, False, False);
    Exit;
  end;
  if C = 'geosearch' then
  begin
    if P = '' then
    begin
      SayUsage(Slot, C);
      if IsAdmin then Rest := ' dns:<text> zip:<text>' else Rest := '';
      Say(Slot, CLR_DATA, 'Also: isp:<text>' + Rest + ' proxy:1 hosting:1 mobile:1, ' +
          'e.g. ' + PrefixFor(Slot) + 'geosearch pl proxy:1');
      Exit;
    end;
    if not IsAdmin and AsksHiddenPlace(P) then
    begin
      Say(Slot, CLR_WARN, 'dns: and zip: are for admins on this server.');
      Exit;
    end;
    SayTitle(Slot, 'Players in ' + P);
    Result := StartTaskFor(Slot, TASK_GEOSEARCH, 0, SORT_ID_UP, -1, 0, P,
      False, True, False, False);
    Exit;
  end;

  { ---- Steam ---- }
  if (C = 'steam') or (C = 'mysteam') then
  begin
    if C = 'mysteam' then P := '';
    if not TargetOf(Slot, P, Idx) then Exit;
    { asking here as well means a key put in after the player joined still works }
    Rest := GetProfileActiveSteamSafe(Idx);
    if Rest <> '' then Steam_Note(PChar(Rest));
    ViewSteam(Slot, Idx);
    Exit;
  end;
  if C = 'steamstatus' then
  begin
    if not IsAdmin then
    begin
      Say(Slot, CLR_WARN, 'Only admins can see this.');
      Result := CMD_REFUSED;
      Exit;
    end;
    if LowerCase(Trim(P)) = 'freshness' then
      ViewSteamFreshness(Slot)
    else
      SayLabelled(Slot, CLR_INFO, 'Steam', 5, SteamStatusText);
    Exit;
  end;

  { ---- the own days and time, the ties of a pair ---- }
  if C = 'af_days' then
  begin
    ViewAfDays(Slot, P);
    Exit;
  end;
  if C = 'af_balance' then
  begin
    ViewAfBalance(Slot);
    Exit;
  end;
  if C = 'af_pair' then
  begin
    if not IsAdmin then
    begin
      Say(Slot, CLR_WARN, 'Only admins can do this.');
      Result := CMD_REFUSED;
      Exit;
    end;
    ViewPair(Slot, P);
    Exit;
  end;

  { ---- accounts that look like one person ---- }
  if (C = 'multi') or (C = 'multiaccounts') then
  begin
    Result := RunMulti(Slot, P);
    Exit;
  end;
  if C = 'af_forget' then
  begin
    if not IsAdmin then
    begin
      Say(Slot, CLR_WARN, 'Only admins can do this.');
      Result := CMD_REFUSED;
      Exit;
    end;
    ViewForget(Slot, P, Who);
    Exit;
  end;
  if (C = 'multiset') or (C = 'setmulti') then
  begin
    if not IsAdmin then
    begin
      Say(Slot, CLR_WARN, 'Only admins can do this.');
      Result := CMD_REFUSED;
      Exit;
    end;
    Result := RunMultiSet(Slot, P, Who);
    Exit;
  end;

  { ---- the database ---- }
  if (C = 'storage') or (C = 'afstorage') then
  begin
    if not IsAdmin then
    begin
      Say(Slot, CLR_WARN, 'Only admins can see this.');
      Result := CMD_REFUSED;
      Exit;
    end;
    Word1 := LowerCase(Trim(P));
    if (Word1 = 'save') or (Word1 = 'now') then
    begin
      Result := CMD_TASK;      { the script writes; it knows the path and the times }
      Exit;
    end;
    ViewStorage(Slot, Word1);
    Exit;
  end;

  Result := CMD_UNKNOWN;
end;

{ ---------------- the door ---------------- }

type
  TCommandThread = class(TThread)
  private
    FSlot: Integer;
    FCmd, FParams, FWho: string;
    FAdmin, FChat: Boolean;
  protected
    procedure Execute; override;
  public
    constructor Create(ASlot: Integer; const ACmd, AParams, AWho: string; AAdmin, AChat: Boolean);
  end;

constructor TCommandThread.Create(ASlot: Integer; const ACmd, AParams, AWho: string;
  AAdmin, AChat: Boolean);
begin
  inherited Create(True);
  FSlot := ASlot;
  FCmd := ACmd;
  FParams := AParams;
  FWho := AWho;
  FAdmin := AAdmin;
  FChat := AChat;
end;

{ the account of who asks from a website, looked up before their command runs (af_webcmd.inc) }
procedure WebOwnAccount(Slot: Integer); forward;

procedure TCommandThread.Execute;
begin
  GuardWorkerThread;
  { the slot is free again whatever happens here: a slot left busy takes no command any more until
    its player leaves }
  try
    try
      { "#render": the table of a finished search (Render_Result) }
      if FCmd = '#render' then
        RenderResult(FSlot)
      else
      begin
        if FSlot >= WEB_SLOT then WebOwnAccount(FSlot);
        DispatchCommand(FSlot, FCmd, FParams, FWho, FAdmin, FChat);
      end;
    except
      on E: Exception do
      begin
        OutClear(FSlot);
        Say(FSlot, CLR_ERROR, 'Something went wrong answering that: ' + E.Message);
      end;
    end;
  finally
    EnterCriticalSection(CmdCS);
    try
      CmdBusy[FSlot] := False;
    finally LeaveCriticalSection(CmdCS); end;
  end;
end;

{ What the script calls, on the game thread. Everything here is a string compare or a number:
  is it one of ours, may this player ask it, and is it too soon after the last one. The work
  itself goes to a thread, and the script picks the lines up on a later tick. }
function RunCommandOn(Slot: Integer; Cmd, Params: PChar; IsAdmin: Boolean;
  Who: PChar): Integer; forward;

function Run_Command(Slot: Integer; Cmd, Params: PChar; IsAdmin: Boolean;
  Who: PChar): Integer; cdecl;
begin
  try
    Result := RunCommandOn(Slot, Cmd, Params, IsAdmin, Who);
  except
    ExportFailed('Run_Command');
    { what went wrong is not the script's command: it is left alone, nothing waits for it }
    Result := CMD_UNKNOWN;
  end;
end;

function RunCommandOn(Slot: Integer; Cmd, Params: PChar; IsAdmin: Boolean;
  Who: PChar): Integer;
var
  C, P, Why, FormWhy, Typed, Stem, Sign, Rights: string;
  Scope: Integer;
  FormUsed, Chat, OwnOnly: Boolean;
begin
  Result := CMD_UNKNOWN;
  FormUsed := False;
  FormWhy := '';
  Why := '';
  Rights := '';
  if (Slot < 1) or (Slot > MAX_SLOTS) then Exit;
  C := LowerCase(Trim(string(Cmd)));
  P := Trim(string(Params));
  { a command typed in the chat comes with its "!", the form of the players }
  Chat := Copy(C, 1, 1) = '!';
  if Chat then Delete(C, 1, 1);
  if C = '' then Exit;
  if C = 'af' then ExpandAf(C, P);
  Typed := C;
  { an admin's command somebody has by their SteamID ([Rights]) runs as an admin's }
  if not IsAdmin and (Slot <= PLAYER_SLOTS) and FormKnown(C) then
  begin
    Rights := RightsOf(Slot);
    if RunsByRight(Slot, C, Rights) then IsAdmin := True else Rights := '';
  end;
  Sign := SignOf(Chat, IsAdmin);
  ExpandTargetForm(C, P, Sign, IsAdmin or (Settings.CmdProfiles > 1), FormUsed, FormWhy);
  if not IsKnownCommand(C) then Exit;
  Stem := C;
  C := InternalName(C);

  if ScopeOfCommand(C) = 0 then
    if not IsAdmin then
    begin
      OutClear(Slot);
      Say(Slot, CLR_WARN, 'That command is for admins on this server.');
      Result := CMD_REFUSED;
      Exit;
    end;

  { a player without admin: the reach their settings allow }
  if not IsAdmin then
  begin
    OwnOnly := False;
    Scope := ScopeOfCommand(C);
    if Scope < 2 then
    begin
      if NeedsFullScope(C) then
      begin
        OutClear(Slot);
        Say(Slot, CLR_WARN, 'On this server that one is for admins.');
        Result := CMD_REFUSED;
        Exit;
      end;
      { about themselves only: a player named here is refused, not quietly swapped for the
        one who asks }
      OwnOnly := FormUsed or
        (((C = 'visits') or (C = 'uniquevisits') or (C = 'uvisits') or (C = 'locations')) and NamesTarget(P)) or
        (((C = 'steam') or (C = 'status') or (C = 'locate')) and (P <> ''));
      if (C <> 'antifake') and (C <> 'help') and (C <> 'next') and (C <> 'prev') and
         (C <> 'page') and (C <> 'visitstats') and (C <> 'visitmetrics') and (C <> 'mynames') and
         (C <> 'visits') and (C <> 'uniquevisits') and (C <> 'uvisits') and (C <> 'locations') and (C <> 'af_days') then
        P := '';
    end;
    { !lastvisitors lists the server by the reach of PlayerLastVisitors; a player named in it
      means that player's visits, which is the reach of PlayerVisits }
    if (C = 'lastvisitors') and (Settings.CmdVisits < 2) and NamesTarget(P) then OwnOnly := True;
    if OwnOnly then
    begin
      OutClear(Slot);
      Say(Slot, CLR_WARN, 'On this server you can ask only about yourself: ' + Sign + Stem + ' without a name.');
      if Pos(' ' + C + ' ', ' visits uniquevisits uvisits locations lastvisitors ') > 0 then SayDaysHint(Slot, P);
      Result := CMD_REFUSED;
      Exit;
    end;
  end;

  { while the database is being read every answer would come from half of it: nothing but the
    help until it is done }
  if LoadInProgress and (C <> 'antifake') and (C <> 'help') then
  begin
    OutClear(Slot);
    Say(Slot, CLR_WARN, 'The database is still being read; try again in a moment.');
    Result := CMD_REFUSED;
    Exit;
  end;

  { nor does anything else answer when it could not be read: "no account found" would mean that
    nobody was ever here }
  if LoadFailed and (C <> 'antifake') and (C <> 'help') and (C <> 'storage') and (C <> 'afstorage') then
  begin
    OutClear(Slot);
    if IsAdmin then
    begin
      Say(Slot, CLR_WARN, 'The database could not be read, so nobody gets an account.');
      Say(Slot, CLR_WARN, '/storage says why, /storage backups lists the copies.');
    end
    else
      Say(Slot, CLR_WARN, 'AntiFake has no database right now; an admin has to look at it.');
    Result := CMD_REFUSED;
    Exit;
  end;

  { a slot or a row that does not fit, told once the command itself is allowed }
  if FormWhy <> '' then
  begin
    OutClear(Slot);
    Say(Slot, CLR_WARN, FormWhy);
    Result := CMD_REFUSED;
    Exit;
  end;

  if not CommandAllowed(Slot, IsHeavyCommand(C), IsAdmin, Why) then
  begin
    OutClear(Slot);
    Say(Slot, CLR_WARN, Why);
    Result := CMD_REFUSED;
    Exit;
  end;

  { one command at a time per slot; the one that is running keeps its turn }
  if not GrabLock(CmdCS, 5) then
  begin
    OutClear(Slot);
    Say(Slot, CLR_WARN, 'Busy, try again in a moment.');
    Result := CMD_REFUSED;
    Exit;
  end;
  try
    if CmdBusy[Slot] then
    begin
      OutClear(Slot);
      Say(Slot, CLR_WARN, 'The last command is still being answered.');
      Result := CMD_REFUSED;
      Exit;
    end;
    CmdBusy[Slot] := True;
    { CmdStartedTask stays as it is: the answer of an earlier search may still be on its way }
    CmdGen[Slot] := Contexts[Slot].Gen;
  finally LeaveCriticalSection(CmdCS); end;

  { the slot is busy from here on: whatever fails before the worker runs frees it again }
  try
    OutClear(Slot);
    ViewerRights[Slot] := Rights;
    if (Slot <= PLAYER_SLOTS) and (C <> 'next') and (C <> 'prev') and (C <> 'page') then
      if Rights <> '' then RightList[Slot] := C else RightList[Slot] := '';
    if IsAdmin then
    begin
      Why := Trim(string(Params));
      if C = 'af_forget' then Why := ForgetLogText(Why);
      LogEvent(TrimRight(string(Who) + BoolToStr(Rights <> '', ' (by SteamID)', '') + ': ' + Sign + Typed + ' ' + Why));
    end;
    StartBackground(TCommandThread.Create(Slot, C, P, string(Who), IsAdmin, Chat));
    Result := CMD_TASK;
  except
    EnterCriticalSection(CmdCS);
    try
      CmdBusy[Slot] := False;
    finally LeaveCriticalSection(CmdCS); end;
    Say(Slot, CLR_ERROR, 'That could not be started.');
    Result := CMD_REFUSED;
  end;
end;

{ did the command that just ran start a search whose result is still coming }
function Command_Started_Task(Slot: Integer): Boolean; cdecl;
begin
  Result := False;
  try
    if (Slot < 0) or (Slot > MAX_SLOTS) then Exit;
    EnterCriticalSection(CmdCS);
    try
      Result := CmdStartedTask[Slot];
    finally LeaveCriticalSection(CmdCS); end;
  except
    ExportFailed('Command_Started_Task');
    Result := False;
  end;
end;

{ has the worker finished with this slot }
function Command_Busy(Slot: Integer): Boolean; cdecl;
begin
  Result := False;
  try
    if (Slot < 0) or (Slot > MAX_SLOTS) then Exit;
    EnterCriticalSection(CmdCS);
    try
      Result := CmdBusy[Slot];
    finally LeaveCriticalSection(CmdCS); end;
  except
    ExportFailed('Command_Busy');
    Result := False;
  end;
end;

{ ---------------- what the script reads back ---------------- }

function Out_Count(Slot: Integer): Integer; cdecl;
begin
  Result := 0;
  try
    if (Slot < 0) or (Slot > MAX_SLOTS) then Exit;
    EnterCriticalSection(OutCS);
    try
      if Outp[Slot].Lines <> nil then Result := Outp[Slot].Lines.Count;
    finally LeaveCriticalSection(OutCS); end;
  except
    ExportFailed('Out_Count');
    Result := 0;
  end;
end;

function Out_Line(Slot, Index: Integer): PChar; cdecl;
begin
  TempStringResult := '';
  try
    if (Slot >= 0) and (Slot <= MAX_SLOTS) then
    begin
      EnterCriticalSection(OutCS);
      try
        if Outp[Slot].Lines <> nil then
          if (Index >= 0) and (Index < Outp[Slot].Lines.Count) then
            TempStringResult := Outp[Slot].Lines[Index];
      finally LeaveCriticalSection(OutCS); end;
    end;
  except
    ExportFailed('Out_Line');
    TempStringResult := '';
  end;
  Result := PChar(TempStringResult);
end;

function Out_Color(Slot, Index: Integer): Integer; cdecl;
begin
  Result := CLR_MAIN;
  try
    if (Slot < 0) or (Slot > MAX_SLOTS) then Exit;
    EnterCriticalSection(OutCS);
    try
      if Outp[Slot].Lines <> nil then
        if (Index >= 0) and (Index < Outp[Slot].Lines.Count) then
          Result := Integer(PtrInt(Outp[Slot].Lines.Objects[Index]));
    finally LeaveCriticalSection(OutCS); end;
  except
    ExportFailed('Out_Color');
    Result := CLR_MAIN;
  end;
end;

{ the first Count lines have been printed: they go, and whatever a worker wrote after them
  stays for the next tick (clearing the whole buffer lost those) }
procedure Out_Drop(Slot, Count: Integer); cdecl;
var
  k: Integer;
begin
  try
    if (Slot < 0) or (Slot > MAX_SLOTS) then Exit;
    EnterCriticalSection(OutCS);
    try
      if Outp[Slot].Lines <> nil then
        for k := 1 to Count do
        begin
          if Outp[Slot].Lines.Count = 0 then Break;
          Outp[Slot].Lines.Delete(0);
        end;
    finally LeaveCriticalSection(OutCS); end;
  except
    ExportFailed('Out_Drop');
  end;
end;

{ the script tells the library who is playing, so the library can draw the tables that talk about
  them. Hwid and IsAdmin change nothing here (Run_Command is told who is an admin); they are there
  for the callers of the function as it is exported. }
procedure Set_Online(Slot, ProfileIdx: Integer; Name, IP, Hwid: PChar; IsAdmin: Boolean); cdecl;
begin
  try
    if (Slot < 1) or (Slot > MAX_SLOTS) then Exit;
    EnterCriticalSection(OnlineCS);
    try
      OnlineHere[Slot] := True;
      OnlineProfile[Slot] := ProfileIdx;
      OnlineName[Slot] := string(Name);
      OnlineIP[Slot] := string(IP);
    finally LeaveCriticalSection(OnlineCS); end;
  except
    ExportFailed('Set_Online');
  end;
end;

{ a player left: the next one on this slot hears nothing that was meant for this one }
procedure Clear_Online(Slot: Integer); cdecl;
begin
  try
    if (Slot < 1) or (Slot > MAX_SLOTS) then Exit;
    EnterCriticalSection(OnlineCS);
    try
      OnlineHere[Slot] := False;
      OnlineProfile[Slot] := -1;
      OnlineName[Slot] := '';
      OnlineIP[Slot] := '';
    finally LeaveCriticalSection(OnlineCS); end;
    Inc(SlotSession[Slot]);
    { the next player on this slot has typed nothing yet (the waits of the server for the heavy
      lists stay as they are) }
    LastCmdAt[Slot] := 0;
    LastHeavyAt[Slot] := 0;
    DropNotices(Slot);
    EnterCriticalSection(MirrorCS);
    try
      if MirrorAsker = Slot then MirrorAsker := 0;
    finally LeaveCriticalSection(MirrorCS); end;
    OutClear(Slot);
    ViewPage[Slot] := 1;
  except
    ExportFailed('Clear_Online');
  end;
end;

{ A finished search, drawn into the slot's buffer. The drawing waits for locks that a full write
  or the copy into MySQL may hold, so it runs on a worker like every answer, and the script
  picks the lines up the same way (Command_Busy, Out_Count). When no worker can take it now,
  nothing happens and the script asks again on the next tick. }
procedure Render_Result(Slot: Integer); cdecl;
var
  Started: Boolean;
begin
  try
    if (Slot < 1) or (Slot > MAX_SLOTS) then Exit;
    Started := False;
    if not GrabLock(CmdCS, 5) then Exit;
    try
      if not CmdBusy[Slot] then
      begin
        CmdBusy[Slot] := True;
        CmdStartedTask[Slot] := False;
        Started := True;
      end;
    finally LeaveCriticalSection(CmdCS); end;
    if not Started then Exit;
    try
      OutClear(Slot);
      StartBackground(TCommandThread.Create(Slot, '#render', '', '', ViewerAdmin[Slot], False));
    except
      { no thread: drawn here, and the slot is free again either way }
      try
        RenderResult(Slot);
      finally
        EnterCriticalSection(CmdCS);
        try
          CmdBusy[Slot] := False;
        finally LeaveCriticalSection(CmdCS); end;
      end;
    end;
  except
    ExportFailed('Render_Result');
  end;
end;

{ The line the admins get when a player joins on an account tied to others, '' for nothing.
  An account is named when its score and its signals reach MultiAccountReportScore and
  MultiAccountMinSignals and no admin has judged the pair (PairRank); nothing is said before
  MultiAccountMinLinks accounts are named. The line names three of them at most. On a worker: it
  waits for the lock like one. }
function MultiNoticeText(ProfileIdx: Integer; const PlayerName: string): string;
var
  Links: TStringList;
  i, Other, Bits, Score, Sig, Said, Worth, Total: Integer;
  Names, Reasons: string;
begin
  Result := '';
  Sig := 0;
  Reasons := '';
  Links := TStringList.Create;
  try
    LockProfiles;
    try
      CollectLinks(ProfileIdx, Links);
      Total := Links.Count;
      Names := '';
      Said := 0;
      Worth := 0;
      for i := 0 to Links.Count - 1 do
      begin
        { three are named; past them the rest is only counted until there are enough }
        if (Said >= 3) and (Worth >= Settings.MultiMinLinks) then Break;
        Other := StrToIntDef(Links[i], -1);
        Bits := Integer(PtrInt(Links.Objects[i]));
        Score := LinkScore(ProfileIdx, Other, Bits, Reasons, Sig);
        if PairRank(VerdictOf(ProfileIdx, Other), Score, Sig) < 2 then Continue;
        Inc(Worth);
        if Said >= 3 then Continue;
        if Names <> '' then Names := Names + ', ';
        Names := Names + '#' + IntToStr(Other) + ' ' + GetProfileActiveName(Other) +
                 ' (' + IntToStr(Score) + ', ' + LinkText(Bits) + ')';
        Inc(Said);
      end;
    finally UnlockProfiles; end;
    if (Names = '') or (Worth < Settings.MultiMinLinks) then Exit;
    Result := PlayerName + ' plays on account #' + IntToStr(ProfileIdx) + ', which looks like ' + Names;
    if Total > Said then Result := Result + ' (of ' + IntToStr(Total) + ' tied)';
  finally Links.Free; end;
end;

type
  TMultiNoticeThread = class(TThread)
  private
    FProfile: Integer;
    FName: string;
  protected
    procedure Execute; override;
  public
    constructor Create(AProfile: Integer; const AName: string);
  end;

constructor TMultiNoticeThread.Create(AProfile: Integer; const AName: string);
begin
  inherited Create(True);
  FProfile := AProfile;
  FName := AName;
end;

{ the line goes to the admins as two notices of slot 0 (Notice_Line), and into the log here }
procedure TMultiNoticeThread.Execute;
var
  Line: string;
begin
  GuardWorkerThread;
  try
    Line := MultiNoticeText(FProfile, FName);
    if Line = '' then Exit;
    LogEvent(Line);
    Notice(0, Settings.ColWarn, Line);
    Notice(0, Settings.ColData, Format('%smulti #%d to look at it; %smultiset #%d <id> same|family|ignore ends it for that pair.',
      [CMD_PREFIX, FProfile, CMD_PREFIX, FProfile]));
  except
    { a notice that could not be made is not worth more than that }
  end;
end;

{ Asked at every join, on the game thread: a worker collects the ties and scores them (that reads
  the indexes and the profiles under their lock), and the answer comes a moment later through
  Notice_Line, as two lines for slot 0, which means "every admin in the game, and the console" (the
  line is in logs/antifake/antifake.log already). What this returns is always ''. }
function Multi_Notice(ProfileIdx: Integer; PlayerName: PChar): PChar; cdecl;
begin
  TempStringResult := '';
  try
    if Settings.MultiNotice and not ShuttingDown and (ProfileIdx >= 0) then
      StartBackground(TMultiNoticeThread.Create(ProfileIdx, string(PlayerName)));
  except
    ExportFailed('Multi_Notice');
  end;
  Result := PChar(TempStringResult);
end;
