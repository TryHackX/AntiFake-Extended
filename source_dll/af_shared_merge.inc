{ ---------------------------------------------------------------------------------------
  AntiFake Extended - Engine = mysql: three versions of one profile, merged (part of
  af_shared.inc).
  --------------------------------------------------------------------------------------- }

{ the entry of a list that holds Key. It is compared where it lies: a copy of every entry it passes
  would make the merge of an account with a few hundred names cost milliseconds, and the merges run
  while the lock of the profiles is held }
function FindOther(const Arr: TBinaryOtherDataArray; const Key: string): Integer;
var
  k, n: Integer;
begin
  n := Length(Key);
  if n <= MAX_STRING_LEN then
    for k := 0 to High(Arr) do
      if (Arr[k].DataLen = n) and ((n = 0) or CompareMem(@Arr[k].DataString[0], @Key[1], n)) then
        Exit(k);
  Result := -1;
end;

function SameUse(const A, B: TBinaryOtherData): Boolean;
begin
  Result := (A.LoginCount = B.LoginCount) and (A.TimePlayed = B.TimePlayed) and
    (A.TimeOnSpectator = B.TimeOnSpectator) and (A.LastUsedDate = B.LastUsedDate);
end;

{ a list of names, Steam accounts, computers or addresses: this server's entries in its own order
  with what the other servers added to their uses, then what the other servers added. What one
  side removed stays removed, unless the other one used it since. }
function SharedMergeList(const Cur, Base, Remote: TBinaryOtherDataArray): TBinaryOtherDataArray;
var
  i, b, r, n, Newest: Integer;
  Key: string;
  E: TBinaryOtherData;
begin
  Result := nil;
  SetLength(Result, Length(Cur) + Length(Remote));
  n := 0;
  for i := 0 to High(Cur) do
  begin
    Key := GetOtherDataString(Cur[i]);
    b := FindOther(Base, Key);
    r := FindOther(Remote, Key);
    if r < 0 then
    begin
      { another server threw it away (its cleanup): gone here too, unless it was used here since }
      if (b >= 0) and SameUse(Cur[i], Base[b]) then Continue;
      E := Cur[i];
    end
    else
    begin
      E := Remote[r];
      if b >= 0 then
      begin
        Inc(E.LoginCount, Cur[i].LoginCount - Base[b].LoginCount);
        Inc(E.TimeOnSpectator, Cur[i].TimeOnSpectator - Base[b].TimeOnSpectator);
        Inc(E.TimePlayed, Cur[i].TimePlayed - Base[b].TimePlayed);
        if Cur[i].IsActive <> Base[b].IsActive then E.IsActive := Cur[i].IsActive;
        if Cur[i].LastUsed <> Base[b].LastUsed then E.LastUsed := Cur[i].LastUsed;
      end
      else
      begin
        { new here and there: the uses of both count }
        Inc(E.LoginCount, Cur[i].LoginCount);
        Inc(E.TimeOnSpectator, Cur[i].TimeOnSpectator);
        Inc(E.TimePlayed, Cur[i].TimePlayed);
        if Cur[i].IsActive <> 0 then E.IsActive := Cur[i].IsActive;
        if Cur[i].LastUsedDate >= E.LastUsedDate then E.LastUsed := Cur[i].LastUsed;
      end;
      if (Cur[i].FirstUsedDate > 0) and ((E.FirstUsedDate <= 0) or (Cur[i].FirstUsedDate < E.FirstUsedDate)) then
        E.FirstUsedDate := Cur[i].FirstUsedDate;
      if Cur[i].LastUsedDate > E.LastUsedDate then E.LastUsedDate := Cur[i].LastUsedDate;
    end;
    Result[n] := E;
    Inc(n);
  end;
  for r := 0 to High(Remote) do
  begin
    Key := GetOtherDataString(Remote[r]);
    if FindOther(Cur, Key) >= 0 then Continue;
    { thrown away here since the last exchange }
    b := FindOther(Base, Key);
    if (b >= 0) and SameUse(Remote[r], Base[b]) then Continue;
    Result[n] := Remote[r];
    Inc(n);
  end;
  SetLength(Result, n);
  { one entry is the one in use: the one used last }
  Newest := -1;
  for i := 0 to n - 1 do
    if Result[i].LastUsed <> 0 then
      if (Newest < 0) or (Result[i].LastUsedDate > Result[Newest].LastUsedDate) then Newest := i;
  for i := 0 to n - 1 do
    if (Result[i].LastUsed <> 0) and (i <> Newest) then Result[i].LastUsed := 0;
