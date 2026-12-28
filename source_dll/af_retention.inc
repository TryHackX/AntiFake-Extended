{ ---------------------------------------------------------------------------------------
  AntiFake Extended - how long data is kept: the limits in effect.

  With Engine = mysql what the cleanup of one server throws away goes on every other server too, so
  a server never cuts by its own settings.ini alone. For each of the seven keys of how long the data
  is kept it takes the value that keeps the most among its own, the ones the other servers of the
  database published (af_web_servers.retention) and the one a website set for all of them
  (af_web_shared): 0 (no limit) wins, else the largest; VisitKeepCount 0 is 200. A server that
  joined the database and published nothing (a version before 2.2.0) stops the cutting of lists and
  visits altogether, until it publishes or is retired, and so does a run that has not read the
  others yet (the hard limit of 200 visits always holds). Without Engine = mysql the own values are
  the ones in effect. The numbers are written by the exchange thread and read anywhere without a
  lock: a reader sees the old or the new one.
  --------------------------------------------------------------------------------------- }

const
  { why nothing is cut now }
  HOLD_NONE = 0;          { the limits in effect apply }
  HOLD_NOT_READ = 1;      { this run has not read the other servers of the database yet }
  HOLD_PEER = 2;          { server RetHoldServer joined the database and published no limits }
  HOLD_BAD_SETTING = 3;   { a limit of settings.ini is empty or no valid number (Settings.RetBad), in every engine }
  HOLD_SETUP = 4;         { it is not known how this server should work (Settings.Setup), in every engine }

type
  TRetValues = array[0..6] of Integer;

var
  { the most the other servers and the website keep, key by key; -1 = nobody else }
  RetPeer: TRetValues = (-1, -1, -1, -1, -1, -1, -1);
  RetPeersRead: Boolean = False;
  RetHoldServer: Integer = 0;
  { the first whole exchange of this run is done - the other servers read, the values a website
    set for all of them put into settings.ini: with Engine = mysql the cleanup waits for it }
  RetFirstRound: Boolean = False;

{ Engine = mysql with a database named, also in a run that started without it (the database did not
  answer and antifake.shared was missing). The account numbers belong to the shared database then: no
  account is emptied by the cleanup and no emptied number is given to somebody else. And what the
  cleanup of one server throws away goes on every other one: the limits of all of them count. }
function SharedEngine: Boolean;
begin
  Result := SharedOn or ((Settings.MysqlEngine = ENGINE_MYSQL) and (Trim(Settings.MysqlHost) <> ''));
end;

{ "AddressDays (AdressDays is not a key), VisitKeepCount": the limits of S whose value in
  settings.ini is not valid }
function RetBadText(const S: TAntiFakeSettings): string;
var
  k: Integer;
begin
  Result := '';
  for k := 0 to High(RET_KEYS) do
    if k in S.RetBad then
    begin
      if Result <> '' then Result := Result + ', ';
      Result := Result + RET_KEYS[k];
      if S.RetTypo[k] <> '' then Result := Result + ' (' + S.RetTypo[k] + ' is not a key)';
    end;
end;

{ Key is one of those }
function RetIsBad(const S: TAntiFakeSettings; const Key: string): Boolean;
var
  k: Integer;
begin
  Result := False;
  for k := 0 to High(RET_KEYS) do
    if SameText(Key, RET_KEYS[k]) and (k in S.RetBad) then Result := True;
end;

function RetentionHold: Integer;
begin
  Result := HOLD_NONE;
  if Settings.Setup <> '' then Exit(HOLD_SETUP);
  { a limit whose value is not valid holds the cutting in every engine (the lists keep their
    most, MAX_VISITS_HARD visits) until settings.ini is fixed }
  if Settings.RetBad <> [] then
  begin
    Result := HOLD_BAD_SETTING;
    Exit;
  end;
  if not SharedEngine then Exit;
  if not RetPeersRead then Result := HOLD_NOT_READ
  else if RetHoldServer <> 0 then Result := HOLD_PEER;
end;

{ of two limits of Key the one that keeps more }
function RetMoreKept(Key, A, B: Integer): Integer;
begin
  if Key = RET_VISIT_COUNT then
  begin
    if (A <= 0) or (A > MAX_VISITS_HARD) then A := MAX_VISITS_HARD;
    if (B <= 0) or (B > MAX_VISITS_HARD) then B := MAX_VISITS_HARD;
    Result := Max(A, B);
  end
  else if (A = 0) or (B = 0) then
    Result := 0
  else
    Result := Max(A, B);
end;

{ the own value of Key, from settings.ini }
function RetOwn(const S: TAntiFakeSettings; Key: Integer): Integer;
begin
  case Key of
    RET_ADDRESS_DAYS: Result := S.AddressDays;
    RET_MAX_ADDRESSES: Result := S.MaxAddresses;
    RET_NAME_DAYS: Result := S.NameDays;
    RET_HWID_DAYS: Result := S.HwidDays;
    RET_VISIT_DAYS: Result := S.VisitKeepDays;
    RET_VISIT_COUNT: Result := S.VisitKeepCount;
    RET_GEO_DAYS: Result := S.GeoKeepDays;
  else
    Result := 0;
  end;
