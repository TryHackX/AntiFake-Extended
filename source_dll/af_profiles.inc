{ ---------------------------------------------------------------------------------------
  AntiFake Extended - the accounts: what is in one, how one is found and what a login writes.
  --------------------------------------------------------------------------------------- }

{ the caller holds ProfilesCritSec }
procedure RebuildProfileIndexes;
var
  i, j: Integer;
  Key: string;
begin
  if (SteamIndex = nil) or (HwidIndex = nil) or (IpIndex = nil) or (Net24Index = nil) then Exit;
  SteamIndex.Sorted := False;
  HwidIndex.Sorted := False;
  IpIndex.Sorted := False;
  Net24Index.Sorted := False;
  SteamIndex.Clear;
  HwidIndex.Clear;
  IpIndex.Clear;
  Net24Index.Clear;
  for i := 0 to ProfileCount - 1 do
  begin
    for j := 0 to Length(Profiles[i].OtherSteams) - 1 do
    begin
      Key := GetOtherDataString(Profiles[i].OtherSteams[j]);
      if Key <> '' then SteamIndex.AddObject(Key, TObject(PtrInt(i)));
    end;
    for j := 0 to Length(Profiles[i].OtherHWIDs) - 1 do
    begin
      Key := GetOtherDataString(Profiles[i].OtherHWIDs[j]);
      if Key <> '' then HwidIndex.AddObject(Key, TObject(PtrInt(i)));
    end;
    for j := 0 to Length(Profiles[i].OtherIPs) - 1 do
    begin
      Key := GetOtherDataString(Profiles[i].OtherIPs[j]);
      if Key <> '' then
      begin
        IpIndex.AddObject(Key, TObject(PtrInt(i)));
        Net24Index.AddObject(Net24Of(Key), TObject(PtrInt(i)));
      end;
    end;
  end;
  SteamIndex.Sorted := True;
  HwidIndex.Sorted := True;
  IpIndex.Sorted := True;
  Net24Index.Sorted := True;
end;

{ nothing is left of this profile: the list skips it and the next new player takes the slot.
  the caller holds ProfilesCritSec }
function ProfileIsEmpty(Index: Integer): Boolean;
begin
  Result := (Index >= 0) and (Index < ProfileCount) and
            (Length(Profiles[Index].OtherNames) = 0) and (Length(Profiles[Index].OtherSteams) = 0) and
            (Length(Profiles[Index].OtherHWIDs) = 0) and (Length(Profiles[Index].OtherIPs) = 0);
end;

{ whether an account other than Index has this address; the caller holds ProfilesCritSec }
function AddressOfOthers(const IP: string; Index: Integer): Boolean;
var
  j: Integer;
begin
  j := IndexFirst(IpIndex, IP);
  while (j >= 0) and (j < IpIndex.Count) and (IpIndex[j] = IP) do
  begin
    if Integer(PtrInt(IpIndex.Objects[j])) <> Index then Exit(True);
    Inc(j);
  end;
  Result := False;
end;

{ the addresses of account Index (P, what it holds or held) that no other one has; the caller
  holds ProfilesCritSec }
procedure OwnAddresses(const P: TProfileData; Index: Integer; Into: TStringList);

  procedure One(const IP: string);
  begin
    if (IP <> '') and not AddressOfOthers(IP, Index) then Into.Add(IP);
  end;

var
  k: Integer;
begin
  for k := 0 to High(P.OtherIPs) do One(GetOtherDataString(P.OtherIPs[k]));
  for k := 0 to High(P.Visits) do One(string(P.Visits[k].IP));
end;

{ The places of addresses nobody has any more go out of the memory, and so out of the file; with
  FromDatabase they go out of the shared database too, with the next exchange. }
procedure ForgetPlaces(Addresses: TStringList; FromDatabase: Boolean);
var
  k, g, P: Integer;
begin
  EnterCriticalSection(GeoCritSec);
  try
    for k := 0 to Addresses.Count - 1 do
    begin
      if FromDatabase and SharedOn then SharedGeoGone.Add(Addresses[k]);
      g := FindGeoIndex(Addresses[k]);
      if g < 0 then Continue;
      IndexRemove(GeoIndex, Addresses[k], g);
      { the last one takes its place }
      Dec(GeoCount);
      if g = GeoCount then Continue;
      GeoCache[g] := GeoCache[GeoCount];
      P := IndexFirst(GeoIndex, string(GeoCache[g].IP));
      if P >= 0 then GeoIndex.Objects[P] := TObject(PtrInt(g));
    end;
  finally LeaveCriticalSection(GeoCritSec); end;