end;

function VisitAt(const Arr: TVisitArray; const V: TVisitEntry): Integer;
var
  k: Integer;
begin
  for k := 0 to High(Arr) do
    if (Arr[k].Started = V.Started) and (string(Arr[k].IP) = string(V.IP)) then Exit(k);
  Result := -1;
end;

{ the visits of every server, oldest first; the oldest go when there are too many }
function SharedMergeVisits(const Cur, Base, Remote: TVisitArray): TVisitArray;
var
  i, k, n, j, b: Integer;
  T: TVisitEntry;
begin
  Result := nil;
  SetLength(Result, Length(Cur) + Length(Remote));
  n := 0;
  for i := 0 to High(Cur) do
  begin
    T := Cur[i];
    k := VisitAt(Remote, T);
    if k >= 0 then
    begin
      { a visit both sides went on with (a player who moved to the other server within the
        cooldown): the seconds each side added count, as the play time does - the larger of
        the two lost what the other one added }
      b := VisitAt(Base, T);
      if b >= 0 then
        T.Seconds := Remote[k].Seconds + Max(0, Cur[i].Seconds - Base[b].Seconds)
      else if Remote[k].Seconds > T.Seconds then
        T.Seconds := Remote[k].Seconds;
      { every server that saw it (one before 2.2.0 keeps the bytes it has) }
      T.Servers := T.Servers or Remote[k].Servers;
    end
    else if VisitAt(Base, T) >= 0 then
      Continue;
    Result[n] := T;
    Inc(n);
  end;
  for i := 0 to High(Remote) do
  begin
    if VisitAt(Cur, Remote[i]) >= 0 then Continue;
    if VisitAt(Base, Remote[i]) >= 0 then Continue;
    Result[n] := Remote[i];
    Inc(n);
  end;
  for i := 1 to n - 1 do
  begin
    T := Result[i];
    j := i - 1;
    while (j >= 0) and (Result[j].Started > T.Started) do
    begin
      Result[j + 1] := Result[j];
      Dec(j);
    end;
    Result[j + 1] := T;
  end;
  { VisitKeepCount = 0 is the most an account can hold, not "no limit" (see VisitLimit): the limit
    in effect of every server, nothing under the hard limit while the cutting is held }
  j := VisitLimit;
  if n > j then
  begin
    for i := 0 to j - 1 do
      Result[i] := Result[i + n - j];
    n := j;
  end;
  SetLength(Result, n);
end;

function SameHead(const A, B: TBinaryProfile): Boolean;
begin
  Result := (A.ActiveNameLen = B.ActiveNameLen) and CompareMem(@A.ActiveName, @B.ActiveName, SizeOf(A.ActiveName)) and
    (A.ActiveSteamLen = B.ActiveSteamLen) and CompareMem(@A.ActiveSteam, @B.ActiveSteam, SizeOf(A.ActiveSteam)) and
    (A.ActiveHWIDLen = B.ActiveHWIDLen) and CompareMem(@A.ActiveHWID, @B.ActiveHWID, SizeOf(A.ActiveHWID)) and
    (A.ActiveIPLen = B.ActiveIPLen) and CompareMem(@A.ActiveIP, @B.ActiveIP, SizeOf(A.ActiveIP));
end;

{ Cur := Remote with the changes of Cur since Base on top }
procedure SharedMerge3(var Cur: TProfileData; const Base, Remote: TProfileData);
var
  R: TProfileData;
