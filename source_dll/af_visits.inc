{ ---------------------------------------------------------------------------------------
  AntiFake Extended - the visits: the time range somebody asks for, how one is noted and how many
  are kept.
  --------------------------------------------------------------------------------------- }

{ how sure we are that the player really sits where the address says; the caller holds
  GeoCritSec }
function VisitConfidence(GeoIdx: Integer; out Flags: Byte; out Country, Where: string): Integer;
begin
  Flags := 0;
  Country := '';
  Where := '';
  if GeoIdx < 0 then
  begin
    Flags := VF_UNKNOWN;
    Result := 0;
    Exit;
  end;
  Country := string(GeoCache[GeoIdx].CountryCode);
  Where := string(GeoCache[GeoIdx].Country);
  if string(GeoCache[GeoIdx].City) <> '' then
    Where := Where + ', ' + string(GeoCache[GeoIdx].City);
  Result := 100;
  if GeoCache[GeoIdx].IsProxy = 1 then
  begin
    Flags := Flags or VF_PROXY;
    Dec(Result, 60);
  end;
  if GeoCache[GeoIdx].IsHosting = 1 then
  begin
    Flags := Flags or VF_HOSTING;
    Dec(Result, 50);
  end;
  if GeoCache[GeoIdx].IsMobile = 1 then
  begin
    Flags := Flags or VF_MOBILE;
    Dec(Result, 15);
  end;
  if string(GeoCache[GeoIdx].ReverseDNS) = '' then
    Dec(Result, 5);
  if Result < 0 then Result := 0;
  if Result > 100 then Result := 100;
end;

{ does this visit belong in the answer: inside the time range, and masked or clean when asked }
function VisitWanted(const V: TVisitEntry; FromT, ToT: Double; OnlyMasked, OnlyClean: Boolean): Boolean;
begin
  Result := False;
  if (FromT > 0) and (V.Started < FromT) then Exit;
  { the end is the midnight after the last day and belongs to the next one }
  if (ToT > 0) and (V.Started >= ToT) then Exit;
  if OnlyMasked and ((V.Flags and (VF_PROXY or VF_HOSTING)) = 0) then Exit;
  if OnlyClean and ((V.Flags and (VF_PROXY or VF_HOSTING)) <> 0) then Exit;
  Result := True;
end;

{ One word, in lower case, that speaks of time: "7d", "all", "today", "yesterday", a day
  (2026-09-01) or anything with ".." in it. A word in double quotes is a name and never does. }
function IsTimeWord(const S: string): Boolean;
var
  k, Digits: Integer;
begin
  Result := False;
  if (S = '') or (S[1] = '"') then Exit;
  Digits := 0;
  for k := 1 to Length(S) do
    if S[k] in ['0'..'9'] then Inc(Digits);
  Result := (S = 'all') or (S = 'today') or (S = 'yesterday') or (Pos('..', S) > 0) or
    ((Digits > 0) and (Digits = Length(S) - 1) and (S[Length(S)] = 'd')) or
    ((Digits = 8) and (Length(S) = 10) and (S[5] = '-') and (S[8] = '-'));
end;

{ the last word of a phrase that speaks of time, in lower case: the others are a country, a name
  or a filter }
function LastTimeWord(const Phrase: string): string;
var
  i: Integer;
  S, Word1: string;
begin
  Result := '';
  Word1 := '';
  S := LowerCase(Phrase) + ' ';
  for i := 1 to Length(S) do
    if S[i] = ' ' then
    begin
      if IsTimeWord(Word1) then Result := Word1;
      Word1 := '';
    end
    else Word1 := Word1 + S[i];
end;

{ The time a visit list covers, from its phrase (LastTimeWord): the last days up to now, or one
  day or two with ".." between them, the last one whole. Returns False when the text says nothing
  about time, or says it wrong: then Bad is True, and the commands refuse it before the search. }