end;

function GetProfileActiveName(Index: Integer): string;
begin
  if (Index >= 0) and (Index < ProfileCount) then
    Result := Copy(Profiles[Index].Profile.ActiveName, 1, Profiles[Index].Profile.ActiveNameLen)
  else Result := '';
end;

procedure SetProfileActiveName(Index: Integer; const Value: string);
begin
  if (Index >= 0) and (Index < ProfileCount) then
    with Profiles[Index].Profile do PutText(ActiveName, ActiveNameLen, MAX_STRING_LEN, Value);
end;

function GetProfileActiveSteam(Index: Integer): string;
begin
  if (Index >= 0) and (Index < ProfileCount) then
    Result := Copy(Profiles[Index].Profile.ActiveSteam, 1, Profiles[Index].Profile.ActiveSteamLen)
  else Result := '';
end;

procedure SetProfileActiveSteam(Index: Integer; const Value: string);
begin
  if (Index >= 0) and (Index < ProfileCount) then
    with Profiles[Index].Profile do PutText(ActiveSteam, ActiveSteamLen, High(ActiveSteam), Value);
end;

function GetProfileActiveHWID(Index: Integer): string;
begin
  if (Index >= 0) and (Index < ProfileCount) then
    Result := Copy(Profiles[Index].Profile.ActiveHWID, 1, Profiles[Index].Profile.ActiveHWIDLen)
  else Result := '';
end;

procedure SetProfileActiveHWID(Index: Integer; const Value: string);
begin
  if (Index >= 0) and (Index < ProfileCount) then
    with Profiles[Index].Profile do PutText(ActiveHWID, ActiveHWIDLen, High(ActiveHWID), Value);
end;

function GetProfileActiveIP(Index: Integer): string;
begin
  if (Index >= 0) and (Index < ProfileCount) then
    Result := Copy(Profiles[Index].Profile.ActiveIP, 1, Profiles[Index].Profile.ActiveIPLen)
  else Result := '';
end;

procedure SetProfileActiveIP(Index: Integer; const Value: string);
begin
  if (Index >= 0) and (Index < ProfileCount) then
    with Profiles[Index].Profile do PutText(ActiveIP, ActiveIPLen, High(ActiveIP), Value);
end;

function ContainsText(const AText, ASubText: string): Boolean;
begin
  Result := Pos(LowerCase(ASubText), LowerCase(AText)) > 0;
end;

procedure QuickSortResults(var Arr: array of TSearchResultItem; Left, Right, SortMethod: Integer);
var I, J: Integer; Pivot, Temp: TSearchResultItem;
  function Compare(const A, B: TSearchResultItem): Integer;
  begin
    case SortMethod of
      SORT_ID_UP: Result := A.SubIndex - B.SubIndex;
      SORT_ID_DOWN: Result := B.SubIndex - A.SubIndex;
      SORT_COUNT_UP: Result := Sign(A.LoginCount - B.LoginCount);
      SORT_COUNT_DOWN: Result := Sign(B.LoginCount - A.LoginCount);
      SORT_TIME_UP: Result := Sign(A.TimePlayed - B.TimePlayed);
      SORT_TIME_DOWN: Result := Sign(B.TimePlayed - A.TimePlayed);
      SORT_LATEST_UP: Result := Sign(A.LastUsedDate - B.LastUsedDate);
      SORT_LATEST_DOWN: Result := Sign(B.LastUsedDate - A.LastUsedDate);
      SORT_FIRST_UP: Result := Sign(A.FirstUsedDate - B.FirstUsedDate);
      SORT_FIRST_DOWN: Result := Sign(B.FirstUsedDate - A.FirstUsedDate);
    else Result := 0;
    end;
  end;
