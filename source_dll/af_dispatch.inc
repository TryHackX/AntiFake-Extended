{ ---------------------------------------------------------------------------------------
  AntiFake Extended - the views that answer at once: the help, Steam, the ties of one account,
  the players on the server, where they come from and the storage. The dispatcher that picks
  one is in af_run.inc.
  --------------------------------------------------------------------------------------- }

{ ---------------- the help ---------------- }

{ Every command the one who asks may use, in the form they type it: a player sees what the
  [PlayerCommands] reach of the server gives them, with !, an admin sees that and the admin
  commands, with /. The pages of a list are said once, under their own heading. }
procedure ViewHelp(Slot: Integer; IsAdmin: Boolean);
const
  { three columns of 33 in every section, so they stand under each other all the way down }
  HELP_COLS = 3;
  HELP_COLW = 33;
var
  L: TStringList;
  P: string;
  CanName: Boolean;
begin
  if IsAdmin then P := CMD_PREFIX else P := '!';
  { a player who may ask about somebody else, and so needs the forms of naming one }
  CanName := IsAdmin or (Settings.CmdVisits > 1) or (Settings.CmdStatus > 1) or
    (Settings.CmdNames > 1) or (Settings.CmdStopSteam > 1) or (Settings.CmdSearch > 1) or
    (Settings.CmdMulti > 1) or ((Settings.CmdLocate > 1) and Settings.GeoEnabled);
  L := TStringList.Create;
  try
    SayHeader(Slot, 'AntiFake Extended ' + AF_VERSION + ' - commands');

    SaySection(Slot, 'Your account');
    if Settings.CmdStatus > 0 then L.Add('!mystatus');
    if Settings.CmdNames > 0 then L.Add('!mynames [sort]');
    if Settings.CmdVisits > 0 then L.Add('!visits [range]');
    if Settings.CmdVisits > 0 then L.Add('!uniquevisits [range]');
    if Settings.CmdVisits > 0 then L.Add('!locations [range]');
    if Settings.CmdStopSteam > 0 then L.Add('!steam');
    { 2.3.0 }
    if Settings.CmdVisits > 0 then L.Add('!af_days [7d|30d]');
    if Settings.CmdStatus > 0 then L.Add('!af_balance');
    { the places come from the geo lookups, as for the admins below }
    if (Settings.CmdLocate > 0) and Settings.GeoEnabled then L.Add('!locate');
    if L.Count = 0 then L.Add('(nothing - the admin turned the ! commands off)');
    SayGrid(Slot, L, HELP_COLS, HELP_COLW, CLR_MAIN);

    { the pages used to be listed here with ! and again below with / }
    if Settings.CmdVisitStats > 0 then L.Add('!visitstats [range]');
    if Settings.CmdVisitsOf > 1 then L.Add('!visitsof c* [range]');
    if Settings.CmdVisits > 1 then L.Add('!lastvisits [range]');
    { who came, when and for how long, without addresses: PlayerLastVisitors }
    if Settings.CmdLastVisitors > 1 then L.Add('!lastvisitors [range]');
    if Settings.CmdProfiles > 1 then L.Add('!online');
    if Settings.CmdProfiles > 1 then L.Add('!listprofiles [sort] [asc|desc]');
    if Settings.CmdHelp > 0 then L.Add('!antifake');
    if L.Count > 0 then
    begin
      SaySection(Slot, 'The server');
      SayGrid(Slot, L, HELP_COLS, HELP_COLW, CLR_MAIN);
    end;

    if Settings.CmdVisits > 1 then L.Add('!visits p*');
    if Settings.CmdVisits > 1 then L.Add('!visitsp r*');
    if Settings.CmdVisits > 1 then L.Add('!visitsid s*');
    if Settings.CmdVisits > 1 then L.Add('!visitsi n*');
    if Settings.CmdVisits > 1 then L.Add('!uniquevisits p*');
    if Settings.CmdVisits > 1 then L.Add('!locations p*');
    if Settings.CmdStatus > 1 then L.Add('!statusa p*');
    if Settings.CmdNames > 1 then L.Add('!privacy k* p*');
    if Settings.CmdNames > 1 then L.Add('!privacyall k* p*');
    if Settings.CmdStopSteam > 1 then L.Add('!steam p*');
    if (Settings.CmdLocate > 1) and Settings.GeoEnabled then L.Add('!locate p*');
    if (Settings.CmdLocate > 1) and Settings.GeoEnabled then L.Add('!locateall');
    { everything PlayerSearch opens, not only two of them }
    if Settings.CmdSearch > 1 then L.Add('!af_search t*');
    if Settings.CmdSearch > 1 then L.Add('!searchall t*');
    if Settings.CmdSearch > 1 then L.Add('!smartsearch t*');
    if Settings.CmdSearch > 1 then L.Add('!checkp k* p*');
    if Settings.CmdSearch > 1 then L.Add('!checkd k* v*');
    if (Settings.CmdSearch > 1) and Settings.GeoEnabled then L.Add('!geosearch t*');
    if (Settings.CmdSearch > 1) and Settings.GeoEnabled then L.Add('!showlocate k* p*');
    if Settings.CmdMulti > 1 then L.Add('!multi p*');
    if L.Count > 0 then
    begin
      SaySection(Slot, 'About other players');
      SayGrid(Slot, L, HELP_COLS, HELP_COLW, CLR_MAIN);
    end;
    L.Clear;

    if IsAdmin then
    begin
      SaySection(Slot, 'Admin: who is who');
      L.Add('/af_search t*');
      L.Add('/searchall t*');
      L.Add('/smartsearch t*');
      L.Add('/statusa p*');
      L.Add('/privacy k* p*');
      L.Add('/privacyall k* p*');
      L.Add('/checkp k* p*');
      L.Add('/checkd k* v*');
      L.Add('/listprofiles [sort] [asc|desc]');
      { /online and /showid take nothing: the sort and the id they offered did nothing }
      L.Add('/online');
      L.Add('/showid');
      L.Add('/steam [p]');
      SayGrid(Slot, L, HELP_COLS, HELP_COLW, CLR_DATA);

      SaySection(Slot, 'Admin: visits and places');
      { a column for each command, a row for each way of naming the player }
      L.Add('/visits [p] [range]');
      L.Add('/uniquevisits [p] [range]');
      L.Add('/locations [p] [range]');
      L.Add('/visitsp r*');
      L.Add('/uniquevisitsp r*');
      L.Add('/locationsp r*');
      L.Add('/visitsid s*');
      L.Add('/uniquevisitsid s*');
      L.Add('/locationsid s*');
      L.Add('/visitsi n*');
      L.Add('/uniquevisitsi n*');
      L.Add('/locationsi n*');
      SayGrid(Slot, L, HELP_COLS, HELP_COLW, CLR_DATA);
      L.Add('/visitstats [range]');
      L.Add('/visitsof c* [range]');
      L.Add('/lastvisits [range]');
      L.Add('/lastvisitors [range]');
      if Settings.GeoEnabled then L.Add('/showlocate k* p*');
      if Settings.GeoEnabled then L.Add('/geosearch t*');
      if Settings.GeoEnabled then L.Add('/locate [p]');
      if Settings.GeoEnabled then L.Add('/locateall');
      SayGrid(Slot, L, HELP_COLS, HELP_COLW, CLR_DATA);

      SaySection(Slot, 'Admin: accounts that look like one person');
      L.Add('/multi [p|sort]');
      L.Add('/multi strong');
      L.Add('/multi top');
      L.Add('/multi topaddresses');
      L.Add('/multi stats');
      L.Add('/multiset a* b* w*');
      L.Add('/af_pair a* b*');
      L.Add('/steamstatus');
      L.Add('/steamstatus freshness');
      L.Add('/visitstats coverage');
      SayGrid(Slot, L, HELP_COLS, HELP_COLW, CLR_DATA);

      SaySection(Slot, 'Admin: the database');
      L.Add('/storage');
      L.Add('/storage save');
      L.Add('/storage backups');
      L.Add('/storage restore f*');
      L.Add('/storage retention');
      L.Add('/storage preview visits');
      { the copy for a website belongs to Engine = mirror, as in /storage }
      if Settings.MysqlEngine = ENGINE_MIRROR then L.Add('/storage mirror');
      SayGrid(Slot, L, HELP_COLS, HELP_COLW, CLR_DATA);
    end;

    { with the ! of a player, who may not have the / commands at all }
    SaySection(Slot, 'Pages of the last list');
    L.Add(P + 'af_next');
    L.Add(P + 'af_prev');
    L.Add(P + 'af_page n*');
    SayGrid(Slot, L, HELP_COLS, HELP_COLW, CLR_MAIN);

    SayRule(Slot);
    Say(Slot, CLR_DATA, '* required  [ ] optional  a|b = one of them  p = nick, part of it or #id');
    Say(Slot, CLR_DATA, 'one command explained: ' + P + 'af_help <command>');
    if CanName then
    begin
      { #1 is an account number, so a player named "#1" (or "all", "top") is written in quotes }
      Say(Slot, CLR_DATA, 'a name in double quotes is always a name: "#1" is the player named #1, #1 the account');
      Say(Slot, CLR_DATA, 'instead of p: <command>p r*  <command>id s*  <command>i n*   e.g. ' + P + 'visitsi 1');
      Say(Slot, CLR_DATA, 'r = row of your last list  s = slot (' + P + 'online)  n = position in ZitroStats !top');
    end;
    if IsAdmin or (Settings.CmdNames > 1) or (Settings.CmdSearch > 1) or (Settings.CmdVisitsOf > 1) then
      Say(Slot, CLR_DATA, 'k = kind: n (name), s (steam), h (hwid), i (ip)   c = country or ISO code   v = a value   t = text');
    { the example range is the last three weeks, so it never looks out of date }
    Say(Slot, CLR_DATA, 'range = 7d, 30d, all or ' + FormatDateTime('yyyy-mm-dd', Date - 20) + '..' +
      FormatDateTime('yyyy-mm-dd', Date) + '   sort = id, count, time, latest, first');
    if IsAdmin or (Settings.CmdProfiles > 1) then
      Say(Slot, CLR_DATA, 'listprofiles sort = ' + LIST_SORT_WORDS + ' (desc if alone)');
    { byname was offered here, and nothing lists the visits by name }
    if IsAdmin or (Settings.CmdVisits > 0) then
      Say(Slot, CLR_DATA, 'visits also take masked (VPN or hosting only), clean (without), bycountry, byip, sort:<what>');
    if IsAdmin then
    begin
      Say(Slot, CLR_DATA, 'a, b = account numbers   w = same, family, ignore or clear');
      Say(Slot, CLR_DATA, 'f = a copy from /storage backups');
    end;
    Say(Slot, CLR_INFO, Frame('AntiFake Extended ' + AF_VERSION + ' by TryHackX', '=', VIEW_WIDTH));
  finally
    L.Free;
  end;
end;

{ ---------------- what Steam says about an account ---------------- }

procedure ViewSteam(Slot, Idx: Integer);
var
  S: string;
  Age, Vac, GameB, Comm, Trade, LastBan, Vis: Integer;
  Created, Fetched, Persona, Country, Id: string;
  Unsure: Boolean;
begin
  if Settings.SteamKey = '' then
  begin
    Say(Slot, CLR_WARN, 'The Steam part is off: no SteamApiKey in settings.ini.');
    Exit;
  end;
  { a worker waits for the lock: giving up after 20 ms answered nothing at all while a full
    write held it }
  LockProfiles;
  try
    if (Idx < 0) or (Idx >= ProfileCount) then
    begin
      Say(Slot, CLR_ERROR, 'No such account.');
      Exit;
    end;
    if Profiles[Idx].Steam.Fetched <= 0 then
    begin
      S := GetProfileActiveSteam(Idx);
      Say(Slot, CLR_WARN, 'Nothing from Steam for account #' + IntToStr(Idx) + ' yet.');
      if S = '' then
        Say(Slot, CLR_DATA, 'That account has no Steam id.')
      { /steamstatus is for admins: a player is not sent to it }
      else if ViewerAdmin[Slot] then
        Say(Slot, CLR_DATA, 'Asking now - try again in a few seconds, ' + CMD_PREFIX +
            'steamstatus says how it went.')
      else
        Say(Slot, CLR_DATA, 'Asking now - try again in a few seconds.');
      Exit;
    end;
    Id := string(Profiles[Idx].Steam.SteamId);
    Persona := KeptToConsole(string(Profiles[Idx].Steam.Persona));
    Country := string(Profiles[Idx].Steam.Country);
    if Persona = '' then Persona := '(no name)';
    if Country = '' then Country := '??';
    if Profiles[Idx].Steam.Created > 1 then
    begin
      Created := DateText(Profiles[Idx].Steam.Created);
      Age := Trunc(Now - Profiles[Idx].Steam.Created);
    end
    else
    begin
      Created := 'unknown';
      Age := -1;
    end;
    Vis := Profiles[Idx].Steam.Visible;
    Vac := Profiles[Idx].Steam.VacBans;
    GameB := Profiles[Idx].Steam.GameBans;
    Comm := Profiles[Idx].Steam.CommunityBan;
    Trade := Profiles[Idx].Steam.TradeBan;
    LastBan := Profiles[Idx].Steam.DaysSinceLastBan;
    Unsure := (Profiles[Idx].Steam.Filler and STEAM_BANS_UNSURE) <> 0;
    Fetched := DateTimeText(Profiles[Idx].Steam.Fetched);
  finally UnlockProfiles; end;

  SayHeader(Slot, 'Steam of account #' + IntToStr(Idx) + ': ' + Persona + ' (' + Country + ')');
  if Vis = 1 then S := 'public' else S := 'private';
  Say(Slot, CLR_MAIN, Pad('Account', 9, 0) + ': ' + SecretFor(Slot, Idx, KIND_STEAM, Id) + '   Profile: ' + S);
  if Age >= 0 then
    Say(Slot, CLR_MAIN, Pad('Created', 9, 0) + ': ' + Created + ' (' +
        SecondsText(Int64(Age) * 86400) + ' ago)')
  else
    Say(Slot, CLR_MAIN, Pad('Created', 9, 0) + ': unknown');
  { AF-22: "none" only when Steam said so in its last answer about them }
  if Unsure and (Vac = 0) and (GameB = 0) and (Comm = 0) and (Trade = 0) then
    Say(Slot, CLR_WARN, Pad('Bans', 9, 0) + ': not known - Steam has not answered about them yet; asked again within the hour')
  else if (Vac = 0) and (GameB = 0) and (Comm = 0) and (Trade = 0) then
    Say(Slot, CLR_DATA, Pad('Bans', 9, 0) + ': none')
  else
  begin
    S := 'VAC ' + IntToStr(Vac) + ' | game ' + IntToStr(GameB);
    if Comm = 1 then S := S + ' | community' ;
    if Trade = 1 then S := S + ' | trade';
    if LastBan > 0 then S := S + ' | last ' + IntToStr(LastBan) + ' d ago';
    if Unsure then S := S + ' (an older answer: the last one did not say)';
    Say(Slot, CLR_ERROR, Pad('Bans', 9, 0) + ': ' + S);
  end;
  Say(Slot, CLR_DATA, Pad('Asked', 9, 0) + ': ' + Fetched);
end;

{ ---------------- one account and what it is tied to ---------------- }

procedure ViewMultiOf(Slot, Idx: Integer);
var
  Links: TStringList;
  i, Other, Bits, Score, Sig, V, Color, NW: Integer;
  Reasons: string;
  Names: array of string;
  ForeignRows: TForeignRows;
  ForeignWhy: string;
begin
  { the accounts of the other servers that share a Steam account, a computer or an address with
    this one (SharedLinks); asked first, the lock of the profiles is taken for each kind }
  ForeignRows := nil;
  ForeignWhy := '';
  Names := nil;
  Sig := 0;
  Reasons := '';
  if SharedReady and Settings.SharedLinks then
    ForeignLinks(Idx, FOREIGN_TIES, ForeignRows, ForeignWhy);
  Links := TStringList.Create;
  try
    { on a worker: it waits for the lock, where giving up answered nothing at all, or half a
      table, while a full write held it }
    LockProfiles;
    try
      CollectLinks(Idx, Links);
      SetLength(Names, Links.Count);
      NW := 4;
      for i := 0 to Links.Count - 1 do
      begin
        Names[i] := GetProfileActiveName(StrToIntDef(Links[i], -1));
        NW := Max(NW, Length(Names[i]));
      end;
      if NW > 24 then NW := 24;
    finally UnlockProfiles; end;
    if Links.Count = 0 then
    begin
      Say(Slot, CLR_INFO, 'Account #' + IntToStr(Idx) + ' is not tied to any other one here.');
      SayForeign(Slot, ForeignRows, ForeignWhy);
      Exit;
    end;
    SayHeader(Slot, 'Account #' + IntToStr(Idx) + ' is tied to ' + IntToStr(Links.Count) +
        ' other(s)');
    { "computer+steam+address" is 22 letters: the old 16 cut it to "computer+steam+a" }
    Say(Slot, CLR_MAIN, Pad('Account', 7, 1) + ' | ' + Pad('Name', NW, 0) + ' | ' +
        Pad('Score', 8, 1) + ' | ' + Pad('What they share', 22, 0) + ' | Admin said');
    for i := 0 to Links.Count - 1 do
    begin
      Other := StrToIntDef(Links[i], -1);
      Bits := Integer(PtrInt(Links.Objects[i]));
      LockProfiles;
      try
        Score := LinkScore(Idx, Other, Bits, Reasons, Sig);
        V := VerdictOf(Idx, Other);
      finally UnlockProfiles; end;
      if Score >= Settings.MultiReportScore then Color := CLR_ERROR
      else if Score >= 40 then Color := CLR_WARN
      else Color := CLR_DATA;
      Say(Slot, Color, Pad('#' + IntToStr(Other), 7, 1) + ' | ' + Pad(Names[i], NW, 0) + ' | ' +
          Pad(IntToStr(Score) + ' (' + IntToStr(Sig) + ')', 8, 1) + ' | ' +
          Pad(LinkText(Bits), 22, 0) + ' | ' + VerdictText(V));
    end;
    { /multiset is for admins: a player with PlayerMulti = all is not sent to it }
    if ViewerAdmin[Slot] then
      Say(Slot, CLR_DATA, 'Say what a pair is: ' + CMD_PREFIX + 'multiset ' + IntToStr(Idx) +
          ' <id> same|family|ignore|clear');
    SayForeign(Slot, ForeignRows, ForeignWhy);
  finally Links.Free; end;
end;

{ ---------------- the players who are here now ---------------- }

procedure ViewOnline(Slot: Integer; IsAdmin: Boolean);
var
  i, n, NW, KW: Integer;
  Acc: string;
  Rows: array[1..32] of TOnlineRow;
  Known: array[1..32] of string;
begin
  SayHeader(Slot, 'Players on the server');
  { the names first: the columns are as wide as the longest of them }
  NW := 4;
  KW := 8;
  n := 0;
  for i := 1 to 32 do
  begin
    Rows[i] := OnlineRow(i);
    Known[i] := '';
    if not Rows[i].Here then Continue;
    Inc(n);
    NW := Max(NW, Length(Rows[i].Name));
    if IsAdmin and (Rows[i].Profile >= 0) then
    begin
      Known[i] := GetProfileActiveNameSafe(Rows[i].Profile);
      KW := Max(KW, Length(Known[i]));
    end;
  end;
  if n = 0 then
  begin
    Say(Slot, CLR_WARN, 'Nobody is playing right now.');
    Exit;
  end;
  if NW > 24 then NW := 24;
  if KW > 24 then KW := 24;
  if IsAdmin then
    Say(Slot, CLR_MAIN, Pad('Slot', 4, 1) + ' | ' + Pad('Name', NW, 0) + ' | ' +
        Pad('Account', 7, 1) + ' | ' + Pad('Known as', KW, 0) + ' | From')
  else
    Say(Slot, CLR_MAIN, Pad('Slot', 4, 1) + ' | ' + Pad('Name', NW, 0) + ' | ' +
        Pad('Account', 7, 1));
  for i := 1 to 32 do
  begin
    if not Rows[i].Here then Continue;
    if Rows[i].Profile < 0 then Acc := '...' else Acc := '#' + IntToStr(Rows[i].Profile);
    if IsAdmin then
      Say(Slot, CLR_DATA, Pad(IntToStr(i), 4, 1) + ' | ' + Pad(Rows[i].Name, NW, 0) + ' | ' +
          Pad(Acc, 7, 1) + ' | ' + Pad(Known[i], KW, 0) + ' | ' + GeoTextOf(Rows[i].IP))
    else
      Say(Slot, CLR_DATA, Pad(IntToStr(i), 4, 1) + ' | ' + Pad(Rows[i].Name, NW, 0) + ' | ' +
          Pad(Acc, 7, 1));
  end;
end;

{ Where the players on the server come from. Mode: LOCATE_SELF = the one who asks,
  LOCATE_NAME = the players whose name holds Who, LOCATE_ALL = everybody. An admin sees the
  address and everything known about the place; a player sees the country, the city and the
  provider, and their own address only. }
procedure ViewLocate(Slot: Integer; const Who: string; Mode: Integer; IsAdmin: Boolean);
var
  i, n, Acc, NW, AW: Integer;
  Low: string;
  Rows: array[1..32] of TOnlineRow;
  Shown: array[1..32] of Boolean;
  Typed: Boolean;
begin
  Low := '';
  { "#12" (typed, or what /locateid and /locatep become): the player on account 12, with the
    note of a "#12" that is somebody's name as well (ResolveProfileFor); a name in double quotes
    is always a name. A # with anything else behind it is a name too. }
  Acc := -1;
  if Mode = LOCATE_NAME then
    if IsAccountForm(Who, Acc, Typed) then
    begin
      Acc := ResolveProfileFor(Slot, Who);
      if Acc < 0 then
      begin
        Say(Slot, CLR_WARN, 'No account found for: ' + ShownText(Trim(Who)));
        Exit;
      end;
    end
    else Low := LowerCase(UnquotedText(Who));
  NW := 4;
  AW := 7;
  n := 0;
  for i := 1 to 32 do
  begin
    Rows[i] := OnlineRow(i);
    Shown[i] := False;
    if not Rows[i].Here then Continue;
    if (Mode = LOCATE_SELF) and (i <> Slot) then Continue;
    if Mode = LOCATE_NAME then
      if Acc >= 0 then
      begin
        if Rows[i].Profile <> Acc then Continue;
      end
      else if (Low <> '') and (Pos(Low, LowerCase(Rows[i].Name)) = 0) then Continue;
    Shown[i] := True;
    Inc(n);
    NW := Max(NW, Length(Rows[i].Name));
    AW := Max(AW, Length(Rows[i].IP));
  end;
  if NW > 24 then NW := 24;
  if AW > 39 then AW := 39;
  SayHeader(Slot, 'Where the players come from');
  if n > 0 then
    Say(Slot, CLR_MAIN, Pad('Slot', 4, 1) + ' | ' + Pad('Name', NW, 0) + ' | ' +
        Pad('Address', AW, 0) + ' | Where');
  for i := 1 to 32 do
    if Shown[i] then
      Say(Slot, CLR_DATA, Pad(IntToStr(i), 4, 1) + ' | ' + Pad(Rows[i].Name, NW, 0) + ' | ' +
          Pad(AddressFor(Slot, Rows[i].Profile, Rows[i].IP), AW, 0) + ' | ' + WhereFor(Slot, Rows[i].IP));
  if n = 0 then
  begin
    if Mode = LOCATE_SELF then Say(Slot, CLR_WARN, 'Your place is not known yet, try again in a moment.')
    else if Mode = LOCATE_ALL then Say(Slot, CLR_WARN, 'Nobody is playing right now.')
    else if Acc >= 0 then Say(Slot, CLR_WARN, 'Account #' + IntToStr(Acc) + ' is not on the server.')
    else Say(Slot, CLR_WARN, 'Nobody on the server has that in the name.');
  end;
end;

{ ---------------- the database ---------------- }

{ a long line of /storage over several: the words go on under the text, not under the label }
procedure SayLabelled(Slot, Color: Integer; const Lab, Text: string);
var
  Rest, Line, Head: string;
  Room, Cut: Integer;
begin
  Head := Pad(Lab, 10, 0) + ': ';
  Room := VIEW_WIDTH - Length(Head);
  Rest := Text;
  repeat
    if Length(Rest) <= Room then
    begin
      Line := Rest;
      Rest := '';
    end
    else
    begin
      Cut := Room + 1;
      while (Cut > 1) and (Rest[Cut] <> ' ') do Dec(Cut);
      if Cut <= 1 then Cut := Room + 1;
      Line := Copy(Rest, 1, Cut - 1);
      Rest := TrimLeft(Copy(Rest, Cut, MaxInt));
    end;
    Say(Slot, Color, Head + Line);
    Head := StringOfChar(' ', Length(Head));
  until Rest = '';
end;

{ 2.2.0, Engine = mysql: the website and the limits in effect (af_web.inc) }
procedure SayWebState(Slot: Integer);
var
  L: TStringList;
  i, p, q, Color: Integer;
  Line: string;
begin
  L := TStringList.Create;
  try
    WebStorageLines(L);
    for i := 0 to L.Count - 1 do
    begin
      Line := L[i];
      p := Pos('|', Line);
      q := Pos('|', Copy(Line, p + 1, MaxInt)) + p;
      if (p <> 2) or (q <= p) then Continue;
      case Line[1] of
        'W': Color := CLR_WARN;
        'D': Color := CLR_DATA;
      else
        Color := CLR_MAIN;
      end;
      SayLabelled(Slot, Color, Copy(Line, p + 1, q - p - 1), Copy(Line, q + 1, MaxInt));
    end;
  finally L.Free; end;
end;

{ ---------------- 2.3.0: one command explained, the own days and time, the limits, the ties of a pair ---------------- }

{ (CMD-AF-05) one command explained, as far as the one who asks may use it: an admin sees the / forms, a player the ! forms
  of the reach the settings give (about themselves only: no names); a command of the admins or out of the reach is not told }
procedure ViewCommandHelp(Slot: Integer; IsAdmin: Boolean; const Asked: string);
var
  C, P, Use, What, Ranges: string;
  Scope: Integer;
  Full: Boolean;
begin
  C := LowerCase(Trim(Asked));
  if Pos(' ', C) > 0 then C := Copy(C, 1, Pos(' ', C) - 1);
  while (C <> '') and ((C[1] = '!') or (C[1] = '/')) do Delete(C, 1, 1);
  if IsAdmin then P := CMD_PREFIX else P := '!';
  if not IsKnownCommand(C) then
  begin
    Say(Slot, CLR_WARN, 'No AntiFake command ' + C + '. ' + P + 'af_help lists them.');
    Exit;
  end;
  C := InternalName(C);
  Scope := ScopeOfCommand(C);
  if not IsAdmin and ((Scope = 0) or (NeedsFullScope(C) and (Scope < 2))) then
  begin
    Say(Slot, CLR_WARN, 'No help for ' + C + ' here. ' + P + 'af_help lists yours.');
    Exit;
  end;
  Full := IsAdmin or (Scope >= 2);
  Use := P + C;
  What := '';
  Ranges := '';
  if (C = 'visits') or (C = 'uniquevisits') or (C = 'uvisits') or (C = 'locations') then
  begin
    if Full then Use := Use + ' [p] [range]' else Use := Use + ' [range]';
    if C = 'visits' then What := 'the visits kept: when, how long'
    else if C = 'locations' then What := 'the places of the visits kept'
    else What := 'the visits kept, one line per address';
    if not Full then What := 'your own ' + Copy(What, 5, MaxInt);
    Ranges := '7d, 30d, all, a..b';
  end
  else if (C = 'mystatus') or (C = 'status') or (C = 'statusa') then
  begin
    if (C <> 'mystatus') and Full then Use := Use + ' p';
    What := 'the account: names, time, first and last visit';
  end
  else if (C = 'mynames') or (C = 'privacy') or (C = 'privacyall') then
  begin
    if C = 'mynames' then Use := Use + ' [sort]' else Use := Use + ' p';
    What := 'the names used, with the times';
  end
  else if (C = 'steam') or (C = 'mysteam') then
  begin
    if (C = 'steam') and Full then Use := Use + ' [p]';
    What := 'what Steam says: name, country, bans';
  end
  else if C = 'af_days' then
  begin
    Use := Use + ' [7d|30d]';
    What := 'on how many days you began a visit';
    Ranges := '7d, 30d';
  end
  else if C = 'af_balance' then
    What := 'your time: playing and spectating'
  else if (C = 'visitstats') or (C = 'visitmetrics') then
  begin
    Use := Use + ' [range]';
    What := 'the visits of the server in sums';
    Ranges := '7d, 30d, all, a..b';
    if IsAdmin then What := What + '; coverage: what they miss';
  end
  else if (C = 'lastvisits') or (C = 'lastvisitors') then
  begin
    Use := Use + ' [range]';
    What := 'who came last, newest first';
    Ranges := '7d, 30d, all, a..b';
  end
  else if (C = 'locate') or (C = 'locateall') then
    What := 'where a player plays from (country, region)'
  else if (C = 'online') or (C = 'listonline') or (C = 'showid') or (C = 'showprofileid') then
    What := 'the players here with their account numbers'
  else if (C = 'listprofiles') or (C = 'listprofilesonline') then
  begin
    Use := Use + ' [sort] [asc|desc]';
    What := 'every account, sorted';
  end
  else if (C = 'search') or (C = 'searchall') then
  begin
    Use := Use + ' t*';
    What := 'accounts by a name (searchall: every name ever used)';
  end
  else if (C = 'multi') or (C = 'multiaccounts') then
  begin
    Use := Use + ' [p|strong|top|stats]';
    What := 'accounts that look like one person';
  end
  else if C = 'af_pair' then
  begin
    Use := Use + ' a* b*';
    What := 'why two accounts look tied: points and signals';
  end
  else if C = 'storage' then
  begin
    Use := Use + ' [save|backups|retention|preview visits]';
    What := 'the database file, the copies, the limits';
  end
  else if C = 'steamstatus' then
  begin
    Use := Use + ' [freshness]';
    What := 'the Steam queue; freshness: how old the data is';
  end
  else if (C = 'help') or (C = 'antifake') then
  begin
    Use := P + 'af_help [command]';
    What := 'the commands, or one of them explained';
  end
  else
    What := 'see ' + P + 'af_help';
  if Ranges <> '' then
    Say(Slot, CLR_MAIN, Use + ' | ' + What + ' | range ' + Ranges)
  else
    Say(Slot, CLR_MAIN, Use + ' | ' + What);
end;

{ (CMD-AF-01) on how many days of the last 7 (30) the player began a visit, by the visits kept; no dates and no names. The
  history may miss days when the account keeps as many visits as it may and its oldest is inside the period, or when the
  visits are kept fewer days than the period }
procedure ViewAfDays(Slot: Integer; const Params: string);
var
  Idx, Days, k, j, n, Kept, KeepDays: Integer;
  Since, Oldest: Double;
  Seen: array of LongInt;
  Day: LongInt;
  Known, Partial: Boolean;
  Line: string;
begin
  Days := 7;
  if LowerCase(Trim(Params)) = '30d' then Days := 30
  else if (Trim(Params) <> '') and (LowerCase(Trim(Params)) <> '7d') then
  begin
    Say(Slot, CLR_WARN, 'Usage: !af_days [7d|30d]');
    Exit;
  end;
  Idx := OnlineProfileOf(Slot);
  if Idx < 0 then
  begin
    Say(Slot, CLR_WARN, 'You have no account here yet.');
    Exit;
  end;
  Since := Now - Days;
  n := 0;
  Kept := 0;
  Oldest := 0;
  SetLength(Seen, 0);
  LockProfiles;
  try
    if Idx >= ProfileCount then Exit;
    for k := 0 to High(Profiles[Idx].Visits) do
    begin
      if (Oldest = 0) or (Profiles[Idx].Visits[k].Started < Oldest) then Oldest := Profiles[Idx].Visits[k].Started;
      if Profiles[Idx].Visits[k].Started < Since then Continue;
      Inc(Kept);
      Day := Trunc(Profiles[Idx].Visits[k].Started);
      Known := False;
      for j := 0 to n - 1 do
        if Seen[j] = Day then Known := True;
      if not Known then
      begin
        SetLength(Seen, n + 1);
        Seen[n] := Day;
        Inc(n);
      end;
    end;
    KeepDays := RetEffective(RET_VISIT_DAYS);
    Partial := ((Length(Profiles[Idx].Visits) >= VisitLimit) and (Oldest > Since)) or ((KeepDays > 0) and (KeepDays < Days));
  finally UnlockProfiles; end;
  Line := Format('%d days | began a visit on %d of them | %d visits kept', [Days, n, Kept]);
  if Partial then Line := Line + ' | the history may be incomplete';
  Say(Slot, CLR_MAIN, Line);
end;

{ (CMD-AF-02) the own time recorded: playing and spectating, of the two together; no Steam, address or number }
procedure ViewAfBalance(Slot: Integer);
var
  Idx: Integer;
  Played, Spect, Total: Int64;
  Share: Integer;
begin
  Idx := OnlineProfileOf(Slot);
  if Idx < 0 then
  begin
    Say(Slot, CLR_WARN, 'You have no account here yet.');
    Exit;
  end;
  LockProfiles;
  try
    if Idx >= ProfileCount then Exit;
    Played := Profiles[Idx].Profile.TimePlayed;
    Spect := Profiles[Idx].Profile.TimeOnSpectator;
  finally UnlockProfiles; end;
  if Played < 0 then Played := 0;
  if Spect < 0 then Spect := 0;
  Total := Played + Spect;
  if Total <= 0 then
  begin
    Say(Slot, CLR_INFO, 'No time recorded yet.');
    Exit;
  end;
  Share := Round(100 * Played / Total);
  Say(Slot, CLR_MAIN, Format('Recorded %s | playing %d%% | spectating %d%%', [SecondsText(Total), Share, 100 - Share]));
end;

{ (CMD-AF-07) what the visits of the last 7 (30) days miss: no country (empty or ??) and no server mark; the two may
  overlap. Sums only }
procedure ViewVisitCoverage(Slot: Integer; const Params: string);
var
  i, k, Days, Total, NoCountry, NoServer: Integer;
  Since: Double;
  CC: string;
begin
  Days := 7;
  if LowerCase(Trim(Params)) = '30d' then Days := 30
  else if (Trim(Params) <> '') and (LowerCase(Trim(Params)) <> '7d') then
  begin
    Say(Slot, CLR_WARN, 'Usage: ' + CMD_PREFIX + 'visitstats coverage [7d|30d]');
    Exit;
  end;
  Since := Now - Days;
  Total := 0;
  NoCountry := 0;
  NoServer := 0;
  LockProfiles;
  try
    for i := 0 to ProfileCount - 1 do
      for k := 0 to High(Profiles[i].Visits) do
        if Profiles[i].Visits[k].Started >= Since then
        begin
          Inc(Total);
          CC := Trim(string(Profiles[i].Visits[k].CountryCode));
          if (CC = '') or (CC = '??') then Inc(NoCountry);
          if Profiles[i].Visits[k].Servers = 0 then Inc(NoServer);
        end;
  finally UnlockProfiles; end;
  if Total = 0 then
  begin
    Say(Slot, CLR_INFO, Format('%d days | no visits kept', [Days]));
    Exit;
  end;
  Say(Slot, CLR_MAIN, Format('%d days | %d visits kept | no country %d (%d%%) | no server %d (%d%%)',
    [Days, Total, NoCountry, Round(100 * NoCountry / Total), NoServer, Round(100 * NoServer / Total)]));
  if VisitServerBit = 0 then
    Say(Slot, CLR_DATA, 'This server marks no visit: its MysqlServerId is not 1-16.');
end;

function RetValueText(V: Integer): string;
begin
  if V <= 0 then Result := 'no limit' else Result := IntToStr(V);
end;

{ (CMD-AF-08) every limit of keeping: the value of this server and the one in effect (with one database for all, the most
  any of them keeps), and whether the cutting works; no hosts, paths or players }
procedure ViewRetention(Slot: Integer);
var
  k: Integer;
  State: string;
begin
  SayHeader(Slot, 'Storage: what is kept');
  for k := 0 to High(RET_KEYS) do
    Say(Slot, CLR_MAIN, Pad(RET_KEYS[k], 15, 0) + ': here ' + RetValueText(RetOwn(Settings, k)) + ' / in effect ' +
      RetValueText(RetEffective(k)));
  case RetentionHold of
    HOLD_NONE: State := 'cutting works';
    HOLD_NOT_READ: State := 'cutting waits: the other servers are not read yet';
    HOLD_PEER: State := 'cutting waits: server ' + IntToStr(RetHoldServer) + ' published no limits';
    HOLD_BAD_SETTING: State := 'cutting waits: a wrong value of ' + RetBadText(Settings);
  else
    State := 'cutting waits';
  end;
  Say(Slot, CLR_DATA, Pad('State', 15, 0) + ': ' + State);
  Say(Slot, CLR_DATA, Pad('Visits/account', 15, 0) + ': ' + IntToStr(VisitLimit) + ' now');
  if RetentionShared then
    Say(Slot, CLR_DATA, 'In effect = the most any server of the database keeps.');
end;

{ (CMD-AF-09) what the limits of the visits in effect would take now, counted on the starts only: first the age
  (VisitKeepDays), then the count left (VisitKeepCount); nothing is changed. Sums only }
procedure ViewVisitPreview(Slot: Integer);
var
  i, k, Days, Keep, Accounts, ByAge, ByCount, Left: Integer;
  Limit: Double;
  Hit: Boolean;
begin
  Days := RetEffective(RET_VISIT_DAYS);
  Keep := RetEffective(RET_VISIT_COUNT);
  if (Keep <= 0) or (Keep > MAX_VISITS_HARD) then Keep := MAX_VISITS_HARD;
  Limit := Now - Days;
  Accounts := 0;
  ByAge := 0;
  ByCount := 0;
  LockProfiles;
  try
    for i := 0 to ProfileCount - 1 do
    begin
      Left := 0;
      Hit := False;
      for k := 0 to High(Profiles[i].Visits) do
        if (Days > 0) and (Profiles[i].Visits[k].Started < Limit) then
        begin
          Inc(ByAge);
          Hit := True;
        end
        else
          Inc(Left);
      if Left > Keep then
      begin
        Inc(ByCount, Left - Keep);
        Hit := True;
      end;
      if Hit then Inc(Accounts);
    end;
  finally UnlockProfiles; end;
  Say(Slot, CLR_MAIN, Format('Preview | %d accounts | %d visits by age | %d more by the count | nothing changed',
    [Accounts, ByAge, ByCount]));
  Say(Slot, CLR_DATA, 'An estimate of now, by the limits in effect: ' + RetValueText(Days) + ' days, ' + IntToStr(Keep) +
    ' visits an account.');
  if RetentionHold <> HOLD_NONE then
    Say(Slot, CLR_WARN, 'The cutting waits now (' + CMD_PREFIX + 'storage retention): it takes this once it works.');
end;

{ (CMD-AF-10) why two accounts of this server look tied: the points of each signal and of the names, the thresholds of a
  report and the verdict of an admin; only for a pair the list of the links of this server has. A hint, no decision }
procedure ViewPair(Slot: Integer; const Params: string);
var
  W: TStringList;
  A, B, Bits, Score, Sig, Pts, n, q, V, k: Integer;
  Reasons, R1, Parts, NameA, NameB: string;
  Links: TStringList;
const
  SIGNALS: array[0..3] of Integer = (LINK_COMPUTER, LINK_STEAM, LINK_ADDRESS, LINK_NETWORK);
begin
  W := TStringList.Create;
  try
    SplitWords(Params, W);
    if W.Count <> 2 then
    begin
      Say(Slot, CLR_WARN, 'Usage: ' + CMD_PREFIX + 'af_pair <#a> <#b>');
      Exit;
    end;
    A := ResolveProfileFor(Slot, W[0]);
    B := ResolveProfileFor(Slot, W[1]);
  finally W.Free; end;
  if (A < 0) or (B < 0) then
  begin
    Say(Slot, CLR_WARN, 'No such account here.');
    Exit;
  end;
  if A = B then
  begin
    Say(Slot, CLR_WARN, 'That is one account twice.');
    Exit;
  end;
  Bits := 0;
  LockProfiles;
  try
    if (A >= ProfileCount) or (B >= ProfileCount) then Exit;
    Links := TStringList.Create;
    try
      CollectLinks(A, Links);
      q := Links.IndexOf(IntToStr(B));
      if q >= 0 then Bits := Integer(PtrInt(Links.Objects[q]));
    finally Links.Free; end;
    V := VerdictOf(A, B);
    NameA := GetProfileActiveName(A);
    NameB := GetProfileActiveName(B);
  finally UnlockProfiles; end;
  if (Bits = 0) and (V = VERDICT_NONE) then
  begin
    Say(Slot, CLR_INFO, Format('#%d and #%d: no tie in the list of this server.', [A, B]));
    Exit;
  end;
  Score := LinkScoreOf(NameA, NameB, True, Bits, Reasons, Sig);
  Parts := '';
  for k := 0 to High(SIGNALS) do
    if ((Bits and SIGNALS[k]) <> 0) and not ((SIGNALS[k] = LINK_NETWORK) and ((Bits and LINK_ADDRESS) <> 0)) then
    begin
      Pts := LinkScoreOf('', '', False, SIGNALS[k], R1, n);
      Parts := Parts + ' | ' + R1 + ' +' + IntToStr(Pts);
    end;
  Pts := LinkScoreOf(NameA, NameB, True, 0, R1, n);
  if Pts > 0 then Parts := Parts + ' | ' + R1 + ' +' + IntToStr(Pts);
  Say(Slot, CLR_MAIN, Format('#%d and #%d: %d/100 | %d signals', [A, B, Score, Sig]) + Parts);
  if V = VERDICT_NONE then R1 := 'no verdict yet' else R1 := 'verdict: ' + VerdictText(V);
  Say(Slot, CLR_DATA, Format('A report needs %d points and %d signals | %s | a hint to check, no decision',
    [Settings.MultiReportScore, Settings.MultiMinSignals, R1]));
end;

{ (CMD-AF-12) how old the Steam data of the accounts with a Steam account is, by the rule of asking again (SteamRefreshDays,
  sooner while the bans are unsure): fresh, to be asked again at the next join, kept for another Steam account than the one
  used now, missing. Sums only }
procedure ViewSteamFreshness(Slot: Integer);
var
  i, Kept, Fresh, Stale, Other, Missing: Integer;
  Act, Id: string;
  Age: Double;
begin
  Kept := 0;
  Fresh := 0;
  Stale := 0;
  Other := 0;
  Missing := 0;
  LockProfiles;
  try
    for i := 0 to ProfileCount - 1 do
    begin
      Act := SteamToId64(GetProfileActiveSteam(i));
      if Act = '' then Continue;
      Id := Trim(string(Profiles[i].Steam.SteamId));
      if (Id = '') or (Profiles[i].Steam.Fetched <= 0) then
      begin
        Inc(Missing);
        Continue;
      end;
      Inc(Kept);
      Age := Now - Profiles[i].Steam.Fetched;
      if Id <> Act then Inc(Other)
      else if (Age < Settings.SteamRefreshDays) and (((Profiles[i].Steam.Filler and STEAM_BANS_UNSURE) = 0) or
        (Age < STEAM_BANS_RETRY)) then Inc(Fresh)
      else Inc(Stale);
    end;
  finally UnlockProfiles; end;
  Say(Slot, CLR_MAIN, Format('Steam data: kept %d | fresh %d | to ask again %d | of another Steam account %d | missing %d | period %d days',
    [Kept, Fresh, Stale, Other, Missing, Settings.SteamRefreshDays]));
  if Settings.SteamKey = '' then
    Say(Slot, CLR_WARN, 'No SteamApiKey: nothing is asked.');
end;

procedure ViewStorage(Slot: Integer; const What: string);
var
  Files: TStringList;
  i: Integer;
  Name: string;
begin
  if (What = 'backups') or (What = 'copies') then
  begin
    Files := ListBackupFiles(CurrentDbPath);
    try
      if Files.Count = 0 then
      begin
        Say(Slot, CLR_WARN, 'No copies yet (one is made every BackupHours after a full write).');
        Exit;
      end;
      SayHeader(Slot, 'Copies kept, oldest first');
      for i := 0 to Files.Count - 1 do
        Say(Slot, CLR_DATA, Pad(IntToStr(i + 1), 4, 1) + ' | ' + Files[i]);
      Say(Slot, CLR_DATA, 'Put one back: ' + CMD_PREFIX +
          'storage restore <name>, then restart the server.');
    finally Files.Free; end;
    Exit;
  end;
  if Copy(What, 1, 8) = 'restore ' then
  begin
    { a name in double quotes is the name without them }
    Name := UnquotedText(Copy(What, 9, Length(What)));
    if Name = '' then
    begin
      Say(Slot, CLR_WARN, 'Usage: ' + CMD_PREFIX + 'storage restore <name from ' +
          CMD_PREFIX + 'storage backups>');
      Exit;
    end;
    if RestoreBackupFile(Name) then
    begin
      Say(Slot, CLR_INFO, Name + ' is now the database file.');
      Say(Slot, CLR_INFO, 'The one that was there was kept as .replaced-<date> - nothing was deleted.');
      Say(Slot, CLR_WARN, 'Restart the server to read it. Until then nothing is written over it.');
      { with one database for every server the file is only its cache }
      if Settings.MysqlEngine = ENGINE_MYSQL then
        Say(Slot, CLR_WARN, 'Engine = mysql: this file is only the cache - the next start reads the shared database.');
      LoadError := True;
    end
    else
    begin
      { a restore is also refused while a full write runs: the name alone was not the answer }
      Say(Slot, CLR_ERROR, 'That copy could not be put in place now: either the name is wrong (' +
          CMD_PREFIX + 'storage backups lists them)');
      Say(Slot, CLR_ERROR, 'or a full write is running - try again in a moment.');
    end;
    Exit;
  end;
  { 2.3.0 (CMD-AF-08, CMD-AF-09) }
  if What = 'retention' then
  begin
    ViewRetention(Slot);
    Exit;
  end;
  if (What = 'preview visits') or (What = 'preview') then
  begin
    ViewVisitPreview(Slot);
    Exit;
  end;
  if (What = 'mirror') or (What = 'mysql') then
  begin
    if StartMirrorFor(Slot, Name) then
      Say(Slot, CLR_INFO, 'Writing the copy into MySQL now; you hear when it is done.')
    else
      Say(Slot, CLR_WARN, Name);
    Exit;
  end;
  SayHeader(Slot, 'Storage');
  Say(Slot, CLR_MAIN, Pad('File', 10, 0) + ': ' + CurrentDbPath);
  Say(Slot, CLR_MAIN, Pad('Journal', 10, 0) + ': ' + JournalStatusText);
  Say(Slot, CLR_MAIN, Pad('MySQL', 10, 0) + ': ' + MysqlStatusText);
  if Settings.MysqlEngine = ENGINE_MYSQL then SayWebState(Slot);
  { BackupHours = 0 means no copies at all, not "every 0 h" }
  if Settings.BackupHours > 0 then
    Say(Slot, CLR_MAIN, Pad('Full write', 10, 0) + ': every ' + IntToStr(Settings.SaveMinutes) +
        ' minutes, copies every ' + IntToStr(Settings.BackupHours) + ' h (keeping ' +
        IntToStr(Settings.BackupKeep) + ')')
  else
    Say(Slot, CLR_MAIN, Pad('Full write', 10, 0) + ': every ' + IntToStr(Settings.SaveMinutes) +
        ' minutes, no copies (BackupHours = 0)');
  { a copy put back with /storage restore stops the writes the same way, and was reported as a
    database that could not be read }
  if LoadError then
    Say(Slot, CLR_ERROR, Pad('State', 10, 0) + ': nothing is written until the next start - the ' +
        'database could not be read, or a copy was put back')
  else
    Say(Slot, CLR_DATA, Pad('State', 10, 0) + ': fine');
  { the copy for a website belongs to Engine = mirror }
  if Settings.MysqlEngine = ENGINE_MIRROR then
    Say(Slot, CLR_DATA, 'More: ' + CMD_PREFIX + 'storage save, backups, restore <name>, retention, preview visits, mirror')
  else
    Say(Slot, CLR_DATA, 'More: ' + CMD_PREFIX + 'storage save, backups, restore <name>, retention, preview visits');
end;