function ParseVisitRange(const Phrase: string; out FromT, ToT: Double; out Bad: Boolean): Boolean;
var
  P, Days: Integer;
  A, B: string;
  Day, Day2: TDateTime;

  { a day that does not exist (2026-02-31) is none }
  function DayOf(const S: string; out Value: TDateTime): Boolean;
  var
    Y, M, D: Integer;
  begin
    Value := Date;
    if S = 'yesterday' then Value := Value - 1;
    Result := (S = 'today') or (S = 'yesterday');
    if Result then Exit;
    Y := StrToIntDef(Copy(S, 1, 4), 0);
    M := StrToIntDef(Copy(S, 6, 2), 0);
    D := StrToIntDef(Copy(S, 9, 2), 0);
    Result := (Length(S) = 10) and (Y > 1990) and (Y < 10000) and (M >= 1) and (M <= 12) and
      (D >= 1) and (D <= 31) and TryEncodeDate(Y, M, D, Value);
  end;

begin
  Result := False;
  Bad := False;
  FromT := 0;
  ToT := 0;
  A := LastTimeWord(Phrase);
  if (A = '') or (A = 'all') then Exit;
  P := Pos('..', A);
  if (P = 0) and (A[Length(A)] = 'd') then
  begin
    Days := StrToIntDef(Copy(A, 1, Length(A) - 1), 0);
    Result := Days > 0;
    if Result then FromT := Now - Days;
  end
  else
  begin
    B := A;
    if P > 0 then
    begin
      B := Copy(A, P + 2, Length(A));
      A := Copy(A, 1, P - 1);
    end;
    { the first day not after the second }
    Result := DayOf(A, Day) and DayOf(B, Day2) and (Day <= Day2);
    if Result then
    begin
      FromT := Day;
      ToT := Day2 + 1;
    end;
  end;
  Bad := not Result;
end;

{ the time a visit list covers, for the line that announces it }
function VisitRangeText(FromT, ToT: Double): string;
begin
  if (FromT <= 0) and (ToT <= 0) then Result := 'all the time kept'
  else if ToT <= 0 then Result := 'since ' + FormatDateTime('yyyy-mm-dd hh:nn', FromT)
  else
  begin
    Result := FormatDateTime('yyyy-mm-dd', FromT);
    if ToT - 1 > FromT then Result := Result + '..' + FormatDateTime('yyyy-mm-dd', ToT - 1);
  end;
end;

{ the newest visit of a profile, or -1 }
function NewestVisit(Index: Integer): Integer;
var
  k: Integer;
begin
  Result := -1;
  for k := 0 to High(Profiles[Index].Visits) do
    if (Result < 0) or (Profiles[Index].Visits[k].Started > Profiles[Index].Visits[Result].Started) then
      Result := k;
end;

const
  { the most visits of one account that a file, a journal or an exchange is believed to hold;
    more is a damaged count, not a list }
  MAX_VISITS_READ = 100000;

{ How many visits an account keeps. VisitKeepCount = 0 ("no limit") is the most any account can
  hold: the file, the journal and the exchange of Engine = mysql carry no more than that, and an
  account with more would end the reading of everything after it. It is the limit in effect
  (af_retention.inc), and the most while the cutting is held. }
function VisitLimit: Integer;
begin
  if RetentionHold <> HOLD_NONE then
    Result := MAX_VISITS_HARD
  else
    Result := RetEffective(RET_VISIT_COUNT);
  if (Result <= 0) or (Result > MAX_VISITS_HARD) then Result := MAX_VISITS_HARD;
end;

{ the mark of this server in a visit (TVisitEntry.Servers); 0 for a number over 16 }
function VisitServerBit: Word;
begin
  if (Settings.MysqlServerId >= 1) and (Settings.MysqlServerId <= 16) then
    Result := Word(1 shl (Settings.MysqlServerId - 1))
  else
    Result := 0;
end;

{ keeps the Keep newest visits of V (by their start), in the order they had; for a list read
  from a file or a journal that holds more than an account may keep }
procedure KeepNewestVisits(var V: TVisitArray; Keep: Integer);
var
  Top: array of Double;     { the latest starts, latest first }
  Filled, i, j, Above, TieRoom: Integer;
  Cut: Double;
  R: TVisitArray;
