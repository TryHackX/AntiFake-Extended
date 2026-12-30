{ ---------------------------------------------------------------------------------------
  AntiFake Extended - the views that answer at once: the help, Steam, the ties of one account,
  the players on the server, where they come from and the storage. The dispatcher that picks
  one is in af_run.inc.
  --------------------------------------------------------------------------------------- }

{ ---------------- the help ---------------- }

{ Every command the one who asks may use, in the form they type it: a player sees what the
  [PlayerCommands] reach of the server gives them, with the sign of the players (SignOf), an admin
  sees that and the admin commands, with /. The pages of a list are said once, under their own heading. }
procedure ViewHelp(Slot: Integer; IsAdmin: Boolean);
const
  { three columns of 33 in every section, so they stand under each other all the way down }
  HELP_COLS = 3;
  HELP_COLW = 33;
var
  L: TStringList;
  P, Own, Title: string;
  CanName: Boolean;

  { a part of a section of the admins, its title before the first one: somebody with rights by their
    SteamID sees the commands they have }
  procedure AdminGrid;
  var
    k: Integer;
  begin
    if ViewerRights[Slot] <> '' then
      for k := L.Count - 1 downto 0 do
        if not RightsHave(ViewerRights[Slot], L[k]) then L.Delete(k);
    if L.Count = 0 then Exit;
    if Title <> '' then SaySection(Slot, Title);
    Title := '';
    SayGrid(Slot, L, HELP_COLS, HELP_COLW, CLR_DATA);
  end;