begin
  if Left >= Right then Exit;
  I := Left; J := Right; Pivot := Arr[(Left + Right) div 2];
  repeat
    while Compare(Arr[I], Pivot) < 0 do Inc(I);
    while Compare(Arr[J], Pivot) > 0 do Dec(J);
    if I <= J then begin Temp := Arr[I]; Arr[I] := Arr[J]; Arr[J] := Temp; Inc(I); Dec(J); end;
  until I > J;
  if Left < J then QuickSortResults(Arr, Left, J, SortMethod);
  if I < Right then QuickSortResults(Arr, I, Right, SortMethod);
end;

{ the closest names first (NameRank, kept in Similarity), then the one that played last }
procedure QuickSortByRank(var Arr: array of TSearchResultItem; Left, Right: Integer);
var I, J: Integer; Pivot, Temp: TSearchResultItem;
  function Before(const A, B: TSearchResultItem): Boolean;
  begin
    if A.Similarity <> B.Similarity then Result := A.Similarity < B.Similarity
    else Result := A.LastUsedDate > B.LastUsedDate;
  end;
begin
  if Left >= Right then Exit;
  I := Left; J := Right; Pivot := Arr[(Left + Right) div 2];
  repeat
    while Before(Arr[I], Pivot) do Inc(I);
    while Before(Pivot, Arr[J]) do Dec(J);
    if I <= J then begin Temp := Arr[I]; Arr[I] := Arr[J]; Arr[J] := Temp; Inc(I); Dec(J); end;
  until I > J;
  if Left < J then QuickSortByRank(Arr, Left, J);
  if I < Right then QuickSortByRank(Arr, I, Right);
end;

{ An entry is one the account still uses when it is the one it played with last, or when it was used
  inside the last ActiveDays days. The stored IsActive is 1 for everything ever written, so it
  cannot say that. With ActiveDays = 0 everything counts. }
function EntryIsActive(const E: TBinaryOtherData; NowTime: Double): Boolean;
begin
  Result := (E.LastUsed = 1) or (Settings.ActiveDays <= 0) or
            (NowTime - E.LastUsedDate <= Settings.ActiveDays);
end;

{ the oldest entry of a kind is the one the account started with, and the only one marked as the
  first. The caller holds ProfilesCritSec. }
procedure MarkFirstUsed(var Arr: TBinaryOtherDataArray);
var
  i, Best: Integer;
begin
  Best := -1;
  for i := 0 to Length(Arr) - 1 do
  begin
    Arr[i].FirstUsed := 0;
    if (Best < 0) or (Arr[i].FirstUsedDate < Arr[Best].FirstUsedDate) then Best := i;
  end;
  if Best >= 0 then Arr[Best].FirstUsed := 1;
end;

procedure MarkProfileFirstUsed(var P: TProfileData);
begin
  MarkFirstUsed(P.OtherNames);
  MarkFirstUsed(P.OtherSteams);
  MarkFirstUsed(P.OtherHWIDs);
  MarkFirstUsed(P.OtherIPs);
end;

{ what two accounts have in common }
const
  LINK_COMPUTER = 1;
  LINK_ADDRESS = 2;
  LINK_STEAM = 4;
  LINK_NETWORK = 8;

{ the key a decision is filed under: the smaller number first, so one pair has one place }
function PairKey(A, B: Integer): string;
begin
  if A <= B then Result := IntToStr(A) + ':' + IntToStr(B)
  else Result := IntToStr(B) + ':' + IntToStr(A);
end;

{ the caller holds ProfilesCritSec }
function VerdictOf(A, B: Integer): Integer;
var
  q, k: Integer;
begin
  Result := VERDICT_NONE;
  if VerdictIndex = nil then Exit;
  q := IndexFirst(VerdictIndex, PairKey(A, B));
  if q < 0 then Exit;
  k := Integer(PtrInt(VerdictIndex.Objects[q]));
  if (k >= 0) and (k < VerdictCount) then Result := Verdicts[k].Verdict;
end;

{ Every profile that shares a computer, a Steam account, an address or a /24 network with this
  one, as a list of profile numbers and what they have in common (the LINK_ bits above added
  together).

  Two limits keep this cheap and keep the answer worth reading. An address or a network that
  more than MultiMaxShared accounts have played from is a public one - a school, a cafe, a
  whole block behind one address - and says nothing about anybody, so it is skipped; a
  computer or a Steam account only when more than MultiMaxSharedPC accounts share it, which is
  there to bound the work. And no more than MultiMaxLinks accounts are collected, because a
  longer list is not read anyway. The caller holds ProfilesCritSec. }