begin
  if (Keep <= 0) or (Length(V) <= Keep) then Exit;
  SetLength(Top, Keep);
  Filled := 0;
  for i := 0 to High(V) do
  begin
    if (Filled = Keep) and (V[i].Started <= Top[Keep - 1]) then Continue;
    if Filled < Keep then Inc(Filled);
    j := Filled - 1;
    while (j > 0) and (Top[j - 1] < V[i].Started) do
    begin
      Top[j] := Top[j - 1];
      Dec(j);
    end;
    Top[j] := V[i].Started;
  end;
  Cut := Top[Keep - 1];
  Above := 0;
  for i := 0 to High(V) do
    if V[i].Started > Cut then Inc(Above);
  { of the visits that started at the cut, the last ones in the list are kept }
  TieRoom := Keep - Above;
  SetLength(R, Keep);
  j := Keep;
  for i := High(V) downto 0 do
    if (V[i].Started > Cut) or ((V[i].Started = Cut) and (TieRoom > 0)) then
    begin
      if V[i].Started = Cut then Dec(TieRoom);
      Dec(j);
      R[j] := V[i];
    end;
  V := R;
end;

{ the caller holds ProfilesCritSec }
procedure TrimVisits(Index: Integer);
var
  k, Oldest, Keep, Days: Integer;
  Limit: Double;
begin
  if RetentionHold = HOLD_NONE then Days := RetEffective(RET_VISIT_DAYS) else Days := 0;
  if Days > 0 then
  begin
    Limit := Now - Days;
    for k := High(Profiles[Index].Visits) downto 0 do
      if Profiles[Index].Visits[k].Started < Limit then
      begin
        for Oldest := k to High(Profiles[Index].Visits) - 1 do
          Profiles[Index].Visits[Oldest] := Profiles[Index].Visits[Oldest + 1];
        SetLength(Profiles[Index].Visits, Length(Profiles[Index].Visits) - 1);
      end;
  end;
  Keep := VisitLimit;
  while Length(Profiles[Index].Visits) > Keep do
  begin
    Oldest := 0;
    for k := 1 to High(Profiles[Index].Visits) do
      if Profiles[Index].Visits[k].Started < Profiles[Index].Visits[Oldest].Started then
        Oldest := k;
    for k := Oldest to High(Profiles[Index].Visits) - 1 do
      Profiles[Index].Visits[k] := Profiles[Index].Visits[k + 1];
    SetLength(Profiles[Index].Visits, Length(Profiles[Index].Visits) - 1);
  end;
end;

{ AddSeconds of play that ended at T, into the visits of an account: on the newest one when it is
  the same address and the play began less than VisitCooldownMinutes after it ended (0: when it
  began on the same day), else as a new visit, which starts AddSeconds before T. So a player who
  joins and leaves in a loop cannot pump the list. The caller holds ProfilesCritSec. }
procedure NoteVisitLocked(Index: Integer; const SName, SHwid, SIP: string; AddSeconds: Integer;
  T: Double; Conf: Integer; Flags: Byte; const Country: string);
var
  k: Integer;
  NewIP, NewHwid: Boolean;
  Began: Double;