begin
  R.Profile := Remote.Profile;
  { the name, Steam account, computer and address in use: this server's when they changed here }
  if not SameHead(Cur.Profile, Base.Profile) then
  begin
    R.Profile.ActiveName := Cur.Profile.ActiveName;
    R.Profile.ActiveNameLen := Cur.Profile.ActiveNameLen;
    R.Profile.ActiveSteam := Cur.Profile.ActiveSteam;
    R.Profile.ActiveSteamLen := Cur.Profile.ActiveSteamLen;
    R.Profile.ActiveHWID := Cur.Profile.ActiveHWID;
    R.Profile.ActiveHWIDLen := Cur.Profile.ActiveHWIDLen;
    R.Profile.ActiveIP := Cur.Profile.ActiveIP;
    R.Profile.ActiveIPLen := Cur.Profile.ActiveIPLen;
  end;
  if (Cur.Profile.RegisterTime > 0) and ((R.Profile.RegisterTime <= 0) or (Cur.Profile.RegisterTime < R.Profile.RegisterTime)) then
    R.Profile.RegisterTime := Cur.Profile.RegisterTime;
  if Cur.Profile.LastPlayedTime > R.Profile.LastPlayedTime then
    R.Profile.LastPlayedTime := Cur.Profile.LastPlayedTime;
  R.Profile.TimePlayed := Remote.Profile.TimePlayed + (Cur.Profile.TimePlayed - Base.Profile.TimePlayed);
  R.Profile.TimeOnSpectator := Remote.Profile.TimeOnSpectator + (Cur.Profile.TimeOnSpectator - Base.Profile.TimeOnSpectator);
  R.OtherNames := SharedMergeList(Cur.OtherNames, Base.OtherNames, Remote.OtherNames);
  R.OtherSteams := SharedMergeList(Cur.OtherSteams, Base.OtherSteams, Remote.OtherSteams);
  R.OtherHWIDs := SharedMergeList(Cur.OtherHWIDs, Base.OtherHWIDs, Remote.OtherHWIDs);
  R.OtherIPs := SharedMergeList(Cur.OtherIPs, Base.OtherIPs, Remote.OtherIPs);
  CountOthers(R, R.Profile);
  R.Visits := SharedMergeVisits(Cur.Visits, Base.Visits, Remote.Visits);
  { what Steam says: the newer answer, or this server's when it changed here }
  if (Cur.Steam.Fetched > Remote.Steam.Fetched) or
     ((Cur.Steam.Fetched = Remote.Steam.Fetched) and not CompareMem(@Cur.Steam, @Base.Steam, SizeOf(TSteamInfo))) then
    R.Steam := Cur.Steam
  else
    R.Steam := Remote.Steam;
  { nothing is left of the account - no name, Steam account, computer, address or visit, here or in
    the database (one emptied here: the demo recorder, a rollback of the script) - so it is the
    empty account of the library, like a row afforget empties: the dates, the times and the Steam
    data of the database do not come back into it }
  if (Length(R.OtherNames) = 0) and (Length(R.OtherSteams) = 0) and (Length(R.OtherHWIDs) = 0) and
     (Length(R.OtherIPs) = 0) and (Length(R.Visits) = 0) then
    SharedUnpack('', R);
  Cur := R;
  MarkProfileFirstUsed(Cur);
end;

{ the keys that find an account, for what a profile gained or lost; the caller holds
  ProfilesCritSec }
procedure SharedReindex(Local: Integer; const Old: TProfileData);

  procedure One(L: TStringList; const OldArr, NewArr: TBinaryOtherDataArray; Net: Boolean);
  var
    k: Integer;
    Key: string;
  begin
    if L = nil then Exit;
    for k := 0 to High(OldArr) do
    begin
      Key := GetOtherDataString(OldArr[k]);
      if (Key <> '') and (FindOther(NewArr, Key) < 0) then
      begin
        IndexRemove(L, Key, Local);
        if Net then IndexRemove(Net24Index, Net24Of(Key), Local);
      end;
    end;
    for k := 0 to High(NewArr) do
    begin
      Key := GetOtherDataString(NewArr[k]);
      if (Key <> '') and (FindOther(OldArr, Key) < 0) then
      begin
        IndexAdd(L, Key, Local);
        if Net then IndexAdd(Net24Index, Net24Of(Key), Local);
      end;
    end;
  end;

begin
  One(SteamIndex, Old.OtherSteams, Profiles[Local].OtherSteams, False);
  One(HwidIndex, Old.OtherHWIDs, Profiles[Local].OtherHWIDs, False);
  One(IpIndex, Old.OtherIPs, Profiles[Local].OtherIPs, True);
end;