procedure CollectLinks(ProfileIdx: Integer; Links: TStringList);
var
  j, k: Integer;
  Key, Net: string;
  Run, Nets: TStringList;

  { the accounts behind one key, or nothing at all when too many share it }
  procedure Walk(Idx: TStringList; const K: string; Bit, Cap: Integer);
  var
    q, Other, Had, Seen: Integer;
    Slot: string;
  begin
    q := IndexFirst(Idx, K);
    if q < 0 then Exit;
    Run.Clear;
    { Seen counts the accounts, this one too: "more accounts than Cap" is Seen > Cap. The index
      holds a line per address (taking one address out leaves the others), so an account with three
      addresses of a network stands there three times and is counted once }
    Seen := 1;
    while (q >= 0) and (q < Idx.Count) and (Idx[q] = K) do
    begin
      Other := Integer(PtrInt(Idx.Objects[q]));
      Inc(q);
      if (Other < 0) or (Other >= ProfileCount) or (Other = ProfileIdx) then Continue;
      Slot := IntToStr(Other);
      if Run.IndexOf(Slot) >= 0 then Continue;
      Inc(Seen);
      if Seen > Cap then Exit;   { too many to mean anything, or too many to walk }
      Run.Add(Slot);
    end;
    for q := 0 to Run.Count - 1 do
    begin
      Slot := Run[q];
      Had := Links.IndexOf(Slot);
      if Had >= 0 then
        Links.Objects[Had] := TObject(PtrInt(Integer(PtrInt(Links.Objects[Had])) or Bit))
      else
      begin
        { a full list takes no new account, but the ones on it still get this signal: stopping here
          would leave it out for those after a new one, by the order of the index }
        if Links.Count >= Settings.MultiMaxLinks then Continue;
        Links.AddObject(Slot, TObject(PtrInt(Bit)));
      end;
    end;
  end;

begin
  Links.Clear;
  if (ProfileIdx < 0) or (ProfileIdx >= ProfileCount) then Exit;
  Run := TStringList.Create;
  Nets := TStringList.Create;
  try
    for j := 0 to Length(Profiles[ProfileIdx].OtherHWIDs) - 1 do
    begin
      Key := GetOtherDataString(Profiles[ProfileIdx].OtherHWIDs[j]);
      if Key <> '' then Walk(HwidIndex, Key, LINK_COMPUTER, Settings.MultiMaxSharedPC);
    end;
    { one Steam account on two profiles can only happen after a correction, but then it is
      the same person beyond doubt }
    for j := 0 to Length(Profiles[ProfileIdx].OtherSteams) - 1 do
    begin
      Key := GetOtherDataString(Profiles[ProfileIdx].OtherSteams[j]);
      if Key <> '' then Walk(SteamIndex, Key, LINK_STEAM, Settings.MultiMaxSharedPC);
    end;
    if not Settings.MultiByAddress then Exit;
    for k := 0 to Length(Profiles[ProfileIdx].OtherIPs) - 1 do
    begin
      Key := GetOtherDataString(Profiles[ProfileIdx].OtherIPs[k]);
      if Key = '' then Continue;
      Walk(IpIndex, Key, LINK_ADDRESS, Settings.MultiMaxShared);
      { fifty addresses of one network walked that network fifty times }
      Net := Net24Of(Key);
      if Nets.IndexOf(Net) >= 0 then Continue;
      Nets.Add(Net);
      Walk(Net24Index, Net, LINK_NETWORK, Settings.MultiMaxShared);
    end;
    { the same address already says everything the network would }
    for j := 0 to Links.Count - 1 do
    begin
      k := Integer(PtrInt(Links.Objects[j]));
      if (k and LINK_ADDRESS) <> 0 then
        Links.Objects[j] := TObject(PtrInt(k and not LINK_NETWORK));
    end;
  finally
    Nets.Free;
    Run.Free;
  end;
end;

const
  { One list of one account never grows past this. Its length is a 16-bit number in the file, and a
    list that runs past 65535 (a player changing names in a loop for weeks, with NameDays = 0) would
    make every account behind it unreadable. A full list gives up the entry used least recently
    instead. }
  MAX_OTHER_ENTRIES = 10000;