begin
  P := PrefixFor(Slot);
  Own := SignOf(False, False);
  { a player who may ask about somebody else, and so needs the forms of naming one }
  CanName := IsAdmin or (Settings.CmdVisits > 1) or (Settings.CmdStatus > 1) or
    (Settings.CmdNames > 1) or (Settings.CmdStopSteam > 1) or (Settings.CmdSearch > 1) or
    (Settings.CmdMulti > 1) or ((Settings.CmdLocate > 1) and Settings.GeoEnabled);
  L := TStringList.Create;
  try
    SayHeader(Slot, 'AntiFake Extended ' + AF_VERSION + ' - commands');

    SaySection(Slot, 'Your account');
    if Settings.CmdStatus > 0 then L.Add(Own + 'mystatus');
    if Settings.CmdNames > 0 then L.Add(Own + 'mynames [sort]');
    if Settings.CmdVisits > 0 then L.Add(Own + 'visits [range]');
    if Settings.CmdVisits > 0 then L.Add(Own + 'uniquevisits [range]');
    if Settings.CmdVisits > 0 then L.Add(Own + 'locations [range]');
    if Settings.CmdStopSteam > 0 then L.Add(Own + 'steam');
    if Settings.CmdVisits > 0 then L.Add(Own + 'af_days [7d|30d]');
    if Settings.CmdStatus > 0 then L.Add(Own + 'af_balance');
    { the places come from the geo lookups, as for the admins below }
    if (Settings.CmdLocate > 0) and Settings.GeoEnabled then L.Add(Own + 'locate');
    if L.Count = 0 then L.Add('(nothing - the admin turned the ! commands off)');
    SayGrid(Slot, L, HELP_COLS, HELP_COLW, CLR_MAIN);

    if Settings.CmdVisitStats > 0 then L.Add(Own + 'visitstats [range]');
    if Settings.CmdVisitsOf > 1 then L.Add(Own + 'visitsof c* [range]');
    if Settings.CmdVisits > 1 then L.Add(Own + 'lastvisits [range]');
    { who came, when and for how long, without addresses: PlayerLastVisitors }
    if Settings.CmdLastVisitors > 1 then L.Add(Own + 'lastvisitors [range]');
    if Settings.CmdProfiles > 1 then L.Add(Own + 'online');
    if Settings.CmdProfiles > 1 then L.Add(Own + 'listprofiles [sort] [asc|desc]');
    if Settings.CmdHelp > 0 then L.Add(Own + 'antifake');
    if L.Count > 0 then
    begin
      SaySection(Slot, 'The server');
      SayGrid(Slot, L, HELP_COLS, HELP_COLW, CLR_MAIN);
    end;

    if Settings.CmdVisits > 1 then L.Add(Own + 'visits p*');
    if Settings.CmdVisits > 1 then L.Add(Own + 'visitsp r*');
    if Settings.CmdVisits > 1 then L.Add(Own + 'visitsid s*');
    if Settings.CmdVisits > 1 then L.Add(Own + 'visitsi n*');
    if Settings.CmdVisits > 1 then L.Add(Own + 'uniquevisits p*');
    if Settings.CmdVisits > 1 then L.Add(Own + 'locations p*');
    if Settings.CmdStatus > 1 then L.Add(Own + 'statusa p*');
    if Settings.CmdNames > 1 then L.Add(Own + 'privacy k* p*');
    if Settings.CmdNames > 1 then L.Add(Own + 'privacyall k* p*');
    if Settings.CmdStopSteam > 1 then L.Add(Own + 'steam p*');
    if (Settings.CmdLocate > 1) and Settings.GeoEnabled then L.Add(Own + 'locate p*');
    if (Settings.CmdLocate > 1) and Settings.GeoEnabled then L.Add(Own + 'locateall');
    { everything PlayerSearch opens, not only two of them }
    if Settings.CmdSearch > 1 then L.Add(Own + 'af_search t*');
    if Settings.CmdSearch > 1 then L.Add(Own + 'searchall t*');
    if Settings.CmdSearch > 1 then L.Add(Own + 'smartsearch t*');
    if Settings.CmdSearch > 1 then L.Add(Own + 'checkp k* p*');
    if Settings.CmdSearch > 1 then L.Add(Own + 'checkd k* v*');
    if (Settings.CmdSearch > 1) and Settings.GeoEnabled then L.Add(Own + 'geosearch t*');
    if (Settings.CmdSearch > 1) and Settings.GeoEnabled then L.Add(Own + 'showlocate k* p*');
    if Settings.CmdMulti > 1 then L.Add(Own + 'multi p*');
    if L.Count > 0 then
    begin
      SaySection(Slot, 'About other players');
      SayGrid(Slot, L, HELP_COLS, HELP_COLW, CLR_MAIN);
    end;
    L.Clear;

    if IsAdmin then
    begin
      Title := 'Admin: who is who';
      L.Add('/af_search t*');
      L.Add('/searchall t*');
      L.Add('/smartsearch t*');
      L.Add('/statusa p*');
      L.Add('/privacy k* p*');
      L.Add('/privacyall k* p*');
      L.Add('/checkp k* p*');
      L.Add('/checkd k* v*');
      L.Add('/listprofiles [sort] [asc|desc]');
      { /online and /showid take nothing }
      L.Add('/online');
      L.Add('/showid');
      L.Add('/steam [p]');
      AdminGrid;

      Title := 'Admin: visits and places';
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
      AdminGrid;
      L.Add('/visitstats [range]');
      L.Add('/visitsof c* [range]');
      L.Add('/lastvisits [range]');
      L.Add('/lastvisitors [range]');
      if Settings.GeoEnabled then L.Add('/showlocate k* p*');
      if Settings.GeoEnabled then L.Add('/geosearch t*');
      if Settings.GeoEnabled then L.Add('/locate [p]');
      if Settings.GeoEnabled then L.Add('/locateall');
      AdminGrid;

      Title := 'Admin: accounts that look like one person';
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
      AdminGrid;

      Title := 'Admin: the database';
      L.Add('/storage');
      L.Add('/storage save');
      L.Add('/storage backups');
      L.Add('/storage restore f*');
      L.Add('/storage retention');
      L.Add('/storage preview visits');
      { the copy for a website belongs to Engine = mirror, as in /storage }
      if Settings.MysqlEngine = ENGINE_MIRROR then L.Add('/storage mirror');
      L.Add('/af_forget a* [code]');
      AdminGrid;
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
      if MayUse(Slot, 'online') then
        Say(Slot, CLR_DATA, 'r = row of your last list  s = slot (' + P + 'online)  n = position in ZitroStats !top')
      else
        Say(Slot, CLR_DATA, 'r = row of your last list  s = slot  n = position in ZitroStats !top');
    end;
    if IsAdmin or (Settings.CmdNames > 1) or (Settings.CmdSearch > 1) or (Settings.CmdVisitsOf > 1) then
      Say(Slot, CLR_DATA, 'k = kind: n (name), s (steam), h (hwid), i (ip)   c = country or ISO code   v = a value   t = text');
    Say(Slot, CLR_DATA, RangeLegend);
    Say(Slot, CLR_DATA, 'sort = ' + SORT_WORDS + ' (turned round: id-, count+, time+, latest+, first-)');
    if IsAdmin or (Settings.CmdProfiles > 1) then
      Say(Slot, CLR_DATA, 'listprofiles sort = ' + LIST_SORT_WORDS + ' (desc if alone)');
    { no byname: nothing lists the visits by name }
    if IsAdmin or (Settings.CmdVisits > 0) then
      Say(Slot, CLR_DATA, 'visits also take masked (VPN or hosting only), clean (without), bycountry, byip, sort:<what>');
    if IsAdmin and (MayUse(Slot, 'multiset') or MayUse(Slot, 'af_pair')) then
      Say(Slot, CLR_DATA, 'a, b = account numbers   w = same, family, ignore or clear');
    if IsAdmin and MayUse(Slot, 'storage') then
      Say(Slot, CLR_DATA, 'f = a copy from /storage backups');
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
  { a worker waits for the lock: giving up after a moment would answer nothing at all while a full
    write holds it }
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
  { "none" only when Steam said so in its last answer about them }
  if Unsure and (Vac = 0) and (GameB = 0) and (Comm = 0) and (Trade = 0) then
    Say(Slot, CLR_WARN, Pad('Bans', 9, 0) + ': not known yet; asked again at the next join or ' + PrefixFor(Slot) +
        'steam, an hour from now at the earliest')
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
    { on a worker: it waits for the lock, where giving up would answer nothing at all, or half a
      table, while a full write holds it }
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
    { "computer+steam+address" is 22 letters }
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
    Say(Slot, CLR_DATA, ScoreLegend);
    { /multiset is for admins: a player with PlayerMulti = all is not sent to it }
    if ViewerAdmin[Slot] then
      Say(Slot, CLR_DATA, 'Say what a pair is: ' + CMD_PREFIX + 'multiset #' + IntToStr(Idx) +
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
procedure ViewLocate(Slot: Integer; const Who: string; Mode: Integer);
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
        SayNoAccount(Slot, Who);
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

const
  { the width of the labels of /storage }
  STORAGE_LABEL = 10;

{ Engine = mysql: the website and the limits in effect (af_web.inc) }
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
      SayLabelled(Slot, Color, Copy(Line, p + 1, q - p - 1), STORAGE_LABEL, Copy(Line, q + 1, MaxInt));
    end;
  finally L.Free; end;
end;

{ ---------------- one command explained, the own days and time, the limits, the ties of a pair
  ---------------- }

{ One command explained (COMMAND_HELP), as far as the one who asks may use it: a player whose reach is "self" gets no
  names and no forms, and a command of the admins or out of the reach is not told. }
procedure ViewCommandHelp(Slot: Integer; IsAdmin: Boolean; const Asked: string);
var
  C, Stem, Inner, P, Args: string;
  Scope, Form: Integer;
  Full: Boolean;
  Row: TCommandHelp;
begin
  P := PrefixFor(Slot);
  C := LowerCase(Trim(Asked));
  if Pos(' ', C) > 0 then C := Copy(C, 1, Pos(' ', C) - 1);
  while (C <> '') and ((C[1] = '!') or (C[1] = '/')) do Delete(C, 1, 1);
  Form := FormOf(C, Stem);
  if not IsKnownCommand(Stem) then
  begin
    Say(Slot, CLR_WARN, 'No AntiFake command ' + C + '. ' + P + 'af_help lists them.');
    Exit;
  end;
  Inner := InternalName(Stem);
  Scope := ScopeOfCommand(Inner);
  Full := IsAdmin or (Scope >= 2);
  if not Full and ((Scope = 0) or NeedsFullScope(Inner) or (Form <> FORM_NONE)) then
  begin
    Say(Slot, CLR_WARN, 'No help for ' + C + ' here. ' + P + 'af_help lists yours.');
    Exit;
  end;
  Row := COMMAND_HELP[HelpRow(Inner)];
  if Full then Args := FormArgs(Stem, Form) else Args := Row.OwnArgs;
  if not Full and (Row.OwnWhat <> '') then Row.What := Row.OwnWhat;
  if IsAdmin and (Pos('visitstats', Row.Names) > 0) then Row.What := Row.What + '; coverage: what they miss';

  Say(Slot, CLR_MAIN, TrimRight(P + C + ' ' + Args) + ' | ' + Row.What);
  if Pos(RANGE_ARG, Args) > 0 then Say(Slot, CLR_DATA, RangeLegend);
  if Pos(KIND_ARG, Args) > 0 then
    Say(Slot, CLR_DATA, 'n = name, s = Steam id, h = computer (HWID), i = address (IP)');
  if Inner = 'listprofiles' then Say(Slot, CLR_DATA, 'sort = ' + LIST_SORT_WORDS)
  else if Pos('sort', Args) > 0 then Say(Slot, CLR_DATA, 'sort = ' + SORT_WORDS);
  if (Inner = 'multi') or (Inner = 'multiaccounts') then Say(Slot, CLR_DATA, ScoreLegend)
  else if (Inner = 'lastvisitors') and IsAdmin then Say(Slot, CLR_DATA, FLAGS_LEGEND)
  else if Pos(' ' + Inner + ' ', ' visits uniquevisits uvisits locations lastvisits ') > 0 then
    Say(Slot, CLR_DATA, VISITS_LEGEND);
  if Full and (Form = FORM_NONE) and (Pos(' ' + Stem + ' ', TARGET_STEMS) > 0) then
    Say(Slot, CLR_DATA, 'instead of the name: ' + P + C + 'p <row of your list>, ' + P + C + 'id <slot>, ' +
      P + C + 'i <ranking place>');
end;

{ on how many days of the last 7 (30) the player began a visit, by the visits kept; no dates and no
  names. The history may miss days when the account keeps as many visits as it may and its oldest is
  inside the period, or when the visits are kept fewer days than the period }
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
    SayUsage(Slot, 'af_days');
    Exit;
  end;
  Idx := OnlineProfileOf(Slot);
  if Idx < 0 then
  begin
    Say(Slot, CLR_WARN, NotReadyText(Slot));
    Exit;
  end;
  { whole days, today is the last of them }
  Since := Date - (Days - 1);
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

{ the own time recorded: playing and spectating, of the two together; no Steam, address or number }
procedure ViewAfBalance(Slot: Integer);
var
  Idx: Integer;
  Played, Spect, Total: Int64;
  Share: Integer;
begin
  Idx := OnlineProfileOf(Slot);
  if Idx < 0 then
  begin
    Say(Slot, CLR_WARN, NotReadyText(Slot));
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

{ The summaries read LOCK_PART accounts in one hold of the lock, so a join waits for one part at
  most. First to Last are the accounts of this part, Next is where the one after it begins; False when
  there are no more. The caller holds ProfilesCritSec. }
const
  LOCK_PART = 256;

function NextPart(var Next: Integer; out First, Last: Integer): Boolean;
begin
  First := Next;
  Last := Min(Next + LOCK_PART, ProfileCount) - 1;
  Next := Last + 1;
  Result := First <= Last;
end;

{ what the visits of the last 7 (30) days miss: no country (empty or ??) and no server mark; the two
  may overlap. Sums only }
procedure ViewVisitCoverage(Slot: Integer; const Params: string);
var
  i, k, Days, Total, NoCountry, NoServer, Next, First, Last: Integer;
  Since: Double;
  CC: string;
  More: Boolean;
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
  Next := 0;
  repeat
    LockProfiles;
    try
      More := NextPart(Next, First, Last);
      for i := First to Last do
        for k := 0 to High(Profiles[i].Visits) do
          if Profiles[i].Visits[k].Started >= Since then
          begin
            Inc(Total);
            CC := Trim(string(Profiles[i].Visits[k].CountryCode));
            if (CC = '') or (CC = '??') then Inc(NoCountry);
            if Profiles[i].Visits[k].Servers = 0 then Inc(NoServer);
          end;
    finally UnlockProfiles; end;
  until not More;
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

{ every limit of keeping: the value of this server and the one in effect (with one database for all,
  the most any of them keeps), and whether the cutting works; no hosts, paths or players }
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
    HOLD_BAD_SETTING: State := 'cutting waits: no valid value for ' + RetBadText(Settings);
    HOLD_SETUP: State := 'cutting waits: ' + Settings.Setup;
  else
    State := 'cutting waits';
  end;
  Say(Slot, CLR_DATA, Pad('State', 15, 0) + ': ' + State);
  Say(Slot, CLR_DATA, Pad('Visits/account', 15, 0) + ': ' + IntToStr(VisitLimit) + ' now');
  if SharedEngine then
    Say(Slot, CLR_DATA, 'In effect = the most any server of the database keeps.');
end;

{ what the limits of the visits in effect would take now, counted on the starts only: first the age
  (VisitKeepDays), then the count left (VisitKeepCount); nothing is changed. Sums only }
procedure ViewVisitPreview(Slot: Integer);
var
  i, k, Days, Keep, Accounts, ByAge, ByCount, Left, Next, First, Last: Integer;
  Limit: Double;
  Hit, More: Boolean;
begin
  Days := RetEffective(RET_VISIT_DAYS);
  Keep := RetEffective(RET_VISIT_COUNT);
  if (Keep <= 0) or (Keep > MAX_VISITS_HARD) then Keep := MAX_VISITS_HARD;
  Limit := Now - Days;
  Accounts := 0;
  ByAge := 0;
  ByCount := 0;
  Next := 0;
  repeat
    LockProfiles;
    try
      More := NextPart(Next, First, Last);
      for i := First to Last do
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
  until not More;
  Say(Slot, CLR_MAIN, Format('Preview | %d accounts | %d visits by age | %d more by the count | nothing changed',
    [Accounts, ByAge, ByCount]));
  Say(Slot, CLR_DATA, 'An estimate of now, by the limits in effect: ' + RetValueText(Days) + ' days, ' + IntToStr(Keep) +
    ' visits an account.');
  if RetentionHold <> HOLD_NONE then
    Say(Slot, CLR_WARN, 'The cutting waits now (' + CMD_PREFIX + 'storage retention): it takes this once it works.');
end;

{ why two accounts of this server look tied: the points of each signal and of the names, the
  thresholds of a report and the verdict of an admin; only for a pair the list of the links of this
  server has. A hint, no decision }
procedure ViewPair(Slot: Integer; const Params: string);
var
  W: TStringList;
  A, B, Bits, Score, Sig, Pts, n, q, V, k: Integer;
  Reasons, R1, Parts, NameA, NameB: string;
  Links: TStringList;
const
  SIGNALS: array[0..3] of Integer = (LINK_COMPUTER, LINK_STEAM, LINK_ADDRESS, LINK_NETWORK);

  { digits alone are the number of an account here; a nick of digits goes in double quotes }
  function Side(const Named: string): Integer;
  var
    Acc: Integer;
    Typed: Boolean;
  begin
    if IsAccountForm('#' + Named, Acc, Typed) then Result := ResolveProfileFor(Slot, FORM_MARK + '#' + Named)
    else Result := ResolveProfileFor(Slot, Named);
  end;

begin
  W := TStringList.Create;
  try
    SplitWords(Params, W);
    if W.Count <> 2 then
    begin
      Say(Slot, CLR_WARN, 'Usage: ' + CMD_PREFIX + 'af_pair <#a> <#b>');
      Exit;
    end;
    A := Side(W[0]);
    B := Side(W[1]);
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

{ how old the Steam data of the accounts with a Steam account is, by the rule of asking again
  (SteamRefreshDays, sooner while the bans are unsure): fresh, to be asked again at the next join,
  kept for another Steam account than the one used now, missing. Sums only }
procedure ViewSteamFreshness(Slot: Integer);
var
  i, Kept, Fresh, Stale, Other, Missing, Next, First, Last: Integer;
  Act, Id: string;
  Age: Double;
  More: Boolean;
begin
  Kept := 0;
  Fresh := 0;
  Stale := 0;
  Other := 0;
  Missing := 0;
  Next := 0;
  repeat
    LockProfiles;
    try
      More := NextPart(Next, First, Last);
      for i := First to Last do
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
  until not More;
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
  if (What = 'restore') or (Copy(What, 1, 8) = 'restore ') then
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
      { a restore is refused while a full write runs as well, not only for its name }
      Say(Slot, CLR_ERROR, 'That copy could not be put in place now: either the name is wrong (' +
          CMD_PREFIX + 'storage backups lists them)');
      Say(Slot, CLR_ERROR, 'or a full write is running - try again in a moment.');
    end;
    Exit;
  end;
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
  if What <> '' then Say(Slot, CLR_WARN, 'Not a /storage word: ' + What);
  SayHeader(Slot, 'Storage');
  SayLabelled(Slot, CLR_MAIN, 'File', STORAGE_LABEL, CurrentDbPath);
  SayLabelled(Slot, CLR_MAIN, 'Journal', STORAGE_LABEL, JournalStatusText);
  SayLabelled(Slot, CLR_MAIN, 'MySQL', STORAGE_LABEL, MysqlStatusText);
  if Settings.MysqlEngine = ENGINE_MYSQL then SayWebState(Slot);
  { BackupHours = 0 means no copies at all, not "every 0 h" }
  if Settings.BackupHours > 0 then
    SayLabelled(Slot, CLR_MAIN, 'Full write', STORAGE_LABEL, 'every ' + IntToStr(Settings.SaveMinutes) +
      ' minutes, copies every ' + IntToStr(Settings.BackupHours) + ' h (keeping ' + IntToStr(Settings.BackupKeep) + ')')
  else
    SayLabelled(Slot, CLR_MAIN, 'Full write', STORAGE_LABEL, 'every ' + IntToStr(Settings.SaveMinutes) +
      ' minutes, no copies (BackupHours = 0)');
  if LoadFailed then
    SayLabelled(Slot, CLR_ERROR, 'State', STORAGE_LABEL, 'the database could not be read (' + LoadNote +
      '): nobody gets an account and nothing is written until the next start')
  else if LoadError then
    SayLabelled(Slot, CLR_ERROR, 'State', STORAGE_LABEL, 'a copy was put back: nothing is written until the next start, ' +
      'which reads it')
  else
    SayLabelled(Slot, CLR_DATA, 'State', STORAGE_LABEL, 'fine');
  { the copy for a website belongs to Engine = mirror }
  if Settings.MysqlEngine = ENGINE_MIRROR then
    Say(Slot, CLR_DATA, 'More: ' + CMD_PREFIX + 'storage save, backups, restore <name>, retention, preview visits, mirror')
  else
    Say(Slot, CLR_DATA, 'More: ' + CMD_PREFIX + 'storage save, backups, restore <name>, retention, preview visits');
end;
