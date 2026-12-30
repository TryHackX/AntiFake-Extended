{ ---------------------------------------------------------------------------------------
  AntiFake Extended - every command, from the word the player typed to the answer.

  The script hands over the slot, the command and its arguments, and takes back finished lines: the
  words are parsed, the rights are checked, the flood limits are held and the answer is built here.
  --------------------------------------------------------------------------------------- }

const
  CMD_PREFIX = '/';
  { what a command comes to. Run_Command tells the script CMD_UNKNOWN, CMD_TASK or CMD_REFUSED:
    a command it takes runs on a worker, and its lines (CMD_ANSWERED there) reach the buffer
    the way the answer of a search does }
  CMD_UNKNOWN = 0;      { not one of ours }
  CMD_ANSWERED = 1;     { the lines are waiting in the buffer (DispatchCommand only) }
  CMD_TASK = 2;         { taken: the answer comes on a later tick }
  CMD_REFUSED = 3;      { not allowed, or too soon after the last one - the buffer says why }

var
  { flood limits, the same idea as the heavy lists of ZitroStats }
  LastCmdAt: array[0..MAX_SLOTS] of Double;
  LastHeavyAt: array[0..MAX_SLOTS] of Double;
  HeavySecond: Double = 0;
  HeavyInSecond: Integer = 0;

{ ---------------- the small things the views ask for ---------------- }