{ the entry of a full list that was used least recently goes, with its places in the indexes;
  the caller holds ProfilesCritSec }
procedure DropLeastUsed(var Arr: TBinaryOtherDataArray; Idx, Net: TStringList; ProfileIdx: Integer);
var
  k, Oldest: Integer;
  Key: string;
begin
  if Length(Arr) = 0 then Exit;
  Oldest := 0;
  for k := 1 to High(Arr) do
    if Arr[k].LastUsedDate < Arr[Oldest].LastUsedDate then Oldest := k;
  Key := GetOtherDataString(Arr[Oldest]);
  if Idx <> nil then IndexRemove(Idx, Key, ProfileIdx);
  if Net <> nil then IndexRemove(Net, Net24Of(Key), ProfileIdx);
  for k := Oldest to High(Arr) - 1 do Arr[k] := Arr[k + 1];
  SetLength(Arr, Length(Arr) - 1);
end;

{ Value was used by an account just now: its entry in the list of the kind, which comes into the list
  when it is new (LoginResult_Flags). The place in the list; the caller holds ProfilesCritSec. }
function UpdateOrAddOther(ProfileIdx, Kind: Integer; const Value: string; IncLoginCount: Boolean): Integer;
var
  List: POtherList;
  Idx, Net: TStringList;
  i: Integer;
  NowTime: Double;
begin
  Result := -1;
  NowTime := Now;
  MarkDirty(ProfileIdx);
  List := OtherListOf(Profiles[ProfileIdx], Kind);
  if List = nil then Exit;
  for i := 0 to High(List^) do
    if GetOtherDataString(List^[i]) = Value then
    begin
      Result := i;
      List^[i].IsActive := 1;
      List^[i].LastUsed := 1;
      if IncLoginCount then Inc(List^[i].LoginCount);
      List^[i].LastUsedDate := NowTime;
    end
    else
      List^[i].LastUsed := 0;
  if Result >= 0 then Exit;

  Idx := OtherIndexOf(Kind);
  if Kind = KIND_IP then Net := Net24Index else Net := nil;
  if Length(List^) >= MAX_OTHER_ENTRIES then DropLeastUsed(List^, Idx, Net, ProfileIdx);
  Result := Length(List^);
  SetLength(List^, Result + 1);
  FillChar(List^[Result], SizeOf(TBinaryOtherData), 0);
  SetOtherDataString(List^[Result], Value);
  List^[Result].IsActive := 1;
  List^[Result].LastUsed := 1;
  List^[Result].LoginCount := 1;
  List^[Result].FirstUsedDate := NowTime;
  List^[Result].LastUsedDate := NowTime;
  MarkFirstUsed(List^);
  CountOthers(Profiles[ProfileIdx], Profiles[ProfileIdx].Profile);
  if Idx <> nil then IndexAdd(Idx, Value, ProfileIdx);
  if Net <> nil then IndexAdd(Net, Net24Of(Value), ProfileIdx);
  { 1 a new name, 2 a Steam id, 4 a computer, 8 an address }
  LoginResult_Flags := LoginResult_Flags or (1 shl Kind);
end;

procedure QuickSortBySimilarity(var Arr: array of TSearchResultItem; Left, Right: Integer);
var
  I, J: Integer;
  Pivot, Temp: TSearchResultItem;

  { the more alike first; of two as alike the lower account number (the same answer whatever order
    the list was read in) }
  function Before(const A, B: TSearchResultItem): Boolean;
  begin
    Result := (A.Similarity > B.Similarity) or
      ((A.Similarity = B.Similarity) and (A.ProfileIndex < B.ProfileIndex));
  end;

begin
  if Left >= Right then Exit;
  I := Left;
  J := Right;
  Pivot := Arr[(Left + Right) div 2];

  repeat
    while Before(Arr[I], Pivot) do Inc(I);
    while Before(Pivot, Arr[J]) do Dec(J);
    if I <= J then begin
      Temp := Arr[I];
      Arr[I] := Arr[J];
      Arr[J] := Temp;
      Inc(I);
      Dec(J);
    end;
  until I > J;

  if Left < J then QuickSortBySimilarity(Arr, Left, J);
  if I < Right then QuickSortBySimilarity(Arr, I, Right);
end;

