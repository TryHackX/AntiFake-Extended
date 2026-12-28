{ ---------------------------------------------------------------------------------------
  AntiFake Extended - settings.ini changed from a website (2.2.0).

  The website never writes the file: it leaves a request in af_web_requests, and the exchange
  thread of the game server (af_web.inc) takes it. What it may ask is on one list below - 33
  keys, each with its range - and every other key of the parser is on the list of af_settings.inc
  it never changes. A change keeps everything else of the file as it was: comments, the order,
  the line ends, a BOM and the comment behind a value. The parser does not look at sections, so a
  change goes to the last line that sets the key, wherever it is, and a key the file does not
  have yet goes into the section the README names for it. The text is read on trial before and
  after the change, the old file is kept in the backup folder (antifake-settings-<date>-<time>-
  <number>.ini, on Linux only for the owner), the new one takes the place of the old one in one
  step - on Linux with its rights, its group and, where the game may give it, its owner; on
  Windows with the rights of the folder; a link is replaced by a file - and the new values are in
  use at once.
  --------------------------------------------------------------------------------------- }

type
  TAfSetKind = (askInt, askBool, askScope);

  TAfSetMeta = record
    Section, Key: string;
    Kind: TAfSetKind;
    Lo, Hi, Def: Integer;     { what a request may ask, and the value without the key }
    Shared: Boolean;          { one value for every server of the database (class W) }
    Floor: Integer;           { AF_FLOOR_* }
  end;

  TAfChange = record
    Idx: Integer;             { in AF_SETTINGS_ALLOWED }
    Remove: Boolean;          { back to the built-in value: every line of the key is commented out }
    Value: Integer;
  end;
  TAfChanges = array of TAfChange;

  TAfLine = record
    Body: AnsiString;         { the line without its end }
    Eol: AnsiString;          { #13#10, #10, #13, or '' for a last line without one }
  end;
  TAfLines = array of TAfLine;

const
  AF_FLOOR_NONE = 0;
  AF_FLOOR_DAYS = 1;          { 0, or at least WebRetentionFloor days }
  AF_FLOOR_COUNT = 2;         { 0, or at least AF_FLOOR_COUNT_MIN }
  AF_FLOOR_COUNT_MIN = 10;
  { a settings.ini over this is not one: it is neither read for a website nor changed }
  AF_SETTINGS_MAX_BYTES = 4 * 1024 * 1024;
  { copies of settings.ini kept in the backup folder }
  AF_SETTINGS_COPIES = 20;
  { the lines of one request }
  AF_CHANGES_MAX = 64;

  AF_SETTINGS_ALLOWED: array[0..32] of TAfSetMeta = (
    { how long the data is kept: one value for the whole database (W) }
    (Section: 'Retention'; Key: 'AddressDays'; Kind: askInt; Lo: 0; Hi: 3650; Def: DEF_ADDRESS_DAYS;
      Shared: True; Floor: AF_FLOOR_DAYS),
    (Section: 'Retention'; Key: 'MaxAddresses'; Kind: askInt; Lo: 0; Hi: 1000; Def: DEF_MAX_ADDRESSES;
      Shared: True; Floor: AF_FLOOR_COUNT),
    (Section: 'Retention'; Key: 'NameDays'; Kind: askInt; Lo: 0; Hi: 3650; Def: DEF_NAME_DAYS;
      Shared: True; Floor: AF_FLOOR_DAYS),
    (Section: 'Retention'; Key: 'HwidDays'; Kind: askInt; Lo: 0; Hi: 3650; Def: DEF_HWID_DAYS;
      Shared: True; Floor: AF_FLOOR_DAYS),
    (Section: 'Visits'; Key: 'VisitKeepDays'; Kind: askInt; Lo: 0; Hi: 3650; Def: DEF_VISIT_KEEP_DAYS;
      Shared: True; Floor: AF_FLOOR_DAYS),
    (Section: 'Visits'; Key: 'VisitKeepCount'; Kind: askInt; Lo: 0; Hi: MAX_VISITS_HARD; Def: DEF_VISIT_KEEP_COUNT;
      Shared: True; Floor: AF_FLOOR_COUNT),
    (Section: 'Geo'; Key: 'GeoKeepDays'; Kind: askInt; Lo: 0; Hi: 3650; Def: DEF_GEO_KEEP_DAYS;
      Shared: True; Floor: AF_FLOOR_DAYS),
    { one value per server (S) }
    (Section: 'Geo'; Key: 'RefreshDays'; Kind: askInt; Lo: 1; Hi: 3650; Def: DEF_GEO_REFRESH_DAYS;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'Geo'; Key: 'Enabled'; Kind: askBool; Lo: 0; Hi: 1; Def: 1;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'Visits'; Key: 'VisitCooldownMinutes'; Kind: askInt; Lo: 0; Hi: 1440; Def: DEF_VISIT_COOLDOWN_MINUTES;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'Visits'; Key: 'LastVisitsRows'; Kind: askInt; Lo: 10; Hi: 5000; Def: 500;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'Retention'; Key: 'ActiveDays'; Kind: askInt; Lo: 0; Hi: 3650; Def: DEF_ACTIVE_DAYS;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'MultiAccounts'; Key: 'MultiAccountNotice'; Kind: askBool; Lo: 0; Hi: 1; Def: 1;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'MultiAccounts'; Key: 'MultiAccountReportScore'; Kind: askInt; Lo: 1; Hi: 100; Def: 55;
      Shared: False; Floor: AF_FLOOR_NONE),
    { the file takes 1-6 (5 and 6 mean 4); a request 1-4 }
    (Section: 'MultiAccounts'; Key: 'MultiAccountMinSignals'; Kind: askInt; Lo: 1; Hi: 4; Def: 1;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'MultiAccounts'; Key: 'MultiAccountMinLinks'; Kind: askInt; Lo: 1; Hi: 100; Def: 1;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'MultiAccounts'; Key: 'MultiAccountByAddress'; Kind: askBool; Lo: 0; Hi: 1; Def: 1;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'MultiAccounts'; Key: 'MultiAccountMaxShared'; Kind: askInt; Lo: 2; Hi: 1000; Def: 20;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'MultiAccounts'; Key: 'MultiAccountMaxSharedComputer'; Kind: askInt; Lo: 2; Hi: 5000; Def: 200;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'MultiAccounts'; Key: 'MultiAccountMaxLinks'; Kind: askInt; Lo: 1; Hi: 500; Def: 25;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'PlayerCommands'; Key: 'PlayerLastVisitors'; Kind: askScope; Lo: 0; Hi: 2; Def: 2;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'PlayerCommands'; Key: 'PlayerVisitStats'; Kind: askScope; Lo: 0; Hi: 2; Def: 2;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'PlayerCommands'; Key: 'PlayerVisits'; Kind: askScope; Lo: 0; Hi: 2; Def: 1;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'PlayerCommands'; Key: 'PlayerStatus'; Kind: askScope; Lo: 0; Hi: 2; Def: 1;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'PlayerCommands'; Key: 'PlayerNames'; Kind: askScope; Lo: 0; Hi: 2; Def: 1;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'PlayerCommands'; Key: 'PlayerSteam'; Kind: askScope; Lo: 0; Hi: 2; Def: 1;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'PlayerCommands'; Key: 'PlayerLocate'; Kind: askScope; Lo: 0; Hi: 2; Def: 1;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'PlayerCommands'; Key: 'PlayerVisitsOf'; Kind: askScope; Lo: 0; Hi: 2; Def: 0;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'PlayerCommands'; Key: 'PlayerProfiles'; Kind: askScope; Lo: 0; Hi: 2; Def: 0;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'PlayerCommands'; Key: 'PlayerSearch'; Kind: askScope; Lo: 0; Hi: 2; Def: 0;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'PlayerCommands'; Key: 'PlayerMulti'; Kind: askScope; Lo: 0; Hi: 2; Def: 0;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'PlayerCommands'; Key: 'PlayerHelp'; Kind: askScope; Lo: 0; Hi: 2; Def: 2;
      Shared: False; Floor: AF_FLOOR_NONE),
    (Section: 'Steam'; Key: 'SteamRefreshDays'; Kind: askInt; Lo: 1; Hi: 365; Def: DEF_STEAM_REFRESH_DAYS;
      Shared: False; Floor: AF_FLOOR_NONE));

  AF_SCOPE_WORDS: array[0..2] of string = ('off', 'self', 'all');

var
  { what the start read: the path of settings.ini, the SHA-1 of its bytes and how many of its lines
    the parser did not take; the strings belong to WebCS }
  WebCS: TRTLCriticalSection;
  SettingsFilePath: string = '';
  SettingsFileHash: string = '';
  SettingsFileWarnings: Integer = 0;
  { one more after every change put in use without a new start: the script compares it once a
    second and reads again the values it keeps itself (Get_Settings_Gen) }
  SettingsGen: LongInt = 0;

{ ---------------- the keys ---------------- }

{ "Retention.AddressDays" (any case; the section is part of the name) -> its place, -1 = none }
function AfSetIndex(const Name: string): Integer;
var
  k: Integer;
begin
  Result := -1;
  for k := 0 to High(AF_SETTINGS_ALLOWED) do
    if SameText(Name, AF_SETTINGS_ALLOWED[k].Section + '.' + AF_SETTINGS_ALLOWED[k].Key) then
    begin
      Result := k;
      Exit;
    end;
end;

function AfSetName(Idx: Integer): string;
begin
  Result := AF_SETTINGS_ALLOWED[Idx].Section + '.' + AF_SETTINGS_ALLOWED[Idx].Key;
end;

{ the value of a key in S as a number: a switch 0 or 1, a reach 0 (off), 1 (self) or 2 (all) }
function AfSetGet(const S: TAntiFakeSettings; Idx: Integer): Integer;
var
  K: string;
begin
  K := LowerCase(AF_SETTINGS_ALLOWED[Idx].Key);
  if K = 'addressdays' then Result := S.AddressDays
  else if K = 'maxaddresses' then Result := S.MaxAddresses
  else if K = 'namedays' then Result := S.NameDays
  else if K = 'hwiddays' then Result := S.HwidDays
  else if K = 'visitkeepdays' then Result := S.VisitKeepDays
  else if K = 'visitkeepcount' then Result := S.VisitKeepCount
  else if K = 'geokeepdays' then Result := S.GeoKeepDays
  else if K = 'refreshdays' then Result := S.GeoRefreshDays
  else if K = 'enabled' then Result := Ord(S.GeoEnabled)
  else if K = 'visitcooldownminutes' then Result := S.VisitCooldownMinutes
  else if K = 'lastvisitsrows' then Result := S.LastVisitsRows
  else if K = 'activedays' then Result := S.ActiveDays
  else if K = 'multiaccountnotice' then Result := Ord(S.MultiNotice)
  else if K = 'multiaccountreportscore' then Result := S.MultiReportScore
  else if K = 'multiaccountminsignals' then Result := S.MultiMinSignals
  else if K = 'multiaccountminlinks' then Result := S.MultiMinLinks
  else if K = 'multiaccountbyaddress' then Result := Ord(S.MultiByAddress)
  else if K = 'multiaccountmaxshared' then Result := S.MultiMaxShared
  else if K = 'multiaccountmaxsharedcomputer' then Result := S.MultiMaxSharedPC
  else if K = 'multiaccountmaxlinks' then Result := S.MultiMaxLinks
  else if K = 'playerlastvisitors' then Result := S.CmdLastVisitors
  else if K = 'playervisitstats' then Result := S.CmdVisitStats
  else if K = 'playervisits' then Result := S.CmdVisits
  else if K = 'playerstatus' then Result := S.CmdStatus
  else if K = 'playernames' then Result := S.CmdNames
  else if K = 'playersteam' then Result := S.CmdStopSteam
  else if K = 'playerlocate' then Result := S.CmdLocate
  else if K = 'playervisitsof' then Result := S.CmdVisitsOf
  else if K = 'playerprofiles' then Result := S.CmdProfiles
  else if K = 'playersearch' then Result := S.CmdSearch
  else if K = 'playermulti' then Result := S.CmdMulti
  else if K = 'playerhelp' then Result := S.CmdHelp
  else if K = 'steamrefreshdays' then Result := S.SteamRefreshDays
  else Result := 0;
end;

{ one key of S takes V: a single assignment of a number or a switch, nothing else changes }
procedure AfSetPut(var S: TAntiFakeSettings; Idx, V: Integer);
var
  K: string;
begin
  K := LowerCase(AF_SETTINGS_ALLOWED[Idx].Key);
  if K = 'addressdays' then S.AddressDays := V
  else if K = 'maxaddresses' then S.MaxAddresses := V
  else if K = 'namedays' then S.NameDays := V
  else if K = 'hwiddays' then S.HwidDays := V
  else if K = 'visitkeepdays' then S.VisitKeepDays := V
  else if K = 'visitkeepcount' then S.VisitKeepCount := V
  else if K = 'geokeepdays' then S.GeoKeepDays := V
  else if K = 'refreshdays' then S.GeoRefreshDays := V
  else if K = 'enabled' then S.GeoEnabled := V <> 0
  else if K = 'visitcooldownminutes' then S.VisitCooldownMinutes := V
  else if K = 'lastvisitsrows' then S.LastVisitsRows := V
  else if K = 'activedays' then S.ActiveDays := V
  else if K = 'multiaccountnotice' then S.MultiNotice := V <> 0
  else if K = 'multiaccountreportscore' then S.MultiReportScore := V
  else if K = 'multiaccountminsignals' then S.MultiMinSignals := V
  else if K = 'multiaccountminlinks' then S.MultiMinLinks := V
  else if K = 'multiaccountbyaddress' then S.MultiByAddress := V <> 0
  else if K = 'multiaccountmaxshared' then S.MultiMaxShared := V
  else if K = 'multiaccountmaxsharedcomputer' then S.MultiMaxSharedPC := V
  else if K = 'multiaccountmaxlinks' then S.MultiMaxLinks := V
  else if K = 'playerlastvisitors' then S.CmdLastVisitors := V
  else if K = 'playervisitstats' then S.CmdVisitStats := V
  else if K = 'playervisits' then S.CmdVisits := V
  else if K = 'playerstatus' then S.CmdStatus := V
  else if K = 'playernames' then S.CmdNames := V
  else if K = 'playersteam' then S.CmdStopSteam := V
  else if K = 'playerlocate' then S.CmdLocate := V
  else if K = 'playervisitsof' then S.CmdVisitsOf := V
  else if K = 'playerprofiles' then S.CmdProfiles := V
  else if K = 'playersearch' then S.CmdSearch := V
  else if K = 'playermulti' then S.CmdMulti := V
  else if K = 'playerhelp' then S.CmdHelp := V
  else if K = 'steamrefreshdays' then S.SteamRefreshDays := V;
end;

{ a value as the file and a website write it: 180, 1, self }
function AfSetText(Idx, V: Integer): string;
begin
  case AF_SETTINGS_ALLOWED[Idx].Kind of
    askBool: if V <> 0 then Result := '1' else Result := '0';
    askScope: if (V >= 0) and (V <= 2) then Result := AF_SCOPE_WORDS[V] else Result := IntToStr(V);
  else
    Result := IntToStr(V);
  end;
end;

{ a value of a request: a whole number, a switch (1/0, yes/no, true/false, on/off) or a reach
  (off/self/all, 0/1/2) - the words the parser takes }
function AfSetParseValue(Idx: Integer; const Text: string; out V: Integer): Boolean;
var
  T: string;
begin
  Result := False;
  V := 0;
  T := LowerCase(Trim(Text));
  case AF_SETTINGS_ALLOWED[Idx].Kind of
    askBool:
      if (T = '1') or (T = 'yes') or (T = 'true') or (T = 'on') then begin V := 1; Result := True; end
      else if (T = '0') or (T = 'no') or (T = 'false') or (T = 'off') then begin V := 0; Result := True; end;
    askScope:
      if (T = 'off') or (T = '0') then begin V := 0; Result := True; end
      else if (T = 'self') or (T = '1') then begin V := 1; Result := True; end
      else if (T = 'all') or (T = '2') then begin V := 2; Result := True; end;
  else
    Result := (T <> '') and (Length(T) <= 9) and TryStrToInt(T, V);
  end;
end;

{ the range of a key in words, for an answer }
function AfSetRangeText(Idx: Integer): string;
begin
  case AF_SETTINGS_ALLOWED[Idx].Kind of
    askBool: Result := '0 or 1';
    askScope: Result := 'off, self or all';
  else
    Result := 'a whole number from ' + IntToStr(AF_SETTINGS_ALLOWED[Idx].Lo) + ' to ' + IntToStr(AF_SETTINGS_ALLOWED[Idx].Hi);
  end;
end;

{ ---------------- the file ---------------- }

function AfHex(const Bytes: AnsiString): string;
const
  HexDigits: array[0..15] of Char = '0123456789abcdef';
var
  k: Integer;
begin
  SetLength(Result, Length(Bytes) * 2);
  for k := 1 to Length(Bytes) do
  begin
    Result[k * 2 - 1] := HexDigits[Ord(Bytes[k]) shr 4];
    Result[k * 2] := HexDigits[Ord(Bytes[k]) and 15];
  end;
end;

{ what says that the file changed: the SHA-1 of its bytes, 40 hex digits }
function AfSettingsHash(const Text: AnsiString): string;
begin
  Result := AfHex(MySha1(Text));
end;

{ the whole file as bytes; False when it is missing, cannot be read or is longer than MaxBytes }
function AfReadFileBytes(const Path: string; out Text: AnsiString; MaxBytes: Int64): Boolean;
var
  F: TFileStream;
begin
  Result := False;
  Text := '';
  try
    F := TFileStream.Create(Path, fmOpenRead or fmShareDenyNone);
    try
      if F.Size > MaxBytes then Exit;
      SetLength(Text, F.Size);
      if F.Size > 0 then F.ReadBuffer(Text[1], F.Size);
      Result := True;
    finally F.Free; end;
  except
    Result := False;
    Text := '';
  end;
end;

{ the lines of a text and what ends each one, the way TStringList splits it (CR, LF or CR LF);
  a UTF-8 BOM is kept apart }
procedure AfSplitLines(const Text: AnsiString; out Bom: AnsiString; out Lines: TAfLines);
var
  p, q, n: Integer;
begin
  Bom := '';
  Lines := nil;
  p := 1;
  if Copy(Text, 1, 3) = #$EF#$BB#$BF then
  begin
    Bom := #$EF#$BB#$BF;
    p := 4;
  end;
  n := 0;
  while p <= Length(Text) do
  begin
    q := p;
    while (q <= Length(Text)) and (Text[q] <> #10) and (Text[q] <> #13) do Inc(q);
    if n >= Length(Lines) then SetLength(Lines, n * 2 + 32);
    Lines[n].Body := Copy(Text, p, q - p);
    if q > Length(Text) then
      Lines[n].Eol := ''
    else if (Text[q] = #13) and (q < Length(Text)) and (Text[q + 1] = #10) then
    begin
      Lines[n].Eol := #13#10;
      Inc(q);
    end
    else
      Lines[n].Eol := Text[q];
    Inc(n);
    p := q + 1;
  end;
  SetLength(Lines, n);
end;

function AfJoinLines(const Bom: AnsiString; const Lines: TAfLines): AnsiString;
var
  k: Integer;
begin
  Result := Bom;
  for k := 0 to High(Lines) do Result := Result + Lines[k].Body + Lines[k].Eol;
end;

{ the key a line sets, lower case, as the parser reads it; '' for a comment, a section, an empty
  line or a line without '=' }
function AfLineKey(const Body: AnsiString): string;
var
  T: string;
  Eq: Integer;
begin
  Result := '';
  T := Trim(Body);
  if (T = '') or (T[1] = ';') or (T[1] = '#') or (T[1] = '[') then Exit;
  Eq := Pos('=', T);
  if Eq < 2 then Exit;
  Result := LowerCase(Trim(Copy(T, 1, Eq - 1)));
end;

{ a line the parser skips as the head of a section }
function AfLineOpensSection(const Body: AnsiString): Boolean;
var
  T: string;
begin
  T := Trim(Body);
  Result := (T <> '') and (T[1] = '[');
end;

{ the section a line opens, lower case; '' when it opens none }
function AfLineSection(const Body: AnsiString): string;
var
  T: string;
  p: Integer;
begin
  Result := '';
  T := Trim(Body);
  if (T = '') or (T[1] <> '[') then Exit;
  p := Pos(']', T);
  if p = 0 then p := Length(T) + 1;
  Result := LowerCase(Trim(Copy(T, 2, p - 2)));
end;

{ the line with another value; the key, the spaces around the '=' and whatever stands behind the
  value (spaces and a comment) stay as they were. The value ends where SettingValueOf ends it. }
function AfLineWithValue(const Body, NewValue: AnsiString): AnsiString;
var
  Eq, p, q, VStart, VEnd: Integer;
  Rest: AnsiString;
begin
  Eq := Pos('=', Body);
  p := Eq + 1;
  while (p <= Length(Body)) and ((Body[p] = ' ') or (Body[p] = #9)) do Inc(p);
  VStart := p;
  if (p <= Length(Body)) and (Body[p] = '"') then
  begin
    VEnd := Length(Body);
    for q := p + 1 to Length(Body) do
      if Body[q] = '"' then
      begin
        VEnd := q;
        Break;
      end;
  end
  else if (p <= Length(Body)) and (Body[p] = ';') then
    VEnd := p - 1
  else
  begin
    VEnd := Length(Body);
    for q := p + 1 to Length(Body) do
      if (Body[q] = ';') and ((Body[q - 1] = ' ') or (Body[q - 1] = #9)) then
      begin
        VEnd := q - 1;
        Break;
      end;
    while (VEnd >= VStart) and ((Body[VEnd] = ' ') or (Body[VEnd] = #9)) do Dec(VEnd);
  end;
  Rest := Copy(Body, VEnd + 1, MaxInt);
  { "Key = ; a comment": the value goes in front of the comment, a space between them }
  if (Rest <> '') and (Rest[1] = ';') then Rest := ' ' + Rest;
  Result := Copy(Body, 1, VStart - 1) + NewValue + Rest;
end;

{ the end of line the file uses most: the one of its first line that has one }
function AfDefaultEol(const Lines: TAfLines): AnsiString;
var
  k: Integer;
begin
  for k := 0 to High(Lines) do
    if Lines[k].Eol <> '' then
    begin
      Result := Lines[k].Eol;
      Exit;
    end;
  Result := LineEnding;
end;

procedure AfInsertLine(var Lines: TAfLines; At: Integer; const Body, Eol: AnsiString);
var
  k: Integer;
begin
  SetLength(Lines, Length(Lines) + 1);
  for k := High(Lines) downto At + 1 do Lines[k] := Lines[k - 1];
  Lines[At].Body := Body;
  Lines[At].Eol := Eol;
end;

{ Text with the changes made. A key with lines of its own: its last line gets the new value (an
  earlier one is read first and loses to it). Back to the built-in value: every line of the key
  becomes a comment. A key without a line: "Key = value" at the end of the last block of its
  section, or a new section at the end of the file. }
function AfSettingsApplyText(const Text: AnsiString; const Ch: TAfChanges): AnsiString;
var
  Bom, Eol, Sec: AnsiString;
  Lines: TAfLines;
  c, k, Last, Head, Block: Integer;
  Key: string;
  M: TAfSetMeta;
begin
  AfSplitLines(Text, Bom, Lines);
  Eol := AfDefaultEol(Lines);
  for c := 0 to High(Ch) do
  begin
    M := AF_SETTINGS_ALLOWED[Ch[c].Idx];
    Key := LowerCase(M.Key);
    if Ch[c].Remove then
    begin
      for k := 0 to High(Lines) do
        if AfLineKey(Lines[k].Body) = Key then Lines[k].Body := '; ' + Lines[k].Body;
      Continue;
    end;
    Last := -1;
    for k := 0 to High(Lines) do
      if AfLineKey(Lines[k].Body) = Key then Last := k;
    if Last >= 0 then
    begin
      Lines[Last].Body := AfLineWithValue(Lines[Last].Body, AfSetText(Ch[c].Idx, Ch[c].Value));
      Continue;
    end;
    { the last time the file opens the section of the key }
    Head := -1;
    for k := 0 to High(Lines) do
      if AfLineSection(Lines[k].Body) = LowerCase(M.Section) then Head := k;
    if Head >= 0 then
    begin
      { the block of that section runs to the next one (or the end of the file); the new line goes
        after its last line that is not empty }
      Block := Head;
      k := Head + 1;
      while (k <= High(Lines)) and not AfLineOpensSection(Lines[k].Body) do
      begin
        if Trim(Lines[k].Body) <> '' then Block := k;
        Inc(k);
      end;
      if Lines[Block].Eol = '' then
      begin
        Lines[Block].Eol := Eol;
        AfInsertLine(Lines, Block + 1, M.Key + ' = ' + AfSetText(Ch[c].Idx, Ch[c].Value), '');
      end
      else
        AfInsertLine(Lines, Block + 1, M.Key + ' = ' + AfSetText(Ch[c].Idx, Ch[c].Value), Eol);
      Continue;
    end;
    { no such section: a new one at the end }
    k := Length(Lines);
    if (k > 0) and (Lines[k - 1].Eol = '') then Lines[k - 1].Eol := Eol;
    if (k > 0) and (Trim(Lines[k - 1].Body) <> '') then AfInsertLine(Lines, Length(Lines), '', Eol);
    Sec := '[' + M.Section + ']';
    AfInsertLine(Lines, Length(Lines), Sec, Eol);
    AfInsertLine(Lines, Length(Lines), M.Key + ' = ' + AfSetText(Ch[c].Idx, Ch[c].Value), Eol);
  end;
  Result := AfJoinLines(Bom, Lines);
end;

{ which keys of the list the text sets (a line the parser reads for it, valid or not) }
procedure AfKeysSet(const Text: AnsiString; out IsSet: array of Boolean);
var
  Bom: AnsiString;
  Lines: TAfLines;
  k, i: Integer;
  Key: string;
begin
  for i := 0 to High(IsSet) do IsSet[i] := False;
  AfSplitLines(Text, Bom, Lines);
  for k := 0 to High(Lines) do
  begin
    Key := AfLineKey(Lines[k].Body);
    if Key = '' then Continue;
    for i := 0 to High(AF_SETTINGS_ALLOWED) do
      if (i <= High(IsSet)) and (LowerCase(AF_SETTINGS_ALLOWED[i].Key) = Key) then IsSet[i] := True;
  end;
end;

{ ---------------- a request ---------------- }

{ the name a request gave, fit for an answer: printable ASCII, at most 60 characters }
function AfShownName(const S: string): string;
var
  k: Integer;
begin
  Result := Copy(S, 1, 60);
  for k := 1 to Length(Result) do
    if (Ord(Result[k]) < 32) or (Ord(Result[k]) > 126) then Result[k] := '?';
end;

{ The lines of a request: "Section.Key=value", or "Section.Key" alone for the built-in value (a
  value of one server only). Shared: the values every server of the database takes (class W),
  which need a value and stay over the floor: days 0 or at least Floor, counters 0 or at least
  10. False with Why when the request is refused as a whole. }
function AfParseChanges(const Payload: string; Shared: Boolean; Floor: Integer; out Ch: TAfChanges;
  out Why: string): Boolean;
var
  L: TStringList;
  k, n, Eq, Idx, V, j: Integer;
  Line, Name, Value: string;
  M: TAfSetMeta;
begin
  Result := False;
  Ch := nil;
  Why := '';
  n := 0;
  L := TStringList.Create;
  try
    L.Text := Payload;
    for k := 0 to L.Count - 1 do
    begin
      Line := Trim(L[k]);
      if Line = '' then Continue;
      if n >= AF_CHANGES_MAX then
      begin
        Why := 'more than ' + IntToStr(AF_CHANGES_MAX) + ' lines in one request';
        Exit;
      end;
      Eq := Pos('=', Line);
      if Eq > 0 then
      begin
        Name := Trim(Copy(Line, 1, Eq - 1));
        Value := Trim(Copy(Line, Eq + 1, MaxInt));
      end
      else
      begin
        Name := Line;
        Value := '';
      end;
      Idx := AfSetIndex(Name);
      if Idx < 0 then
      begin
        Why := '"' + AfShownName(Name) + '" is not a setting a website may change';
        Exit;
      end;
      M := AF_SETTINGS_ALLOWED[Idx];
      if Shared and not M.Shared then
      begin
        Why := AfSetName(Idx) + ' belongs to one server, not to every server of the database';
        Exit;
      end;
      if not Shared and M.Shared then
      begin
        Why := AfSetName(Idx) + ' is one value for every server of the database: change it as a shared value';
        Exit;
      end;
      for j := 0 to n - 1 do
        if Ch[j].Idx = Idx then
        begin
          Why := AfSetName(Idx) + ' is named twice';
          Exit;
        end;
      SetLength(Ch, n + 1);
      Ch[n].Idx := Idx;
      Ch[n].Remove := Eq = 0;
      Ch[n].Value := M.Def;
      if Eq = 0 then
      begin
        if Shared then
        begin
          Why := AfSetName(Idx) + ': a shared value needs a value';
          Exit;
        end;
        Inc(n);
        Continue;
      end;
      if not AfSetParseValue(Idx, Value, V) then
      begin
        Why := AfSetName(Idx) + ': "' + AfShownName(Value) + '" is not ' + AfSetRangeText(Idx);
        Exit;
      end;
      if (V < M.Lo) or (V > M.Hi) then
      begin
        Why := AfSetName(Idx) + ': ' + IntToStr(V) + ' is not ' + AfSetRangeText(Idx);
        Exit;
      end;
      if (M.Floor = AF_FLOOR_DAYS) and (V > 0) and (V < Floor) then
      begin
        Why := Format('%s: %d days is under the floor of this server (WebRetentionFloor = %d): 0 or at least %d',
          [AfSetName(Idx), V, Floor, Floor]);
        Exit;
      end;
      if (M.Floor = AF_FLOOR_COUNT) and (V > 0) and (V < AF_FLOOR_COUNT_MIN) then
      begin
        Why := Format('%s: %d is too few: 0 or at least %d', [AfSetName(Idx), V, AF_FLOOR_COUNT_MIN]);
        Exit;
      end;
      Ch[n].Value := V;
      Inc(n);
    end;
  finally L.Free; end;
  if n = 0 then
  begin
    Why := 'the request names no setting';
    Exit;
  end;
  Result := True;
end;

{ what the values of S lead to that is worth a word (PLAN 5.5), '' for nothing }
function AfCrossWarnings(const S: TAntiFakeSettings): string;
begin
  Result := '';
  if (S.GeoKeepDays <> 0) and (S.GeoKeepDays <= S.GeoRefreshDays) then
    Result := Format('GeoKeepDays %d is not longer than RefreshDays %d: a place is forgotten before it is due ' +
      'to be looked up again', [S.GeoKeepDays, S.GeoRefreshDays]);
  if (S.GeoKeepDays <> 0) and (S.AddressDays <> 0) and (S.GeoKeepDays < S.AddressDays) then
  begin
    if Result <> '' then Result := Result + '; ';
    Result := Result + Format('GeoKeepDays %d is shorter than AddressDays %d: accounts keep addresses whose ' +
      'place is forgotten', [S.GeoKeepDays, S.AddressDays]);
  end;
end;

{ a text for JSON: quotes, backslashes and control characters escaped; the bytes are UTF-8
  (what is in the code page of the players is turned into it first) }
function AfJsonStr(const S: AnsiString): string;
var
  U: AnsiString;
  k: Integer;
  c: Char;
begin
  U := CleanUtf8(CodepageToUtf8(S, Settings.MysqlCodepage));
  Result := '"';
  for k := 1 to Length(U) do
  begin
    c := U[k];
    if c = '"' then Result := Result + '\"'
    else if c = '\' then Result := Result + '\\'
    else if Ord(c) < 32 then Result := Result + '\u' + IntToHex(Ord(c), 4)
    else Result := Result + c;
  end;
  Result := Result + '"';
end;

{ What a request does to the text of settings.ini, nothing written: 'done: ...' with the new text
  and the changes (a JSON object: "Section.Key" with old, old_set, new and new_set), or
  'refused: ...'. Shared: the values of every server (class W). Warning: what the new values lead
  to. }
function AfEditText(const Text, Payload: AnsiString; Shared: Boolean; Floor: Integer; out NewText, Changes,
  Warning: string): string;
var
  Ch: TAfChanges;
  Why: string;
  OldS, NewS: TAntiFakeSettings;
  OldBad, OldUnknown, NewBad, NewUnknown, k, Idx, Want, Got: Integer;
  OldSet, NewSet: array of Boolean;
  Touched: Boolean;
begin
  NewText := '';
  Changes := '';
  Warning := '';
  if not AfParseChanges(Payload, Shared, Floor, Ch, Why) then
  begin
    Result := 'refused: ' + Why;
    Exit;
  end;
  LoadSettingsText(Text, OldS, OldBad, OldUnknown);
  NewText := AfSettingsApplyText(Text, Ch);
  if NewText = Text then
  begin
    Result := 'refused: nothing to change, settings.ini already says so';
    Exit;
  end;
  LoadSettingsText(NewText, NewS, NewBad, NewUnknown);
  if (NewBad > OldBad) or (NewUnknown > OldUnknown) then
  begin
    Result := Format('refused: the changed file would have lines the parser does not take (%d out of range, ' +
      '%d unknown; before %d and %d)', [NewBad, NewUnknown, OldBad, OldUnknown]);
    Exit;
  end;
  SetLength(OldSet, Length(AF_SETTINGS_ALLOWED));
  SetLength(NewSet, Length(AF_SETTINGS_ALLOWED));
  AfKeysSet(Text, OldSet);
  AfKeysSet(NewText, NewSet);
  Touched := False;
  for k := 0 to High(Ch) do
  begin
    Idx := Ch[k].Idx;
    Want := Ch[k].Value;
    Got := AfSetGet(NewS, Idx);
    if Got <> Want then
    begin
      Result := Format('refused: %s would read as %s, not %s', [AfSetName(Idx), AfSetText(Idx, Got),
        AfSetText(Idx, Want)]);
      Exit;
    end;
    if Changes <> '' then Changes := Changes + ', ';
    Changes := Changes + AfJsonStr(AfSetName(Idx)) + ': {"old": ' + AfJsonStr(AfSetText(Idx, AfSetGet(OldS, Idx))) +
      ', "old_set": ' + BoolToStr(OldSet[Idx], 'true', 'false') + ', "new": ' + AfJsonStr(AfSetText(Idx, Got)) +
      ', "new_set": ' + BoolToStr(NewSet[Idx], 'true', 'false') + '}';
    if (LowerCase(AF_SETTINGS_ALLOWED[Idx].Key) = 'geokeepdays') or (LowerCase(AF_SETTINGS_ALLOWED[Idx].Key) = 'refreshdays') or
       (LowerCase(AF_SETTINGS_ALLOWED[Idx].Key) = 'addressdays') then Touched := True;
  end;
  Changes := '{' + Changes + '}';
  if Touched then Warning := AfCrossWarnings(NewS);
  Result := Format('done: %d setting(s)', [Length(Ch)]);
end;

{ ---------------- writing it ---------------- }

{ Data into Path in one step: a new file beside it (.af-new), on the disk, then renamed over it.
  On Linux the new file gets the rights of KeepOf (its owner and group when the game may give
  them) before a byte goes in, or Mode when KeepOf is ''; rights that cannot be set, or a group
  that cannot be kept while it has rights to the file, stop the write and nothing is replaced. }
function AfWriteFileMode(const Path, Data: AnsiString; Mode: LongInt; const KeepOf: string): Boolean;
var
  Tmp: string;
  F: TFileStream;
  {$IFDEF UNIX}
  St, St2: Stat;
  {$ENDIF}
begin
  Result := False;
  Tmp := Path + '.af-new';
  try
    if FileExists(Tmp) then DeleteFile(Tmp);
    F := TFileStream.Create(Tmp, fmCreate);
    try
      {$IFDEF UNIX}
      { the rights go on the new, still empty file (FPC 3.2.2 has no fpFChmod, only the calls on a
        path) }
      if (KeepOf <> '') and (fpStat(KeepOf, St) = 0) then
      begin
        if fpChmod(Tmp, St.st_mode and &7777) <> 0 then
          raise EInOutError.Create('cannot set the rights of ' + Tmp);
        { the owner and the group of the old file; a game that may not give the owner away (only
          root may) still gives the group when it is one of its own (-1: the owner stays) }
        if fpChown(Tmp, St.st_uid, St.st_gid) <> 0 then
          fpChown(Tmp, TUid($FFFFFFFF), St.st_gid);
        if (fpStat(Tmp, St2) = 0) and (St2.st_gid <> St.st_gid) and ((St.st_mode and &070) <> 0) then
          raise EInOutError.Create('cannot keep the group of ' + KeepOf);
      end
      else if fpChmod(Tmp, Mode) <> 0 then
        raise EInOutError.Create('cannot set the rights of ' + Tmp);
      {$ENDIF}
      if Data <> '' then F.WriteBuffer(Data[1], Length(Data));
      { AF-29: not on the disk - the old file stays }
      if not SyncFileHandle(F.Handle) then
        raise EInOutError.Create('cannot put ' + Tmp + ' on the disk');
    finally
      F.Free;
    end;
    Result := ReplaceFileAtomic(Tmp, Path);
  except
    Result := False;
  end;
  if not Result then
    try DeleteFile(Tmp); except end;
end;

function AfReplaceKeepingRights(const Path, Data: AnsiString): Boolean;
begin
  Result := AfWriteFileMode(Path, Data, &640, Path);
end;

{ the folder the copies of settings.ini go to: the backup folder beside the database }
function AfSettingsCopyDir: string;
var
  Db: string;
begin
  Db := CurrentDbPath;
  if Db = '' then Db := Settings.DatabaseFile;
  Result := BackupDirFor(Db);
end;

{ a name of a copy: antifake-settings-YYYYMMDD-HHNNSS-NN.ini, NN the copies of that second (01-99) }
function AfIsSettingsCopyName(const Name: string): Boolean;
const
  HEAD = 'antifake-settings-';
var
  k: Integer;
  Tail: string;
begin
  Result := False;
  if (Length(Name) <> Length(HEAD) + 22) or (Copy(Name, 1, Length(HEAD)) <> HEAD) then Exit;
  Tail := Copy(Name, Length(HEAD) + 1, MaxInt);
  if (Tail[9] <> '-') or (Tail[16] <> '-') or (Copy(Tail, 19, 4) <> '.ini') then Exit;
  for k := 1 to 18 do
    if not (k in [9, 16]) and not (Tail[k] in ['0'..'9']) then Exit;
  Result := True;
end;

{ byte by byte: the order of the date, the time and the number in the names (the list's own
  order follows the language of the system, which may skip the hyphens) }
function AfCompareNames(List: TStringList; A, B: Integer): Integer;
begin
  Result := CompareStr(List[A], List[B]);
end;

{ The old file kept as antifake-settings-YYYYMMDD-HHNNSS-NN.ini (only the owner reads it), the
  oldest ones over AF_SETTINGS_COPIES go - the oldest by the date, the time and the number of the
  name: with "-2" after a name without a number, and "-10" before "-2", a newer copy of the same
  second could go first (AF220-09). The copy just made always stays, also when copies of a clock
  that went back have later names. Other files of the folder are never touched. Path: the copy;
  False when it could not be written. }
function AfKeepSettingsCopy(const Text: AnsiString; out Path: string): Boolean;
var
  Dir, Stamp: string;
  Files: TStringList;
  Info: TSearchRec;
  n, k, Keep: Integer;
begin
  Result := False;
  Path := '';
  Dir := AfSettingsCopyDir;
  if not DirectoryExists(Dir) then
    if not ForceDirectories(Dir) then Exit;
  Stamp := FormatDateTime('yyyymmdd-hhnnss', Now);
  n := 1;
  repeat
    Path := Dir + PathDelim + 'antifake-settings-' + Stamp + '-' + Format('%.2d', [n]) + '.ini';
    Inc(n);
  until not FileExists(Path) or (n > 99);
  if not AfWriteFileMode(Path, Text, &600, '') then Exit;
  Result := True;
  Files := TStringList.Create;
  try
    if FindFirst(Dir + PathDelim + 'antifake-settings-*.ini', faAnyFile, Info) = 0 then
    begin
      repeat
        if ((Info.Attr and faDirectory) = 0) and AfIsSettingsCopyName(Info.Name) then Files.Add(Info.Name);
      until FindNext(Info) <> 0;
      FindClose(Info);
    end;
    Files.CustomSort(@AfCompareNames);
    Keep := AF_SETTINGS_COPIES;
    k := Files.IndexOf(ExtractFileName(Path));
    if k >= 0 then
    begin
      Files.Delete(k);
      Dec(Keep);
    end;
    for k := 0 to Files.Count - Keep - 1 do
      DeleteFile(Dir + PathDelim + Files[k]);
  finally Files.Free; end;
end;

{ ---------------- in use at once ---------------- }

{ The values a website may change, from Fresh (a file read on trial) into the settings the
  library runs on: numbers and switches only, one assignment each and no lock - a thread that
  reads one sees the old or the new value, and no list or index depends on them (the limits are
  applied where they are used). Everything else - the engine, the database, the texts - waits for
  a new start. }
procedure ApplyLiveSettings(const Fresh: TAntiFakeSettings);
var
  k: Integer;
begin
  for k := 0 to High(AF_SETTINGS_ALLOWED) do
    if AfSetGet(Settings, k) <> AfSetGet(Fresh, k) then AfSetPut(Settings, k, AfSetGet(Fresh, k));
  { AF-01: the limits of the file as it is now - a fixed one ends the hold of the cutting }
  Settings.RetTypo := Fresh.RetTypo;
  Settings.RetBad := Fresh.RetBad;
  InterLockedIncrement(SettingsGen);
end;

{ ---------------- what the start read ---------------- }

procedure AfRememberSettingsFile(const Path, Hash: string; Warnings: Integer);
begin
  EnterCriticalSection(WebCS);
  try
    SettingsFilePath := Path;
    SettingsFileHash := Hash;
    SettingsFileWarnings := Warnings;
  finally LeaveCriticalSection(WebCS); end;
end;

procedure AfSettingsFileState(out Path, Hash: string);
begin
  EnterCriticalSection(WebCS);
  try
    Path := SettingsFilePath;
    Hash := SettingsFileHash;
  finally LeaveCriticalSection(WebCS); end;
end;

{ ---------------- for a website: the file as JSON ---------------- }

{ What a website shows and needs for a change (af_web_servers.settings): the hash of the file,
  whether it is the one in use, how many of its lines the parser did not take, the switches of
  [Website] as the file says them ("website") and as this server uses them since its start
  ("website_in_use": a change of [Website] needs a new start), every key it may change with its
  value, whether the file sets it, the default, the range, the class and the floor in use, and
  the other keys only to be shown (no password, no database user and no Steam key: of those only
  whether one is set). }
function AfSettingsJson(const Text: AnsiString; const InUseHash: string): string;
var
  F: TAntiFakeSettings;
  Bad, Unknown, k: Integer;
  IsSet: array of Boolean;
  S, Item: string;
  M: TAfSetMeta;
begin
  LoadSettingsText(Text, F, Bad, Unknown);
  SetLength(IsSet, Length(AF_SETTINGS_ALLOWED));
  AfKeysSet(Text, IsSet);
  S := '';
  for k := 0 to High(AF_SETTINGS_ALLOWED) do
  begin
    M := AF_SETTINGS_ALLOWED[k];
    Item := '{"section": ' + AfJsonStr(M.Section) + ', "key": ' + AfJsonStr(M.Key) + ', "type": ';
    case M.Kind of
      askBool: Item := Item + '"bool"';
      askScope: Item := Item + '"choice", "choices": ["off", "self", "all"]';
    else
      Item := Item + '"int", "min": ' + IntToStr(M.Lo) + ', "max": ' + IntToStr(M.Hi);
    end;
    Item := Item + ', "value": ' + AfJsonStr(AfSetText(k, AfSetGet(F, k))) + ', "set": ' +
      BoolToStr(IsSet[k], 'true', 'false') + ', "def": ' + AfJsonStr(AfSetText(k, M.Def)) + ', "class": ';
    if M.Shared then Item := Item + '"W"' else Item := Item + '"S"';
    { the floor this server holds a request to: the one in use (AF220-07) }
    if M.Floor = AF_FLOOR_DAYS then Item := Item + ', "floor": ' + IntToStr(Settings.WebRetentionFloor)
    else if M.Floor = AF_FLOOR_COUNT then Item := Item + ', "floor": ' + IntToStr(AF_FLOOR_COUNT_MIN);
    Item := Item + '}';
    if S <> '' then S := S + ', ';
    S := S + Item;
  end;
  Result := '{"hash": "' + AfSettingsHash(Text) + '", "active": ' + BoolToStr(SameText(AfSettingsHash(Text), InUseHash),
    'true', 'false') + ', "warnings": ' + IntToStr(Bad + Unknown) + ', "gen": ' + IntToStr(SettingsGen) +
    ', "website": {"WebState": ' + IntToStr(Ord(F.WebState)) + ', "WebSettings": ' + IntToStr(Ord(F.WebSettings)) +
    ', "WebVerdicts": ' + IntToStr(Ord(F.WebVerdicts)) + ', "WebRetentionFloor": ' + IntToStr(F.WebRetentionFloor) +
    '}, "website_in_use": {"WebState": ' + IntToStr(Ord(Settings.WebState)) + ', "WebSettings": ' +
    IntToStr(Ord(Settings.WebSettings)) + ', "WebVerdicts": ' + IntToStr(Ord(Settings.WebVerdicts)) +
    ', "WebRetentionFloor": ' + IntToStr(Settings.WebRetentionFloor) + '}, "keys": [' + S + ']';
  S := '';
  for k := 0 to High(AF_SETTINGS_NEVER) do
  begin
    Item := '{"section": ' + AfJsonStr(AF_SETTINGS_NEVER[k].Section) + ', "key": ' + AfJsonStr(AF_SETTINGS_NEVER[k].Key);
    if AF_SETTINGS_NEVER[k].Secret then
      Item := Item + ', "secret": true, "set": ' + BoolToStr(NeverKeySet(F, AF_SETTINGS_NEVER[k].Key), 'true', 'false')
    else
      Item := Item + ', "value": ' + AfJsonStr(NeverKeyValue(F, AF_SETTINGS_NEVER[k].Key));
    Item := Item + '}';
    if S <> '' then S := S + ', ';
    S := S + Item;
  end;
  Result := Result + ', "readonly": [' + S + ']}';
end;