{ every word the library answers to; anything else is somebody else's command }
{ The names a player types. search, status, help and the pages are ZitroStats commands as well,
  so AntiFake answers them as af_search, af_status, af_help, af_next, af_prev and af_page, or the
  same without the underscore; everything inside the library keeps the short name (InternalName). }
function IsKnownCommand(const Cmd: string): Boolean;
const
  List = ' af_search afsearch searchall smartsearch advancedsearch privacy privacyall checkp checkd' +
         ' statusa af_status afstatus mystatus mynames listprofiles listprofilesonline listonline online' +
         ' showid showprofileid visits uniquevisits uvisits locations visitstats visitmetrics' +
         ' visitsof whofrom locate locateall showlocate geosearch steam mysteam steamstatus' +
         ' multi multiaccounts multiset setmulti storage afstorage antifake af_help afhelp' +
         ' af_next afnext af_prev afprev af_page afpage lastvisits lastvisitors' +
         ' af_days afdays af_balance afbalance af_pair afpair af_forget afforget ';
begin
  Result := Pos(' ' + Cmd + ' ', List) > 0;
end;

function InternalName(const Cmd: string): string;
begin
  if (Cmd = 'af_search') or (Cmd = 'afsearch') then Result := 'search'
  else if (Cmd = 'af_status') or (Cmd = 'afstatus') then Result := 'status'
  else if (Cmd = 'af_help') or (Cmd = 'afhelp') then Result := 'help'
  else if (Cmd = 'af_next') or (Cmd = 'afnext') then Result := 'next'
  else if (Cmd = 'af_prev') or (Cmd = 'afprev') then Result := 'prev'
  else if (Cmd = 'af_page') or (Cmd = 'afpage') then Result := 'page'
  else if Cmd = 'afdays' then Result := 'af_days'
  else if Cmd = 'afbalance' then Result := 'af_balance'
  else if Cmd = 'afpair' then Result := 'af_pair'
  else if Cmd = 'afforget' then Result := 'af_forget'
  else Result := Cmd;
end;

{ the name a player types for a name of the library }
function TypedName(const Cmd: string): string;
begin
  if (Cmd = 'search') or (Cmd = 'status') or (Cmd = 'help') or (Cmd = 'next') or (Cmd = 'prev') or
     (Cmd = 'page') then Result := 'af_' + Cmd
  else Result := Cmd;
end;

{ ---------------- what every command takes and answers ----------------

  One row per command, for /af_help <command> and for the usage lines. }

type
  TCommandHelp = record
    { the names of the library, all of one command }
    Names: string;
    { what is typed behind it by an admin and by a player who may ask about anybody; what by a player who may
      ask only about themselves }
    Args, OwnArgs: string;
    { what it answers: to the first two; to the last one where it differs }
    What, OwnWhat: string;
  end;

const
  RANGE_ARG = '[range]';
  WHO_ARG = '<name/#id>';
  KIND_ARG = '<n|s|h|i>';
  SORT_ARG = '[sort]';
  COMMAND_HELP: array[0..37] of TCommandHelp = (
    (Names: 'visits'; Args: '[name/#id] [range]'; OwnArgs: RANGE_ARG;
      What: 'the visits kept: when, how long, from where'; OwnWhat: 'your visits: when, how long, from where'),
    (Names: 'uniquevisits uvisits'; Args: '[name/#id] [range]'; OwnArgs: RANGE_ARG;
      What: 'the visits kept, one row per address'; OwnWhat: 'your visits, one row per address'),
    (Names: 'locations'; Args: '[name/#id] [range]'; OwnArgs: RANGE_ARG;
      What: 'the visits kept, one row per country'; OwnWhat: 'your visits, one row per country'),
    (Names: 'lastvisits'; Args: RANGE_ARG; OwnArgs: ''; What: 'the newest visits of everybody'; OwnWhat: ''),
    (Names: 'lastvisitors'; Args: RANGE_ARG; OwnArgs: ''; What: 'who came, one row per account, the last visit first';
      OwnWhat: ''),
    (Names: 'visitstats visitmetrics'; Args: RANGE_ARG; OwnArgs: RANGE_ARG;
      What: 'the visits of the server by country'; OwnWhat: ''),
    (Names: 'visitsof whofrom'; Args: '<country or ISO code> [range]'; OwnArgs: ''; What: 'who comes from there';
      OwnWhat: ''),
    (Names: 'af_days'; Args: '[7d|30d]'; OwnArgs: '[7d|30d]'; What: 'on how many days you began a visit'; OwnWhat: ''),
    (Names: 'af_balance'; Args: ''; OwnArgs: ''; What: 'your time: playing and spectating'; OwnWhat: ''),
    (Names: 'mystatus'; Args: ''; OwnArgs: ''; What: 'your account: first and last visit, time, places, Steam';
      OwnWhat: ''),
    (Names: 'statusa'; Args: WHO_ARG; OwnArgs: ''; What: 'an account: first and last visit, time, places, Steam';
      OwnWhat: ''),
    (Names: 'status'; Args: '[name/#id]'; OwnArgs: ''; What: 'an account: first and last visit, time, places, Steam';
      OwnWhat: 'your account: first and last visit, time, places, Steam'),
    (Names: 'mynames'; Args: SORT_ARG; OwnArgs: SORT_ARG; What: 'the names you used'; OwnWhat: ''),
    (Names: 'privacy'; Args: KIND_ARG + ' ' + WHO_ARG + ' ' + SORT_ARG; OwnArgs: '';
      What: 'what the account uses now'; OwnWhat: ''),
    (Names: 'privacyall'; Args: KIND_ARG + ' ' + WHO_ARG + ' ' + SORT_ARG; OwnArgs: '';
      What: 'everything the account ever used'; OwnWhat: ''),
    (Names: 'checkp'; Args: KIND_ARG + ' ' + WHO_ARG; OwnArgs: ''; What: 'the accounts that share this with it';
      OwnWhat: ''),
    (Names: 'checkd'; Args: KIND_ARG + ' <value>'; OwnArgs: ''; What: 'the accounts that have this value'; OwnWhat: ''),
    (Names: 'search'; Args: '<name>'; OwnArgs: ''; What: 'the accounts with this in their name now'; OwnWhat: ''),
    (Names: 'searchall'; Args: '<name>'; OwnArgs: ''; What: 'the accounts with this in any name they ever used';
      OwnWhat: ''),
    (Names: 'smartsearch advancedsearch'; Args: '[lev|jaro|token] [min %] [all|actual] <name>'; OwnArgs: '';
      What: 'names that are nearly this one'; OwnWhat: ''),
    (Names: 'listprofiles'; Args: '[sort] [asc|desc]'; OwnArgs: ''; What: 'every account'; OwnWhat: ''),
    (Names: 'online listprofilesonline listonline showid showprofileid'; Args: ''; OwnArgs: '';
      What: 'the players here with their slots and accounts'; OwnWhat: ''),
    (Names: 'locate'; Args: '[name/#id]'; OwnArgs: ''; What: 'where the players here are from';
      OwnWhat: 'where you are from'),
    (Names: 'locateall'; Args: ''; OwnArgs: ''; What: 'where every player here is from'; OwnWhat: ''),
    (Names: 'showlocate'; Args: KIND_ARG + ' ' + WHO_ARG; OwnArgs: '';
      What: 'the places of an account and of those that share this with it'; OwnWhat: ''),
    (Names: 'geosearch'; Args: '<city, region, country or its code>'; OwnArgs: ''; What: 'who played from there';
      OwnWhat: ''),
    (Names: 'steam'; Args: '[name/#id]'; OwnArgs: ''; What: 'what Steam says: name, country, age, bans';
      OwnWhat: 'what Steam says about you: name, country, age, bans'),
    (Names: 'mysteam'; Args: ''; OwnArgs: ''; What: 'what Steam says about you: name, country, age, bans'; OwnWhat: ''),
    (Names: 'multi multiaccounts'; Args: '[name/#id|sort|strong|top|topaddresses|stats]'; OwnArgs: '';
      What: 'accounts that look like one person'; OwnWhat: ''),
    (Names: 'multiset setmulti'; Args: '<id> <id> same|family|ignore|clear'; OwnArgs: ''; What: 'write down what a pair is';
      OwnWhat: ''),
    (Names: 'af_pair'; Args: '<#a> <#b>'; OwnArgs: ''; What: 'why two accounts look tied: the points of each sign';
      OwnWhat: ''),
    (Names: 'storage afstorage'; Args: '[save|backups|restore <name>|retention|preview visits|mirror]'; OwnArgs: '';
      What: 'the database and its copies'; OwnWhat: ''),
    (Names: 'af_forget'; Args: '<#id> [code]'; OwnArgs: '';
      What: 'remove an account for good; alone it shows the account and the code'; OwnWhat: ''),
    (Names: 'steamstatus'; Args: '[freshness]'; OwnArgs: '';
      What: 'how the asking of Steam goes; freshness: how old the data is'; OwnWhat: ''),
    (Names: 'help antifake'; Args: '[command]'; OwnArgs: '[command]'; What: 'the commands, or one of them explained';
      OwnWhat: ''),
    (Names: 'next'; Args: ''; OwnArgs: ''; What: 'the next page of your last list'; OwnWhat: ''),
    (Names: 'prev'; Args: ''; OwnArgs: ''; What: 'the page before in your last list'; OwnWhat: ''),
    (Names: 'page'; Args: '<page>'; OwnArgs: '<page>'; What: 'that page of your last list'; OwnWhat: ''));

function HelpRow(const Cmd: string): Integer;
begin
  for Result := 0 to High(COMMAND_HELP) do
    if Pos(' ' + Cmd + ' ', ' ' + COMMAND_HELP[Result].Names + ' ') > 0 then Exit;
  Result := -1;
end;

{ "#12" and "12" both mean account number 12 }
function AccountNumberOf(const S: string): Integer;
var
  T: string;
begin
  T := Trim(S);
  if Copy(T, 1, 1) = '#' then Delete(T, 1, 1);
  Result := StrToIntDef(T, -1);
end;

{ These run on the command workers, never on the game thread, so they wait for the lock: giving up
  after a moment would answer "" or "no account" while a full write holds it. }
function GetProfileActiveNameSafe(Index: Integer): string;
begin
  LockProfiles;
  try
    Result := GetProfileActiveName(Index);
  finally UnlockProfiles; end;
end;

function GetProfileActiveSteamSafe(Index: Integer): string;
begin
  LockProfiles;
  try
    Result := GetProfileActiveSteam(Index);
  finally UnlockProfiles; end;
end;

function GetProfileActiveHWIDSafe(Index: Integer): string;
begin
  LockProfiles;
  try
    Result := GetProfileActiveHWID(Index);
  finally UnlockProfiles; end;
end;

function GetProfileActiveIPSafe(Index: Integer): string;
begin
  LockProfiles;
  try
    Result := GetProfileActiveIP(Index);
  finally UnlockProfiles; end;
end;

{ the status lines, as plain strings for the views }
function JournalStatusText: string;
begin
  Result := string(Get_Journal_Status());
end;

function MysqlStatusText: string;
begin
  Result := string(Get_Mysql_Status());
end;

function SteamStatusText: string;
begin
  Result := string(Get_Steam_Status());
end;

function MultiStatsText: string;
begin
  { the export gives up after a moment and says zeros; with the lock held already it does not }
  LockProfiles;
  try
    Result := string(Get_Multi_Stats());
  finally UnlockProfiles; end;
end;

function RestoreBackupFile(const Name: string): Boolean;
begin
  Result := Restore_Backup(PChar(Name));
end;

{ A copy of the result a slot holds, taken under the slot's lock. Several workers draw at the
  same time, and a player who leaves (or a new search) replaces the result while one draws. }
function ResultSnapshot(Slot: Integer): TSearchResult;
begin
  if (Slot < 1) or (Slot > MAX_SLOTS) then
  begin
    Result := EmptyResult;
    Exit;
  end;
  EnterCriticalSection(Contexts[Slot].Lock);
  try
    Result := Contexts[Slot].Result;
  finally LeaveCriticalSection(Contexts[Slot].Lock); end;
end;

{ How long drawing a table may wait for a lock. The tables are drawn on the workers, which wait: a
  full write or an exchange holds a lock for moments, and giving up after a few ms would print
  "locating...", "-" or nothing in rows that have an answer. The game thread draws a table itself
  only when no worker could be started, and never waits. }
function DrawWait(Millis: Integer): Integer;
begin
  if GetCurrentThreadId = GameThread then Result := 5 else Result := Millis;
end;

{ where an address is, read from the cache only - drawing never starts a lookup }
function GeoTextOf(const IP: string): string;
var
  Idx: Integer;
begin
  Result := '';
  if IP = '' then Exit;
  if IsLocalAddress(IP) then
  begin
    Result := 'local network';
    Exit;
  end;
  if not GrabLock(GeoCritSec, DrawWait(1000)) then
  begin
    Result := '?';
    Exit;
  end;
  try
    Idx := FindGeoIndex(IP);
    if Idx >= 0 then
    begin
      Result := string(GeoCache[Idx].Country);
      if string(GeoCache[Idx].City) <> '' then
        Result := Result + ', ' + string(GeoCache[Idx].City);
      if string(GeoCache[Idx].ISP) <> '' then
        Result := Result + ' (' + string(GeoCache[Idx].ISP) + ')';
    end
    else if GeoPending.IndexOf(IP) >= 0 then Result := 'locating...'
    else Result := 'unknown';
  finally LeaveCriticalSection(GeoCritSec); end;
end;

{ everything known about where an address is, for an admin: the country and its code, the
  region, the city and the postcode, the provider, the host name and what kind of line it is }
function GeoFullTextOf(const IP: string): string;
var
  Idx: Integer;
  Region, City: string;
begin
  Result := '';
  if IP = '' then Exit;
  if IsLocalAddress(IP) then
  begin
    Result := 'local network';
    Exit;
  end;
  if not GrabLock(GeoCritSec, DrawWait(1000)) then
  begin
    Result := '?';
    Exit;
  end;
  try
    Idx := FindGeoIndex(IP);
    if Idx < 0 then
    begin
      if GeoPending.IndexOf(IP) >= 0 then Result := 'locating...' else Result := 'unknown';
      Exit;
    end;
    Result := string(GeoCache[Idx].Country);
    if string(GeoCache[Idx].CountryCode) <> '' then
      Result := Result + ' (' + string(GeoCache[Idx].CountryCode) + ')';
    Region := string(GeoCache[Idx].Region);
    City := string(GeoCache[Idx].City);
    if (Region <> '') and not SameText(Region, City) then Result := Result + ', ' + Region;
    if City <> '' then Result := Result + ', ' + City;
    if string(GeoCache[Idx].Zip) <> '' then Result := Result + ' ' + string(GeoCache[Idx].Zip);
    { the kind of line before the provider and the host name: a long host name cut at the width
      of the view took "proxy/VPN" with it }
    if GeoCache[Idx].IsProxy = 1 then Result := Result + ' | proxy/VPN';
    if GeoCache[Idx].IsHosting = 1 then Result := Result + ' | server room';
    if GeoCache[Idx].IsMobile = 1 then Result := Result + ' | mobile';
    if string(GeoCache[Idx].ISP) <> '' then Result := Result + ' | ' + string(GeoCache[Idx].ISP);
    if string(GeoCache[Idx].ReverseDNS) <> '' then Result := Result + ' | ' + string(GeoCache[Idx].ReverseDNS);
  finally LeaveCriticalSection(GeoCritSec); end;
end;

{ where an address is, as much as this viewer is shown: all of it for an admin }
function WhereFor(Slot: Integer; const IP: string): string;
begin
  if (Slot >= 0) and (Slot <= MAX_SLOTS) and ViewerAdmin[Slot] then Result := GeoFullTextOf(IP)
  else Result := GeoTextOf(IP);
end;

{ an address as a viewer may see it: whole for an admin and for the viewer's own account,
  otherwise only its first two numbers }
function AddressFor(Slot, Owner: Integer; const IP: string): string;
begin
  Result := IP;
  if (Slot < 0) or (Slot > MAX_SLOTS) then Exit;
  if ViewerAdmin[Slot] then Exit;
  if (Owner >= 0) and (Owner = OnlineProfileOf(Slot)) then Exit;
  Result := MaskedAddress(IP);
end;

{ A Steam account or a computer as a viewer may see it: whole for an admin and for the viewer's
  own account, otherwise only its first letters - like an address, only the admins see those of
  somebody else. An address goes through AddressFor, anything else (a name) is shown. }
function SecretFor(Slot, Owner, Kind: Integer; const Value: string): string;
begin
  if Kind = KIND_IP then
  begin
    Result := AddressFor(Slot, Owner, Value);
    Exit;
  end;
  Result := Value;
  if (Kind <> KIND_STEAM) and (Kind <> KIND_HWID) then Exit;
  if (Slot < 0) or (Slot > MAX_SLOTS) then Exit;
  if ViewerAdmin[Slot] then Exit;
  if (Owner >= 0) and (Owner = OnlineProfileOf(Slot)) then Exit;
  Result := Copy(Value, 1, 3) + '***';
end;

function VerdictSeen(A, B: Integer): Integer;
begin
  Result := VERDICT_NONE;
  if not GrabProfiles(DrawWait(2000)) then Exit;
  try
    Result := VerdictOf(A, B);
  finally UnlockProfiles; end;
end;

{ Engine = mysql: the number of an account in the shared database, as afforget takes it (its row
  minus 1) - " (database #N)" when this server knows the account under another number (an account
  new since the start), " (not in the database yet)" before an exchange sent it; nothing in another
  engine or when the numbers are the same }
function DatabaseNumberText(Index: Integer): string;
var
  G: Integer;
begin
  Result := '';
  if not SharedEngine then Exit;
  if not GrabProfiles(DrawWait(2000)) then Exit;
  try
    G := SharedGlobalOf(Index);
  finally UnlockProfiles; end;
  if G <= 0 then Result := ' (not in the database yet)'
  else if G - 1 <> Index then Result := ' (database #' + IntToStr(G - 1) + ')';
end;

{ "Cabal (PL), account from 2015-06-11, no bans" - or nothing when Steam was never asked }
function SteamLineOf(Index: Integer): string;
var
  Bans: string;
begin
  Result := '';
  if not GrabProfiles(DrawWait(2000)) then Exit;
  try
    if (Index < 0) or (Index >= ProfileCount) then Exit;
    if Profiles[Index].Steam.Fetched <= 0 then Exit;
    Result := KeptToConsole(string(Profiles[Index].Steam.Persona));
    if string(Profiles[Index].Steam.Country) <> '' then
      Result := Result + ' (' + string(Profiles[Index].Steam.Country) + ')';
    if Profiles[Index].Steam.Created > 1 then
      Result := Result + ', account from ' + DateText(Profiles[Index].Steam.Created);
    if Profiles[Index].Steam.Visible = 0 then Result := Result + ', profile hidden';
    Bans := '';
    if Profiles[Index].Steam.VacBans > 0 then
      Bans := 'VAC ' + IntToStr(Profiles[Index].Steam.VacBans);
    if Profiles[Index].Steam.GameBans > 0 then
    begin
      if Bans <> '' then Bans := Bans + ', ';
      Bans := Bans + 'game ' + IntToStr(Profiles[Index].Steam.GameBans);
    end;
    if Profiles[Index].Steam.CommunityBan = 1 then
    begin
      if Bans <> '' then Bans := Bans + ', ';
      Bans := Bans + 'community';
    end;
    { "no bans" only when Steam said so }
    if (Bans = '') and ((Profiles[Index].Steam.Filler and STEAM_BANS_UNSURE) <> 0) then
      Result := Result + ', bans not known yet'
    else if Bans = '' then Result := Result + ', no bans'
    else Result := Result + ', BANS: ' + Bans;
  finally UnlockProfiles; end;
end;

{ "3 other accounts, closest #17 Kowal (92, computer+address)" - the closest one no admin has
  judged yet, else the closest of all with what the admin said - or nothing. Worth: a pair the
  admins hear about at a join. }
function MultiSummaryOf(Index: Integer; out Worth: Boolean): string;
var
  Links: TStringList;
  i, Other, Bits, Score, Sig, Rank, Best, BestRank, BestIdx, BestBits: Integer;
  Reasons: string;
begin
  Result := '';
  Worth := False;
  Links := TStringList.Create;
  try
    if not GrabProfiles(DrawWait(2000)) then Exit;
    try
      CollectLinks(Index, Links);
      Best := -1;
      BestRank := -1;
      BestIdx := -1;
      BestBits := 0;
      for i := 0 to Links.Count - 1 do
      begin
        Other := StrToIntDef(Links[i], -1);
        Bits := Integer(PtrInt(Links.Objects[i]));
        Score := LinkScore(Index, Other, Bits, Reasons, Sig);
        Rank := PairRank(VerdictOf(Index, Other), Score, Sig);
        if (Rank > BestRank) or ((Rank = BestRank) and (Score > Best)) then
        begin
          Best := Score;
          BestRank := Rank;
          BestIdx := Other;
          BestBits := Bits;
        end;
      end;
      if BestIdx < 0 then Exit;
      Result := IntToStr(Links.Count) + ' other account';
      if Links.Count > 1 then Result := Result + 's';
      Result := Result + ', closest #' + IntToStr(BestIdx) + ' ' +
                GetProfileActiveName(BestIdx) + ' (' + IntToStr(Best) + ', ' +
                LinkText(BestBits) + ')';
      if BestRank = 0 then Result := Result + ': ' + VerdictText(VerdictOf(Index, BestIdx));
      Worth := BestRank = 2;
    finally UnlockProfiles; end;
  finally Links.Free; end;
end;

{ ---------------- who may ask what ---------------- }

function ScopeOfCommand(const Cmd: string): Integer;
begin
  if (Cmd = 'visits') or (Cmd = 'uniquevisits') or (Cmd = 'uvisits') or (Cmd = 'locations') or
     (Cmd = 'lastvisits') then
    Result := Settings.CmdVisits
  { the players get it without addresses and places (the simple list of RenderPage) }
  else if Cmd = 'lastvisitors' then Result := Settings.CmdLastVisitors
  else if (Cmd = 'visitstats') or (Cmd = 'visitmetrics') then Result := Settings.CmdVisitStats
  { about the player's own account only (af_pair is for admins: 0) }
  else if Cmd = 'af_days' then Result := Settings.CmdVisits
  else if Cmd = 'af_balance' then Result := Settings.CmdStatus
  else if (Cmd = 'visitsof') or (Cmd = 'whofrom') then Result := Settings.CmdVisitsOf
  else if (Cmd = 'mystatus') or (Cmd = 'statusa') or (Cmd = 'status') then Result := Settings.CmdStatus
  else if (Cmd = 'mynames') or (Cmd = 'privacy') or (Cmd = 'privacyall') then Result := Settings.CmdNames
  else if (Cmd = 'steam') or (Cmd = 'mysteam') then Result := Settings.CmdStopSteam
  else if (Cmd = 'locate') or (Cmd = 'locateall') then Result := Settings.CmdLocate
  else if (Cmd = 'listprofiles') or (Cmd = 'listprofilesonline') or (Cmd = 'listonline') or
          (Cmd = 'online') or (Cmd = 'showid') or (Cmd = 'showprofileid') then
    Result := Settings.CmdProfiles
  else if (Cmd = 'search') or (Cmd = 'searchall') or (Cmd = 'smartsearch') or
          (Cmd = 'advancedsearch') or (Cmd = 'checkd') or (Cmd = 'checkp') or
          (Cmd = 'geosearch') or (Cmd = 'showlocate') then Result := Settings.CmdSearch
  else if (Cmd = 'multi') or (Cmd = 'multiaccounts') then Result := Settings.CmdMulti
  else if (Cmd = 'antifake') or (Cmd = 'help') or (Cmd = 'next') or (Cmd = 'prev') or
          (Cmd = 'page') then Result := Settings.CmdHelp
  else Result := 0;
end;

{ these name somebody else by their nature, so a player needs the whole reach for them }
function NeedsFullScope(const Cmd: string): Boolean;
const
  List = ' statusa privacy privacyall locateall listprofiles listprofilesonline' +
         ' listonline online showid showprofileid search searchall smartsearch advancedsearch' +
         ' checkd checkp geosearch showlocate multi multiaccounts visitsof whofrom' +
         ' lastvisits lastvisitors ';
begin
  Result := Pos(' ' + Cmd + ' ', List) > 0;
end;

function RightsHave(const Rights, Typed: string): Boolean; forward;

{ may the one on this slot use the command: an answer sends nobody to one that would be refused }
function MayUse(Slot: Integer; const Cmd: string): Boolean;
begin
  Result := (ViewerAdmin[Slot] and ((ViewerRights[Slot] = '') or RightsHave(ViewerRights[Slot], Cmd))) or
    (ScopeOfCommand(Cmd) > Ord(NeedsFullScope(Cmd)));
end;

{ how a command is typed }
procedure SayUsage(Slot: Integer; const Cmd: string);
begin
  Say(Slot, CLR_WARN, 'Usage: ' + PrefixFor(Slot) + TypedName(Cmd) + ' ' + COMMAND_HELP[HelpRow(Cmd)].Args);
end;

{ the words of /visits that name a time or a filter, not a player }
function IsVisitKeyword(const S: string): Boolean;
begin
  Result := IsTimeWord(S) or (S = 'masked') or (S = 'clean') or (S = 'bycountry') or
            (S = 'byip') or (S = 'byname') or (Pos('sort:', S) = 1);
end;

{ one command per player per CommandCooldownSeconds, one list per HeavyCooldownSeconds and
  at most MaxListsPerSecond lists a second on the whole server. Admins are not held back. }
function CommandAllowed(Slot: Integer; Heavy, IsAdmin: Boolean; var Why: string): Boolean;
var
  NowT, Second: Double;
  Wait: Integer;
begin
  Result := True;
  Why := '';
  if IsAdmin or (Slot = CONSOLE_SLOT) then Exit;
  if (Slot < 0) or (Slot > MAX_SLOTS) then Exit;
  NowT := Now;
  { the clock went back (the end of summer time): what was noted in the "future" waits no more }
  if LastCmdAt[Slot] > NowT then LastCmdAt[Slot] := 0;
  if LastHeavyAt[Slot] > NowT then LastHeavyAt[Slot] := 0;
  { the website holds its own pause between two commands, and turns the pages without one }
  if (Settings.CommandCooldownSeconds > 0) and (Slot < WEB_SLOT) then
    if NowT - LastCmdAt[Slot] < Settings.CommandCooldownSeconds / 86400.0 then
    begin
      Wait := Round((Settings.CommandCooldownSeconds / 86400.0 - (NowT - LastCmdAt[Slot])) * 86400) + 1;
      Why := 'Wait ' + IntToStr(Wait) + ' s before the next command.';
      Result := False;
      Exit;
    end;
  if Heavy then
  begin
    if Settings.HeavyCooldownSeconds > 0 then
      if NowT - LastHeavyAt[Slot] < Settings.HeavyCooldownSeconds / 86400.0 then
      begin
        Wait := Round((Settings.HeavyCooldownSeconds / 86400.0 - (NowT - LastHeavyAt[Slot])) * 86400) + 1;
        Why := 'Wait ' + IntToStr(Wait) + ' s before the next list.';
        Result := False;
        Exit;
      end;
    Second := Int(NowT * 86400);
    if Second <> HeavySecond then
    begin
      HeavySecond := Second;
      HeavyInSecond := 0;
    end;
    if HeavyInSecond >= Settings.MaxListsPerSecond then
    begin
      Why := 'The server is busy with other lists, try again in a moment.';
      Result := False;
      Exit;
    end;
    Inc(HeavyInSecond);
    LastHeavyAt[Slot] := NowT;
  end;
  LastCmdAt[Slot] := NowT;
end;

{ ---------------- reading the arguments ---------------- }

function ParseKindLetter(const S: string): Integer;
var
  T: string;
begin
  T := LowerCase(Trim(S));
  if (T = 'n') or (T = 'name') then Result := KIND_NAME
  else if (T = 's') or (T = 'steam') then Result := KIND_STEAM
  else if (T = 'h') or (T = 'hwid') or (T = 'pc') then Result := KIND_HWID
  else if (T = 'i') or (T = 'ip') or (T = 'address') then Result := KIND_IP
  else Result := -1;
end;

{ whether a search by place asks for something only an admin is shown: the name of a host often
  holds the address, and the postcode is in no answer of a player. The words as TASK_GEOSEARCH
  takes them. }
function AsksHiddenPlace(const Phrase: string): Boolean;
var
  W: TStringList;
  k: Integer;
  Key: string;
begin
  Result := False;
  W := TStringList.Create;
  try
    W.Delimiter := ' ';
    W.StrictDelimiter := False;
    W.DelimitedText := Phrase;
    for k := 0 to W.Count - 1 do
    begin
      Key := Trim(LowerCase(Copy(W[k], 1, Pos(':', W[k]) - 1)));
      if (Key = 'dns') or (Key = 'host') or (Key = 'reverse') or (Key = 'zip') then Exit(True);
    end;
  finally W.Free; end;
end;

const
  SORT_WORDS = 'id, count, time, latest, first';

{ one of SORT_WORDS, with a + or - that turns it round; -1 for anything else }
function ParseSortWord(const S: string): Integer;
var
  T: string;
begin
  T := LowerCase(Trim(S));
  if T = 'id' then Result := SORT_ID_UP
  else if T = 'id-' then Result := SORT_ID_DOWN
  else if T = 'count' then Result := SORT_COUNT_DOWN
  else if T = 'count+' then Result := SORT_COUNT_UP
  else if T = 'time' then Result := SORT_TIME_DOWN
  else if T = 'time+' then Result := SORT_TIME_UP
  else if T = 'latest' then Result := SORT_LATEST_DOWN
  else if T = 'latest+' then Result := SORT_LATEST_UP
  else if T = 'first' then Result := SORT_FIRST_UP
  else if T = 'first-' then Result := SORT_FIRST_DOWN
  else Result := -1;
end;

{ the words of a command, split on spaces. A text in double quotes is one word, spaces and all,
  and keeps its quotes, so whoever reads the words knows it is a name: "Big Time", "#1" and
  "all" are names, never a range, a sort or an account number. }
procedure SplitWords(const S: string; List: TStringList);
var
  i: Integer;
  Cur: string;
  Quoted: Boolean;
begin
  List.Clear;
  Cur := '';
  Quoted := False;
  for i := 1 to Length(S) do
    if Quoted then
    begin
      Cur := Cur + S[i];
      if S[i] = '"' then Quoted := False;
    end
    else if S[i] = ' ' then
    begin
      if Cur <> '' then List.Add(Cur);
      Cur := '';
    end
    else
    begin
      if (S[i] = '"') and (Cur = '') then Quoted := True;
      Cur := Cur + S[i];
    end;
  if Cur <> '' then List.Add(Cur);
end;

{ the text without its double quotes: what stands between the first two of them (a closing one
  that is missing is forgiven); a text without them is only trimmed }
function UnquotedText(const S: string): string;
var
  q: Integer;
begin
  Result := Trim(S);
  if (Result = '') or (Result[1] <> '"') then Exit;
  Delete(Result, 1, 1);
  q := Pos('"', Result);
  if q > 0 then Result := Copy(Result, 1, q - 1);
end;

{ Does the text name a player: any word of it that is not a range or a filter of the visits. Every
  word counts: "!visits 7d Kowal" must not show a player whose reach is "self" the visits of
  Kowal. }
function NamesTarget(const Params: string): Boolean;
var
  W: TStringList;
  k: Integer;
begin
  Result := False;
  W := TStringList.Create;
  try
    SplitWords(Trim(Params), W);
    for k := 0 to W.Count - 1 do
      if not IsVisitKeyword(LowerCase(W[k])) then
      begin
        Result := True;
        Exit;
      end;
  finally W.Free; end;
end;

{ ---------------- /listprofiles [sort] [asc|desc] ---------------- }

const
  LIST_BY_ID = 0;
  LIST_BY_NAME = 1;
  LIST_BY_TIME = 2;
  LIST_BY_LOGINS = 3;
  LIST_BY_LAST = 4;
  LIST_BY_FIRST = 5;
  LIST_BY_NAMES = 6;
  LIST_BY_IPS = 7;
  LIST_BY_PCS = 8;
  LIST_BY_STEAM = 9;
  LIST_SORT_WORDS = 'id, name, time, logins, last, first, names, ips, pcs, steam';

{ one word of /listprofiles: what it sorts by (LIST_BY_*), -1 for none. The older words stay (count
  = the logins, latest = the last visit), and so does their sign: a + behind a word sorts up and a -
  down (Dir 1 and 2; 0 = not said). }
function ParseListKey(const S: string; out Dir: Integer): Integer;
var
  T: string;
begin
  T := LowerCase(Trim(S));
  Dir := 0;
  if (T <> '') and (T[Length(T)] = '+') then
  begin
    Dir := 1;
    Delete(T, Length(T), 1);
  end
  else if (T <> '') and (T[Length(T)] = '-') then
  begin
    Dir := 2;
    Delete(T, Length(T), 1);
  end;
  if (T = 'id') or (T = 'number') or (T = 'num') or (T = 'nr') then Result := LIST_BY_ID
  else if (T = 'name') or (T = 'nick') or (T = 'nickname') then Result := LIST_BY_NAME
  else if (T = 'time') or (T = 'played') or (T = 'playtime') or (T = 'playedtime') then Result := LIST_BY_TIME
  else if (T = 'logins') or (T = 'login') or (T = 'joins') or (T = 'join') or (T = 'count') then
    Result := LIST_BY_LOGINS
  else if (T = 'last') or (T = 'seen') or (T = 'lastseen') or (T = 'latest') then Result := LIST_BY_LAST
  else if (T = 'first') or (T = 'registered') or (T = 'new') or (T = 'firstseen') then Result := LIST_BY_FIRST
  else if T = 'names' then Result := LIST_BY_NAMES
  else if (T = 'ips') or (T = 'addresses') or (T = 'ip') or (T = 'address') then Result := LIST_BY_IPS
  else if (T = 'computers') or (T = 'hwids') or (T = 'pcs') or (T = 'computer') or (T = 'hwid') or
          (T = 'pc') then Result := LIST_BY_PCS
  else if (T = 'steam') or (T = 'steams') or (T = 'steamids') then Result := LIST_BY_STEAM
  else Result := -1;
end;

{ The words of /listprofiles (and !listprofiles): what the list is sorted by and which way. Nothing
  is by number, lowest first; a sort without a direction goes down - the biggest, the newest, the
  end of the alphabet first; asc or desc alone keep the number. A word it does not know, or two
  sorts, is False and Why says so. }
function ParseListSort(const Params: string; out Key: Integer; out Desc: Boolean;
  out Why: string): Boolean;
var
  W: TStringList;
  k, Found, Dir, D1: Integer;
  T: string;
begin
  Result := False;
  Key := LIST_BY_ID;
  Desc := False;
  Why := '';
  Found := -1;
  Dir := 0;
  D1 := 0;
  W := TStringList.Create;
  try
    SplitWords(Trim(Params), W);
    for k := 0 to W.Count - 1 do
    begin
      T := LowerCase(W[k]);
      if (T = 'asc') or (T = 'ascending') then Dir := 1
      else if (T = 'desc') or (T = 'descending') then Dir := 2
      else if ParseListKey(T, D1) < 0 then
      begin
        Why := 'Not a sort: ' + W[k] + '.';
        Exit;
      end
      else if Found >= 0 then
      begin
        Why := 'One sort at a time, not ' + Trim(Params) + '.';
        Exit;
      end
      else
      begin
        Found := ParseListKey(T, D1);
        if D1 > 0 then Dir := D1;
      end;
    end;
  finally W.Free; end;
  if Found >= 0 then Key := Found;
  if Dir = 0 then Desc := Found >= 0 else Desc := Dir = 2;
  Result := True;
end;

{ "by time played, highest first" }
function ListOrderText(Key: Integer; Desc: Boolean): string;
begin
  case Key of
    LIST_BY_NAME: Result := 'by name';
    LIST_BY_TIME: Result := 'by time played';
    LIST_BY_LOGINS: Result := 'by logins';
    LIST_BY_LAST: Result := 'by last seen';
    LIST_BY_FIRST: Result := 'by first seen';
    LIST_BY_NAMES: Result := 'by the number of names';
    LIST_BY_IPS: Result := 'by the number of addresses';
    LIST_BY_PCS: Result := 'by the number of computers';
    LIST_BY_STEAM: Result := 'by the number of Steam ids';
  else Result := 'by account number';
  end;
  if Key = LIST_BY_NAME then
  begin
    if Desc then Result := Result + ', Z to A' else Result := Result + ', A to Z';
  end
  else if (Key = LIST_BY_LAST) or (Key = LIST_BY_FIRST) then
  begin
    if Desc then Result := Result + ', newest first' else Result := Result + ', oldest first';
  end
  else if Desc then Result := Result + ', highest first'
  else Result := Result + ', lowest first';
end;

{ The account a name means: the closest name (NameRank); between two of the same kind a player on
  the server first, then the shorter name, then the one that played last. On a worker: it waits for
  the lock, and takes it for a few thousand accounts at a time: the whole list under one hold would
  keep every join waiting. }
function FindProfileByNameExact(const Name: string): Integer;
const
  PER_HOLD = 4096;
var
  i, n, s, R, BestR, OnCount: Integer;
  BestTime: Double;
  Low: string;
  Online: array[0..MAX_SLOTS] of Integer;
  IsOn, BestOn, Better, More: Boolean;
begin
  Result := -1;
  Low := LowerCase(Trim(Name));
  if Low = '' then Exit;
  OnCount := 0;
  EnterCriticalSection(OnlineCS);
  try
    for s := 1 to MAX_SLOTS do
      if OnlineHere[s] and (OnlineProfile[s] >= 0) then
      begin
        Online[OnCount] := OnlineProfile[s];
        Inc(OnCount);
      end;
  finally LeaveCriticalSection(OnlineCS); end;
  BestR := MaxInt;
  BestTime := -1;
  BestOn := False;
  i := 0;
  repeat
    LockProfiles;
    try
      n := 0;
      while (i < ProfileCount) and (n < PER_HOLD) do
      begin
        Inc(n);
        R := NameRank(GetProfileActiveName(i), Low);
        if R >= 0 then
        begin
          IsOn := False;
          for s := 0 to OnCount - 1 do
            if Online[s] = i then
            begin
              IsOn := True;
              Break;
            end;
          if Result < 0 then Better := True
          else if R div 1000 <> BestR div 1000 then Better := R div 1000 < BestR div 1000
          else if IsOn <> BestOn then Better := IsOn
          else if R mod 1000 <> BestR mod 1000 then Better := R mod 1000 < BestR mod 1000
          else Better := Profiles[i].Profile.LastPlayedTime > BestTime;
          if Better then
          begin
            Result := i;
            BestR := R;
            BestOn := IsOn;
            BestTime := Profiles[i].Profile.LastPlayedTime;
          end;
        end;
        Inc(i);
      end;
      More := i < ProfileCount;
    finally UnlockProfiles; end;
  until not More;
end;

const
  { What the forms put where the player's words were (ExpandTargetForm): the account of a slot (#),
    a row of the last list (@) or a position of the ZitroStats ranking (^). The sign in front of
    them cannot be typed, so a name that looks like one of them ("#1", "@2", "^3") is never taken
    for one. }
  FORM_MARK = #1;

{ what the asker typed, for a message: the sign of the forms left out }
function ShownText(const S: string): string;
var
  k: Integer;
begin
  Result := S;
  for k := Length(Result) downto 1 do
    if Result[k] = FORM_MARK then Delete(Result, k, 1);
end;

{ "#12" as it was typed, or as a form put it in (FORM_MARK): True, with the number in Acc and Typed
  saying which of the two. A # with anything but digits behind it is a name ("#Kowal"). }
function IsAccountForm(const S: string; out Acc: Integer; out Typed: Boolean): Boolean;
var
  T: string;
  k: Integer;
begin
  Result := False;
  Acc := -1;
  Typed := True;
  T := Trim(S);
  if Copy(T, 1, 2) = FORM_MARK + '#' then
  begin
    Typed := False;
    Delete(T, 1, 1);
  end;
  if (Length(T) < 2) or (T[1] <> '#') then Exit;
  for k := 2 to Length(T) do
    if not (T[k] in ['0'..'9']) then Exit;
  { more digits than any account number has: no account }
  if Length(T) > 10 then Acc := MaxInt
  else Acc := StrToIntDef(Copy(T, 2, Length(T)), MaxInt);
  Result := True;
end;

{ the account whose name is exactly this (the one FindProfileByNameExact takes among several),
  -1 for none }
function AccountNamed(const Name: string): Integer;
begin
  Result := FindProfileByNameExact(Name);
  if Result >= 0 then
    if not SameText(GetProfileActiveNameSafe(Result), Trim(Name)) then Result := -1;
end;

{ The account a text names, for the one on Slot who asked (-1: nobody hears anything). "#12" is
  account 12; a name in double quotes is always a name; anything else is the closest name
  (FindProfileByNameExact). When an account is named "#12" as well, account 12 is still taken, and
  the one who asked hears which one it was and how to get the other; when there is no account 12,
  the account of that name is taken. A form (a slot, a row, a position) says exactly which account
  it means. -1 when nothing matches. On a worker. }
function ResolveProfileFor(Slot: Integer; const S: string): Integer;
var
  T, Name: string;
  Acc, Other: Integer;
  Typed, Valid: Boolean;
begin
  Result := -1;
  T := Trim(S);
  if T = '' then Exit;
  if not IsAccountForm(T, Acc, Typed) then
  begin
    Result := FindProfileByNameExact(UnquotedText(T));
    Exit;
  end;
  { a worker: it waits for the lock rather than hand back a number nobody checked }
  LockProfiles;
  try
    Valid := (Acc >= 0) and (Acc < ProfileCount);
  finally UnlockProfiles; end;
  if Valid then Result := Acc;
  if not Typed then Exit;
  Other := AccountNamed(T);
  if (Other < 0) or (Other = Result) then Exit;
  if Valid then
  begin
    Name := GetProfileActiveNameSafe(Acc);
    if Name <> '' then Name := ' (' + Name + ')';
    Say(Slot, CLR_WARN, T + ' is account #' + IntToStr(Acc) + Name + '.');
    Say(Slot, CLR_WARN, 'The player named ' + T + ' is account #' + IntToStr(Other) + ': write "' + T +
        '" to mean them.');
  end
  else
  begin
    Result := Other;
    Say(Slot, CLR_WARN, 'There is no account ' + T + ': the player named ' + T + ' (account #' +
        IntToStr(Other) + ') was taken.');
  end;
end;

{ Nobody by what was typed. A name is looked for among the names in use now only; the older ones have
  a command of their own, told to whoever may use it (no nick is longer than 24 letters). }
procedure SayNoAccount(Slot: Integer; const Asked: string);
var
  Name: string;
  Acc: Integer;
  Typed: Boolean;
begin
  Name := ShownText(Trim(Asked));
  Say(Slot, CLR_WARN, 'No account found for: ' + Name);
  if IsAccountForm(Trim(Asked), Acc, Typed) or (Length(UnquotedText(Name)) > 24) then Exit;
  if MayUse(Slot, 'searchall') then
    Say(Slot, CLR_DATA, 'No account has that name now; ' + PrefixFor(Slot) + 'searchall ' + Name +
      ' looks through the older names.');
end;

{ "7" at the end of what was typed, where "7d" was probably meant }
procedure SayDaysHint(Slot: Integer; const Asked: string);
var
  N: string;
begin
  N := Copy(Asked, LastDelimiter(' ', Asked) + 1, MaxInt);
  if IsTimeWord(N + 'd') and (StrToIntDef(N, 0) > 0) then
    Say(Slot, CLR_DATA, N + 'd means the last ' + N + ' days.');
end;

{ a time that is none, and how one is said }
procedure SayNoSuchTime(Slot: Integer; const Asked: string);
begin
  Say(Slot, CLR_WARN, 'No such time: ' + ShownText(Asked) + '.');
  Say(Slot, CLR_DATA, RangeLegend);
  SayDaysHint(Slot, Asked);
end;

{ The account of the player on a slot, or of whoever the words name; the slot hears when there is
  none. Who may name somebody else was settled in Run_Command (the [PlayerCommands] reach), so a
  player whose reach is "all" gets the answer here like an admin. }
function TargetOf(Slot: Integer; const Params: string; out Idx: Integer): Boolean;
begin
  Result := False;
  Idx := -1;
  if Trim(Params) = '' then
  begin
    Idx := OnlineProfileOf(Slot);
    if Idx >= 0 then
    begin
      Result := True;
      Exit;
    end;
    if Slot = CONSOLE_SLOT then
      Say(Slot, CLR_WARN, 'The console has no account of its own: name the player (a nick, part of it or #number).')
    else
      Say(Slot, CLR_WARN, NotReadyText(Slot));
    Exit;
  end;
  Idx := ResolveProfileFor(Slot, Params);
  Result := Idx >= 0;
  if not Result then SayNoAccount(Slot, Params);
end;

{ ---------------- <command>id <slot> and <command>p <row>, as in ZitroStats ---------------- }

const
  { the commands that name one account; those in KIND_FIRST take a kind letter before it }
  TARGET_STEMS = ' visits uniquevisits uvisits locations statusa af_status afstatus steam multi' +
                 ' multiaccounts locate privacy privacyall checkp showlocate ';
  KIND_FIRST = ' privacy privacyall checkp showlocate ';
  { the forms: the plain command, <command>id, <command>p and <command>i }
  FORM_NONE = 0;
  FORM_SLOT = 1;
  FORM_ROW = 2;
  FORM_RANK = 3;
  FORM_ENDING: array[FORM_NONE..FORM_RANK] of string = ('', 'id', 'p', 'i');
  FORM_PLACE: array[FORM_NONE..FORM_RANK] of string = ('', '<slot>', '<row of your last list>',
    '<position in the ZitroStats ranking>');

{ the form of a command and the command without its ending; checkp stays checkp }
function FormOf(const C: string; out Stem: string): Integer;
begin
  if not IsKnownCommand(C) then
    for Result := FORM_SLOT to FORM_RANK do
    begin
      Stem := Copy(C, 1, Length(C) - Length(FORM_ENDING[Result]));
      if (Stem + FORM_ENDING[Result] = C) and (Pos(' ' + Stem + ' ', TARGET_STEMS) > 0) then Exit;
    end;
  Stem := C;
  Result := FORM_NONE;
end;

{ a command, also in one of its forms ("visitsp") }
function FormKnown(const C: string): Boolean;
var
  Stem: string;
begin
  FormOf(C, Stem);
  Result := IsKnownCommand(Stem);
end;

{ "/af help" is /af_help, "/af search Kowal" /af_search Kowal and "/af visits 7d" /visits 7d. "/af" alone is the help,
  and with a word that is no command the help says so. }
procedure ExpandAf(var C, P: string);
var
  W, Stem: string;
begin
  W := LowerCase(Copy(P, 1, Pos(' ', P + ' ') - 1));
  C := 'af_help';
  if W = '' then Exit;
  Stem := W;
  if Stem[1] in ['/', '!'] then Delete(Stem, 1, 1);
  if FormKnown('af_' + Stem) then C := 'af_' + Stem
  else if FormKnown(Stem) then C := Stem
  else Exit;
  P := Trim(Copy(P, Length(W) + 1, Length(P)));
end;

{ what is typed behind a command that names an account, in one of its forms }
function FormArgs(const Stem: string; Form: Integer): string;
var
  q, e: Integer;
begin
  Result := COMMAND_HELP[HelpRow(InternalName(Stem))].Args;
  q := Pos('name/#id', Result) - 1;
  if (Form = FORM_NONE) or (q < 1) then Exit;
  e := q;
  while (e < Length(Result)) and not (Result[e] in [']', '>']) do Inc(e);
  Result := Copy(Result, 1, q - 1) + FORM_PLACE[Form] + Copy(Result, e + 1, Length(Result));
end;

{ /visitsid 3 asks about the player on server slot 3, /visitsp 2 about the account in row 2 of
  the last list the asker got. The command gets its plain name back and the number becomes
  #<account> (a slot is read here: one number under a short lock), @<row> (read by the worker,
  which holds the list - RowTargets) or ^<position> (RankTargets), each behind FORM_MARK. Used =
  it was one of these forms; Why is not empty when its number is wrong. Sign and SeesSlots (may
  /online be named) are of the one who asks: on the game thread, before the command is taken. }
procedure ExpandTargetForm(var C, P: string; const Sign: string; SeesSlots: Boolean; var Used: Boolean;
  var Why: string);
var
  Stem, Head, Num, Tail, Form: string;
  Kind: Integer;
  N, Acc, q: Integer;
begin
  Used := False;
  Why := '';
  Kind := FormOf(C, Stem);
  if Kind = FORM_NONE then Exit;
  Used := True;
  Form := Sign + C + ' ' + FormArgs(Stem, Kind);
  C := Stem;
  Head := '';
  Tail := Trim(P);
  if Pos(' ' + Stem + ' ', KIND_FIRST) > 0 then
  begin
    { the kind letter stays in front }
    q := Pos(' ', Tail);
    if q = 0 then
    begin
      Why := 'Usage: ' + Form;
      Exit;
    end;
    Head := Copy(Tail, 1, q - 1) + ' ';
    Tail := Trim(Copy(Tail, q + 1, Length(Tail)));
  end;
  q := Pos(' ', Tail);
  if q > 0 then
  begin
    Num := Copy(Tail, 1, q - 1);
    Tail := Copy(Tail, q, Length(Tail));
  end
  else
  begin
    Num := Tail;
    Tail := '';
  end;
  N := StrToIntDef(Num, -1);
  if Kind = FORM_SLOT then
  begin
    if (N < 1) or (N > 32) then
    begin
      Why := 'Usage: ' + Form;
      Exit;
    end;
    EnterCriticalSection(OnlineCS);
    try
      if OnlineHere[N] then Acc := OnlineProfile[N] else Acc := -2;
    finally LeaveCriticalSection(OnlineCS); end;
    if Acc = -2 then
    begin
      Why := 'Nobody plays on slot ' + IntToStr(N) + '.';
      if SeesSlots then Why := Why + ' ' + Sign + 'online lists the slots.';
    end
    else if Acc < 0 then
      Why := 'The account of the player on slot ' + IntToStr(N) + ' is not ready yet.'
    else
      P := Head + FORM_MARK + '#' + IntToStr(Acc) + Tail;
  end
  else if N < 1 then
    Why := 'Usage: ' + Form
  else if Kind = FORM_RANK then
    P := Head + FORM_MARK + '^' + IntToStr(N) + Tail
  else
    P := Head + FORM_MARK + '@' + IntToStr(N) + Tail;
end;

{ ---------------- positions of the ZitroStats ranking ----------------

  ZitroStats is asked only while the server has its library loaded, and only a reference for
  the moment of the question is held, so ZitroStats can still be reloaded. }

{$IFDEF WINDOWS}
function AfModuleHandle(Name: PChar): PtrUInt; stdcall; external 'kernel32.dll' name 'GetModuleHandleA';
function AfModuleFileName(M: PtrUInt; Buf: PChar; Size: LongWord): LongWord; stdcall;
  external 'kernel32.dll' name 'GetModuleFileNameA';
{$ENDIF}

{ the file of the ZitroStats library when the server has it loaded, '' when ZitroStats does not run }
function ZitroLibraryPath: string;
{$IFDEF WINDOWS}
var
  M: PtrUInt;
  Buf: array[0..1023] of Char;
  n: LongWord;
begin
  Result := '';
  M := AfModuleHandle('zitrostats_dll.dll');
  if M = 0 then Exit;
  n := AfModuleFileName(M, @Buf[0], SizeOf(Buf));
  if (n > 0) and (n < SizeOf(Buf)) then SetString(Result, PChar(@Buf[0]), n);
end;
{$ELSE}
var
  H: THandle;
  Buf: array[0..4095] of Char;
  n, i, p: Integer;
  S, Part: string;
  L: TStringList;
begin
  Result := '';
  { the libraries of the process, from the kernel (read in pieces: the file has no size) }
  H := FileOpen('/proc/self/maps', fmOpenRead or fmShareDenyNone);
  if H = feInvalidHandle then Exit;
  S := '';
  try
    repeat
      n := FileRead(H, Buf, SizeOf(Buf));
      if n > 0 then
      begin
        SetString(Part, PChar(@Buf[0]), n);
        S := S + Part;
      end;
    until n <= 0;
  finally
    FileClose(H);
  end;
  L := TStringList.Create;
  try
    L.Text := S;
    for i := 0 to L.Count - 1 do
      if Pos('/zitrostats_dll.so', L[i]) > 0 then
      begin
        p := Pos('/', L[i]);
        Result := Trim(Copy(L[i], p, Length(L[i])));
        Break;
      end;
  finally
    L.Free;
  end;
end;
{$ENDIF}

{ the account at a position of the ZitroStats ranking (its !top): name, SteamID and, from
  ZitroStats 5.7 on (API 17), the computer it knows the account by }
function ZitroRankAccount(Rank: Integer; out Name, Steam, Hwid, Why: string): Boolean;
type
  TTopCopy = function(Rank: LongInt; Buf: PChar; Size: LongInt): LongInt; cdecl;
var
  Path, S: string;
  H: TLibHandle;
  F: TTopCopy;
  Buf: array[0..511] of Char;
  n, q: Integer;
begin
  Result := False;
  Name := '';
  Steam := '';
  Hwid := '';
  Why := '';
  n := 0;
  Path := ZitroLibraryPath;
  if Path = '' then
  begin
    Why := 'The positions are those of the ZitroStats ranking, and ZitroStats does not run on this server.';
    Exit;
  end;
  H := LoadLibrary(Path);
  if H = NilHandle then
  begin
    Why := 'ZitroStats could not be asked for its ranking.';
    Exit;
  end;
  try
    { Name, tab, SteamID, tab, computer; an older ZitroStats has only the first two fields }
    F := TTopCopy(GetProcedureAddress(H, 'ZS_API_Top_Player_Copy2'));
    if not Assigned(F) then
      F := TTopCopy(GetProcedureAddress(H, 'ZS_API_Top_Player_Copy'));
    if not Assigned(F) then
    begin
      Why := 'This ZitroStats is too old to be asked for its ranking.';
      Exit;
    end;
    n := F(Rank, @Buf[0], SizeOf(Buf));
  finally
    UnloadLibrary(H);
  end;
  if n <= 0 then
  begin
    Why := 'Nobody is at position ' + IntToStr(Rank) + ' of the ZitroStats ranking.';
    Exit;
  end;
  SetString(S, PChar(@Buf[0]), n);
  q := Pos(#9, S);
  if q = 0 then q := Length(S) + 1;
  Name := Copy(S, 1, q - 1);
  S := Copy(S, q + 1, Length(S));
  { the computer goes up to the next tab: a later API may add fields behind it }
  q := Pos(#9, S);
  if q > 0 then
  begin
    Hwid := Copy(S, q + 1, Length(S));
    S := Copy(S, 1, q - 1);
    q := Pos(#9, Hwid);
    if q > 0 then Hwid := Copy(Hwid, 1, q - 1);
    Hwid := Trim(Hwid);
  end;
  Steam := Trim(S);
  if Steam = '0' then Steam := '';
  Result := Name <> '';
  if not Result then
    Why := 'Nobody is at position ' + IntToStr(Rank) + ' of the ZitroStats ranking.';
end;

{ The account here of a player as ZitroStats knows them: by the SteamID, else by the computer (an account
  without Steam), -1 for none. Of several accounts of a computer the one with this name comes first (a name
  of its own is no proof, the computer is); Own: the player asks about themselves, so an account with a
  SteamID, which may be somebody else's of the same computer, is not theirs. On a worker. }
function AccountOfPlayer(const Name, Steam, Hwid: string; Own: Boolean): Integer;
var
  j, Acc: Integer;
begin
  Result := -1;
  LockProfiles;
  try
    if Steam <> '' then
    begin
      { the id as ZitroStats keeps it, or in any of the other ways it can be written }
      Result := ProfileOfSteam(Steam);
      if (Result < 0) and (SteamToId64(Steam) <> '') then Result := ProfileOfId64(SteamToId64(Steam));
      Exit;
    end;
    if Hwid = '' then Exit;
    j := IndexFirst(HwidIndex, Hwid);
    while (j >= 0) and (j < HwidIndex.Count) and (HwidIndex[j] = Hwid) do
    begin
      Acc := Integer(PtrInt(HwidIndex.Objects[j]));
      Inc(j);
      if (Acc < 0) or (Acc >= ProfileCount) then Continue;
      if Own and (GetProfileActiveSteam(Acc) <> '') then Continue;
      if Result < 0 then Result := Acc;
      if SameText(GetProfileActiveName(Acc), Trim(Name)) then Exit(Acc);
    end;
  finally UnlockProfiles; end;
end;

{ "^3" among the words (from <command>i 3): the account here of the player at position 3 of
  the ZitroStats ranking, by the SteamID, else by the computer (an account without Steam), else
  by the whole name - then Why says so while the result is True. On a worker. }
function RankTargets(var P: string; var Why: string): Boolean;
var
  W: TStringList;
  i, Rank, Acc: Integer;
  Name, Steam, Hwid: string;
begin
  Result := True;
  Why := '';
  if Pos(FORM_MARK + '^', P) = 0 then Exit;
  W := TStringList.Create;
  try
    SplitWords(P, W);
    for i := 0 to W.Count - 1 do
    begin
      if (Length(W[i]) < 3) or (Copy(W[i], 1, 2) <> FORM_MARK + '^') then Continue;
      Rank := StrToIntDef(Copy(W[i], 3, Length(W[i])), -1);
      if Rank < 1 then Continue;
      if not ZitroRankAccount(Rank, Name, Steam, Hwid, Why) then
      begin
        Result := False;
        Exit;
      end;
      Acc := AccountOfPlayer(Name, Steam, Hwid, False);
      if Acc < 0 then
      begin
        Acc := AccountNamed(Name);
        if Acc >= 0 then
          Why := Name + ' (position ' + IntToStr(Rank) + ' of the ZitroStats ranking) was found by the name only: ' +
            'the account may be somebody else''s.';
      end;
      if Acc < 0 then
      begin
        Why := Name + ' (position ' + IntToStr(Rank) + ' of the ZitroStats ranking) has no account here.';
        Result := False;
        Exit;
      end;
      W[i] := FORM_MARK + '#' + IntToStr(Acc);
    end;
    P := '';
    for i := 0 to W.Count - 1 do
    begin
      if P <> '' then P := P + ' ';
      P := P + W[i];
    end;
  finally W.Free; end;
end;

{ "@3" among the words: the account in row 3 of the last list this slot got. On a worker - the
  list is copied under the slot's lock. }
function RowTargets(Slot: Integer; var P: string; var Why: string): Boolean;
const
  ROW_LISTS: array[0..2] of string = ('search', 'lastvisits', 'lastvisitors');
var
  W: TStringList;
  i, k, Row: Integer;
  Snap: TSearchResult;
  Taken: Boolean;
begin
  Result := True;
  Why := '';
  if Pos(FORM_MARK + '@', P) = 0 then Exit;
  W := TStringList.Create;
  try
    SplitWords(P, W);
    Taken := False;
    for i := 0 to W.Count - 1 do
    begin
      if (Length(W[i]) < 3) or (Copy(W[i], 1, 2) <> FORM_MARK + '@') then Continue;
      Row := StrToIntDef(Copy(W[i], 3, Length(W[i])), -1);
      if Row < 1 then Continue;
      if not Taken then
      begin
        Snap := ResultSnapshot(Slot);
        Taken := True;
      end;
      if (Snap.PlayerID <> Slot) or (Row > Snap.ResultCount) or (Row > Length(Snap.Results)) then
      begin
        if (Snap.PlayerID <> Slot) or (Snap.ResultCount = 0) then
        begin
          Why := 'You have no list to pick a row from.';
          for k := 0 to High(ROW_LISTS) do
            if MayUse(Slot, ROW_LISTS[k]) then
            begin
              Why := 'You have no list to pick a row from: ask for one first, for example with ' + PrefixFor(Slot) +
                TypedName(ROW_LISTS[k]) + '.';
              Break;
            end;
        end
        else
          Why := 'Your last list has ' + IntToStr(Snap.ResultCount) + ' rows, not ' + IntToStr(Row) + '.';
        Result := False;
        Exit;
      end;
      if (Snap.TaskType = TASK_VISIT_STATS) or (Snap.TaskType = TASK_MULTI_TOP) or
         (Snap.Results[Row - 1].ProfileIndex < 0) then
      begin
        Why := 'The rows of your last list are not accounts.';
        Result := False;
        Exit;
      end;
      W[i] := FORM_MARK + '#' + IntToStr(Snap.Results[Row - 1].ProfileIndex);
    end;
    P := '';
    for i := 0 to W.Count - 1 do
    begin
      if P <> '' then P := P + ' ';
      P := P + W[i];
    end;
  finally W.Free; end;
end;