{ A name reaches us one byte per character - the page the game console draws, or the Polish page a
  Polish client sends - and now and then as UTF-8. Comparing two nicks needs plain letters either
  way: a letter that is lost makes every comparison with the name too low. Where the two pages
  disagree the Polish letter wins: this is a Polish server. }
{ The fuzzy search runs this and SanitizeString over every account there is, so the text is
  written into a string made at its full length once (no letter comes out as two), instead of
  growing one letter at a time. }
function PlainLetters(const S: string): string;
var
  i, Len, CP, Extra, k, n: Integer;
  B: Byte;

  procedure Put(C: Char);
  begin
    Inc(n);
    Result[n] := C;
  end;

begin
  Result := '';
  Len := Length(S);
  SetLength(Result, Len);
  n := 0;
  i := 1;
  while i <= Len do
  begin
    B := Byte(S[i]);
    CP := B;
    Extra := 0;
    { a UTF-8 letter is read as one character, anything else stays the byte it is }
    if (B and $E0) = $C0 then Extra := 1
    else if (B and $F0) = $E0 then Extra := 2
    else if (B and $F8) = $F0 then Extra := 3;
    if (Extra > 0) and (i + Extra <= Len) then
    begin
      case Extra of
        1: CP := B and $1F;
        2: CP := B and $0F;
      else CP := B and $07;
      end;
      for k := 1 to Extra do
      begin
        if (Byte(S[i + k]) and $C0) <> $80 then begin CP := B; Extra := 0; Break; end;
        CP := (CP shl 6) or (Byte(S[i + k]) and $3F);
      end;
    end
    else
      Extra := 0;
    Inc(i, Extra + 1);
    if CP < $80 then
    begin
      Put(Chr(CP));
      Continue;
    end;
    if (CP >= $100) and (CP <= $17F) then
    begin
      Put(LATIN_A_PLAIN[CP - $100 + 1]);
      Continue;
    end;
    case CP of
      $83: Put('f');
      $8A, $9A: Put('s');                          { S caron }
      $8C, $9C: Put('s');                          { S acute on the Polish page }
      $8E, $9E, $8F, $9F: Put('z');                { Z caron, Z acute }
      $A3, $B3: Put('l');                          { L slash }
      $A5, $B9: Put('a');                          { A ogonek }
      $AF, $BF: Put('z');                          { Z dot }
      $C0..$C5, $E0..$E5: Put('a');
      $C6, $E6: Put('c');                          { C acute on the Polish page }
      $C7, $E7: Put('c');
      $C8..$CB, $E8..$EB: Put('e');
      $CC..$CF, $EC..$EF: Put('i');
      $D0, $F0: Put('d');
      $D1, $F1: Put('n');
      $D2..$D6, $D8, $F2..$F6, $F8: Put('o');
      $D9..$DC, $F9..$FC: Put('u');
      $DD, $FD, $FF: Put('y');
      $DE, $FE: Put('t');
      $DF: Put('s');
    end;
  end;
  SetLength(Result, n);
end;

function SanitizeString(S: string): string;
var
  i, n: Integer;
  C: Char;
  Len: Integer;
begin
  S := LowerCase(PlainLetters(S));
  Len := Length(S);
  { never longer than what goes in: made once at that length (see PlainLetters) }
  Result := '';
  SetLength(Result, Len);
  n := 0;
  i := 1;

  while i <= Len do begin
    C := S[i];

    if (C = '^') and (i < Len) then begin
      Inc(i, 2);
      Continue;
    end;

    case C of
      '0': C := 'o';
      '1', '!', '|': C := 'i';
      '3': C := 'e';
      '4', '@': C := 'a';
      '5', '$': C := 's';
      '7': C := 't';
      '8': C := 'b';
      '9': C := 'g';
      '(', ')', '[', ']', '{', '}', '<', '>', '_', '-', '.', '"', '''', '`', '~', ',', ';', ':', '/', '\', '+', '=', '*', '&', '%', '#':
        begin
          Inc(i);
          Continue;
        end;
    end;

    if ((C >= 'a') and (C <= 'z')) or ((C >= '0') and (C <= '9')) or (C = ' ') then
    begin
      Inc(n);
      Result[n] := C;
    end;

    Inc(i);
  end;
  SetLength(Result, n);
end;