end;

{ the limit of Key in effect here (what RetentionHold allows to cut at all is asked apart) }
function RetEffective(Key: Integer): Integer;
var
  P: Integer;
begin
  Result := RetOwn(Settings, Key);
  if (Key = RET_VISIT_COUNT) and ((Result <= 0) or (Result > MAX_VISITS_HARD)) then Result := MAX_VISITS_HARD;
  if not SharedEngine then Exit;
  P := RetPeer[Key];
  if P >= 0 then Result := RetMoreKept(Key, Result, P);
end;

{ "AddressDays=180;MaxAddresses=50;NameDays=0;HwidDays=0;VisitKeepDays=365;VisitKeepCount=50;
  GeoKeepDays=365": what a server publishes in af_web_servers.retention }
function RetValuesText(const V: TRetValues): string;
var
  k: Integer;
begin
  Result := '';
  for k := 0 to High(RET_KEYS) do
  begin
    if k > 0 then Result := Result + ';';
    Result := Result + RET_KEYS[k] + '=' + IntToStr(V[k]);
  end;
end;

{ the limits this server publishes; one without a valid value counts as no limit, so the other
  servers cut nothing by it either }
function RetOwnValues(const S: TAntiFakeSettings): TRetValues;
var
  k: Integer;
begin
  for k := 0 to High(RET_KEYS) do
    if k in S.RetBad then Result[k] := 0 else Result[k] := RetOwn(S, k);
end;

{ the published text back into numbers; False unless all seven keys are there, each a number
  0 or more }
function RetParse(const Text: string; out V: TRetValues): Boolean;
var
  L: TStringList;
  k, q, Eq, N: Integer;
  Name: string;
  Seen: array[0..6] of Boolean;
begin
  Result := False;
  for k := 0 to High(RET_KEYS) do
  begin
    V[k] := -1;
    Seen[k] := False;
  end;
  if (Text = '') or (Length(Text) > 1000) then Exit;
  L := TStringList.Create;
  try
    L.StrictDelimiter := True;
    L.Delimiter := ';';
    L.DelimitedText := Text;
    for q := 0 to L.Count - 1 do
    begin
      Eq := Pos('=', L[q]);
      if Eq < 2 then Continue;
      Name := Trim(Copy(L[q], 1, Eq - 1));
      if not TryStrToInt(Trim(Copy(L[q], Eq + 1, MaxInt)), N) or (N < 0) then Exit;
      for k := 0 to High(RET_KEYS) do
        if SameText(Name, RET_KEYS[k]) then
        begin
          V[k] := N;
          Seen[k] := True;
        end;
    end;
  finally L.Free; end;
  for k := 0 to High(RET_KEYS) do
    if not Seen[k] then Exit;
  Result := True;
end;

{ the limits in effect, as words for /storage and the state of the server: "addresses 365 d / 200,
  names for ever, computers for ever, visits 365 d / 100, places 365 d" }
function RetEffectiveText: string;

  function Days(D: Integer): string;
  begin
    if D <= 0 then Result := 'for ever' else Result := IntToStr(D) + ' d';
  end;

var
  M: Integer;
begin
  M := RetEffective(RET_MAX_ADDRESSES);
  Result := 'addresses ' + Days(RetEffective(RET_ADDRESS_DAYS));
  if M > 0 then Result := Result + ' / ' + IntToStr(M) else Result := Result + ' / no limit';
  Result := Result + ', names ' + Days(RetEffective(RET_NAME_DAYS)) + ', computers ' + Days(RetEffective(RET_HWID_DAYS)) +
    ', visits ' + Days(RetEffective(RET_VISIT_DAYS)) + ' / ' + IntToStr(RetEffective(RET_VISIT_COUNT)) +
    ', places ' + Days(RetEffective(RET_GEO_DAYS));
end;

{ why nothing is cut now, in words; '' when the limits apply. The website translates a sentence by
  its beginning (af_hold_reason of its antifake.php): a new one has to be added there, and the
  beginnings of these stay as they are. }
function RetHoldText: string;
begin
  case RetentionHold of
    HOLD_SETUP: Result := 'trimming paused: ' + Settings.Setup + ' - nothing is cut until it is fixed and the ' +
      'server starts again';
    HOLD_NOT_READ: Result := 'trimming waits for the first exchange with the shared database in this run';
    HOLD_PEER: Result := 'trimming paused: server ' + IntToStr(RetHoldServer) + ' has not published its limits ' +
      '(AntiFake before 2.2.0, or not started since) - nothing is cut until it does or is retired';
    HOLD_BAD_SETTING: Result := 'trimming paused: settings.ini has no valid value for ' + RetBadText(Settings) +
      ' - nothing is cut until it is fixed and the settings are read again';
  else
    Result := '';
  end;
end;