begin
      if (SIP = '') and (SName = '') then Exit;
      if (Index < 0) or (Index >= ProfileCount) then Exit;
      SharedTouch(Index);
      Began := T;
      if AddSeconds > 0 then Began := T - AddSeconds / 86400.0;
      k := NewestVisit(Index);
      if (k >= 0) and (string(Profiles[Index].Visits[k].IP) = SIP) and
         (((Settings.VisitCooldownMinutes <= 0) and (Trunc(Profiles[Index].Visits[k].Started) = Trunc(Began))) or
          ((Settings.VisitCooldownMinutes > 0) and
           (Began - (Profiles[Index].Visits[k].Started + Profiles[Index].Visits[k].Seconds / 86400.0) <
            Settings.VisitCooldownMinutes / 1440.0))) then
      begin
        { the same visit goes on, and this server saw it too }
        Inc(Profiles[Index].Visits[k].Seconds, AddSeconds);
        Profiles[Index].Visits[k].Servers := Profiles[Index].Visits[k].Servers or VisitServerBit;
        { nothing is sure about a proxy in a server room either, but its country is known }
        if (Conf > 0) or ((Flags and (VF_PROXY or VF_HOSTING)) <> 0) then
        begin
          Profiles[Index].Visits[k].Confidence := Conf;
          Profiles[Index].Visits[k].Flags := (Profiles[Index].Visits[k].Flags and (VF_NEW_IP or VF_NEW_HWID)) or Flags;
          SetGeoString(Profiles[Index].Visits[k].CountryCode, Country);
        end;
        MarkDirty(Index);
        Exit;
      end;
      { a new visit: is the address or the computer new for this account? }
      NewIP := True;
      for k := 0 to High(Profiles[Index].OtherIPs) do
        if GetOtherDataString(Profiles[Index].OtherIPs[k]) = SIP then
        begin
          NewIP := Profiles[Index].OtherIPs[k].LoginCount <= 1;
          Break;
        end;
      NewHwid := True;
      for k := 0 to High(Profiles[Index].OtherHWIDs) do
        if GetOtherDataString(Profiles[Index].OtherHWIDs[k]) = SHwid then
        begin
          NewHwid := Profiles[Index].OtherHWIDs[k].LoginCount <= 1;
          Break;
        end;
      k := Length(Profiles[Index].Visits);
      SetLength(Profiles[Index].Visits, k + 1);
      FillChar(Profiles[Index].Visits[k], SizeOf(TVisitEntry), 0);
      Profiles[Index].Visits[k].Started := Began;
      Profiles[Index].Visits[k].Seconds := AddSeconds;
      Profiles[Index].Visits[k].Confidence := Conf;
      if NewIP then Flags := Flags or VF_NEW_IP;
      if NewHwid and (SHwid <> '') then Flags := Flags or VF_NEW_HWID;
      Profiles[Index].Visits[k].Flags := Flags;
      Profiles[Index].Visits[k].Servers := VisitServerBit;
      SetGeoString(Profiles[Index].Visits[k].IP, SIP);
      SetKeptString(Profiles[Index].Visits[k].Name, SName);
      SetKeptString(Profiles[Index].Visits[k].Hwid, Copy(SHwid, 1, 15));
      SetGeoString(Profiles[Index].Visits[k].CountryCode, Country);
      TrimVisits(Index);
      MarkDirty(Index);
end;

{ the script calls Add_Time_Sample; this one stays for the scripts before 2.2.1 and the tests }
procedure Visit_Note(Index: Integer; Name, Hwid, IP: PChar; AddSeconds: Integer); cdecl;
var
  GeoIdx, Conf: Integer;
  SIP, SName, SHwid, Country, Where: string;
  Flags: Byte;
begin
  try
    SIP := string(IP);
    SName := string(Name);
    SHwid := string(Hwid);
    if (SIP = '') and (SName = '') then Exit;
    Conf := 0;
    Flags := 0;
    Country := '';
    Where := '';
    if GrabLock(GeoCritSec, 20) then
    try
      GeoIdx := FindGeoIndex(SIP);
      Conf := VisitConfidence(GeoIdx, Flags, Country, Where);
    finally LeaveCriticalSection(GeoCritSec); end;

    if not GrabProfiles(20) then Exit;
    try
      NoteVisitLocked(Index, SName, SHwid, SIP, AddSeconds, Now, Conf, Flags, Country);
    finally UnlockProfiles; end;
  except
    ExportFailed('Visit_Note');
  end;
end;

function Get_Visit_Count(Index: Integer): Integer; cdecl;
begin
  Result := 0;
  LockProfiles;
  try
    if (Index >= 0) and (Index < ProfileCount) then
      Result := Length(Profiles[Index].Visits);
  finally UnlockProfiles; end;
end;
