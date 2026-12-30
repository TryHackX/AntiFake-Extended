{ ---------------------------------------------------------------------------------------
  AntiFake Extended - the thread that does the searching.
  --------------------------------------------------------------------------------------- }

constructor TSearchThread.Create(const ATask: TSearchTask);
begin
  inherited Create(True);
  FreeOnTerminate := False;
  FTask := ATask;
end;

procedure TSearchThread.Execute;
var
  StartTime: TDateTime;
  i, j, k, c, d: Integer;
  TempResults: array of TSearchResultItem;
  TempCount, MaxIdx: Integer;
  Found: Boolean;
  CheckStr, MatchedStr: string;
  FoundProfiles, TargetNames, TargetSteams, TargetHWIDs, TargetIPs: TStringList;
  KeyLists, KeyIndexes: array[0..2] of TStringList;
  KeyPos, KeyEnd, KeyCap: Integer;
  List: POtherList;
  TaskIsValid: Boolean;
  HasMatch, HasNameMatch: Boolean;
  TempNameCount: Integer;
  CurrentScore, BestScore: Integer;

  CityList, CountryList, CountryCodeList, RegionList, OtherList, ZipList, TimezoneList, IspList, ContinentList, ContinentCodeList, ReverseList: TStringList;
  TempList: TStringList;
  Token, Key, Val: string;
  PosSep: Integer;
  MatchCity, MatchCountry, MatchCountryCode, MatchRegion, MatchOther, MatchZip, MatchTimezone, MatchIsp, MatchMobile, MatchProxy, MatchHosting, MatchContinent, MatchContinentCode, MatchReverse: Boolean;
  AllSeen: Boolean;
  ReqMobile, ReqProxy, ReqHosting: Integer;
  GeoIdx, IdxOfLoc, RiskOfMatch: Integer;
  FromT, ToT: Double;
  RangeBad: Boolean;
  CurrentIP, LocStr: string;
  UniqueIPs, LocCounts: TStringList;
  SigLevel: Integer;
  NowT, FromDate: Double;
  PlayTime: Int64;
  TopLoc: string;
  TopKeys: array of string;
  TopOwners, TopGroup: array of Integer;
  TopN, TopG: Integer;
  MultiLinks: Integer;
  MultiName, MultiMatch: string;
  MultiNames: array of string;
  MultiNamed: array of Boolean;
  MultiRanks: array of Integer;
  MultiRank: Integer;
  MultiRow: TSearchResultItem;
  Subject, Compared: Integer;
  SubjectName: string;
  SubjectHead: TBinaryProfile;
  ForeignRows: TForeignRows;
  ForeignWhy: string;

  { The list of results grows in steps. One record at a time would mean a new block and a copy of
    everything found so far on every hit: the cost of a big search would go up with the square of
    the number of results. }
  procedure Room;
  begin
    if TempCount >= Length(TempResults) then
      SetLength(TempResults, Length(TempResults) * 2 + 64);
  end;

  { account c, which shares S (of the kind Kind) with the target, into the answer; the caller holds
    ProfilesCritSec }
  procedure AddShared(c: Integer; const S: string; Kind: Integer);
  begin
    FoundProfiles.Add(IntToStr(c));
    Room;
    TempResults[TempCount].ProfileIndex := c;
    TempResults[TempCount].DataString := S;
    TempResults[TempCount].MatchType := Kind;
    TempResults[TempCount].ActiveName := GetProfileActiveName(c);
    TempResults[TempCount].TimePlayed := Profiles[c].Profile.TimePlayed;
    Inc(TempCount);
  end;

  function GetRisk(GIdx: Integer): Integer;
  begin
    Result := 0;
    if GIdx < 0 then Exit;
    if GeoCache[GIdx].IsHosting = 1 then Result := 3
    else if GeoCache[GIdx].IsProxy = 1 then Result := 2
    else if GeoCache[GIdx].IsMobile = 1 then Result := 1;
  end;

  { the place of every row by its address (DataString), from the cache only }
  procedure FillPlaces;
  var
    i, c: Integer;
  begin
    EnterCriticalSection(GeoCritSec);
    try
      for i := 0 to TempCount - 1 do
      begin
        c := FindGeoIndex(TempResults[i].DataString);
        if c >= 0 then
        begin
          TempResults[i].Location := string(GeoCache[c].Country);
          if string(GeoCache[c].City) <> '' then
            TempResults[i].Location := TempResults[i].Location + ', ' + string(GeoCache[c].City);
          TempResults[i].RiskLevel := GetRisk(c);
        end
        else if IsLocalAddress(TempResults[i].DataString) then
          TempResults[i].Location := 'Local network'
        else
          TempResults[i].Location := 'Unknown';
      end;
    finally LeaveCriticalSection(GeoCritSec); end;
  end;

  function ParseBoolFlag(V: string): Integer;
  begin
    V := LowerCase(V);
    if (V = 'true') or (V = '1') or (V = 'yes') then Result := 1
    else if (V = 'false') or (V = '0') or (V = 'no') then Result := 0
    else Result := -1;
  end;

begin
  GuardWorkerThread;
  StartTime := Now;
  NowT := StartTime;
  TempCount := 0;
  TempNameCount := 0;
  Compared := 0;
  FromT := 0;
  ToT := 0;
  TopLoc := '';
  MultiNames := nil;
  MultiNamed := nil;
  MultiRanks := nil;
  SetLength(TempResults, 0);

  try
    try
      { inside the try: whatever it meets, the finally below marks the search as done }
      { a time said wrong lists nothing (the commands refuse it before this) }
      ParseVisitRange(FTask.SearchPhrase, FromT, ToT, RangeBad);
      if RangeBad then begin FromT := 1; ToT := 1; end;
      LockProfiles;
      try
        MaxIdx := ProfileCount - 1;
      finally
        UnlockProfiles;
      end;

      case FTask.TaskType of
        TASK_SEARCH:
          begin
            for i := MaxIdx downto 0 do begin
              if Terminated then Break;
              LockProfiles;
              try
                Found := ContainsText(GetProfileActiveName(i), FTask.SearchPhrase);
                if Found then begin
                  Room;
                  TempResults[TempCount].ProfileIndex := i;
                  TempResults[TempCount].DataString := GetProfileActiveName(i);
                  TempResults[TempCount].ActiveName := GetProfileActiveName(i);
                  TempResults[TempCount].NamesCount := Length(Profiles[i].OtherNames);
                  TempResults[TempCount].SteamsCount := Length(Profiles[i].OtherSteams);
                  TempResults[TempCount].HWIDsCount := Length(Profiles[i].OtherHWIDs);
                  TempResults[TempCount].IPsCount := Length(Profiles[i].OtherIPs);
                  TempResults[TempCount].LastUsedDate := Profiles[i].Profile.LastPlayedTime;
                  TempResults[TempCount].FirstUsedDate := Profiles[i].Profile.RegisterTime;
                  TempResults[TempCount].TimePlayed := Profiles[i].Profile.TimePlayed;
                  TempResults[TempCount].Similarity := NameRank(TempResults[TempCount].DataString,
                    LowerCase(Trim(FTask.SearchPhrase)));
                  Inc(TempCount);
                end;
              finally UnlockProfiles; end;
              if (FTask.MaxResults > 0) and (TempCount >= FTask.MaxResults) then Break;
              if (i mod OPTIMIZE_COUNT = 0) then Sleep(1);
            end;
            { the closest names on top: "a" first for a, "up" before "hardkorowy koksu" for u }
            if TempCount > 1 then QuickSortByRank(TempResults, 0, TempCount - 1);
          end;
        TASK_SEARCHID:
          begin
            for i := MaxIdx downto 0 do begin
              if Terminated then Break;
              LockProfiles;
              try
                Found := False;
                MatchedStr := '';
                if FTask.SearchAll then begin
                  d := 0;
                  { of the names that match, the closest one: it is shown, and it is the place of the row }
                  for j := 0 to Length(Profiles[i].OtherNames) - 1 do
                  begin
                    CheckStr := GetOtherDataString(Profiles[i].OtherNames[j]);
                    if not ContainsText(CheckStr, FTask.SearchPhrase) then Continue;
                    c := NameRank(CheckStr, LowerCase(Trim(FTask.SearchPhrase)));
                    if Found and (c >= d) then Continue;
                    Found := True;
                    MatchedStr := CheckStr;
                    d := c;
                  end;
                end else begin
                   MatchedStr := GetProfileActiveName(i);
                   Found := ContainsText(MatchedStr, FTask.SearchPhrase);
                end;
                if Found then begin
                  Room;
                  TempResults[TempCount].ProfileIndex := i;
                  TempResults[TempCount].DataString := MatchedStr;
                  TempResults[TempCount].ActiveName := GetProfileActiveName(i);
                  TempResults[TempCount].NamesCount := Length(Profiles[i].OtherNames);
                  TempResults[TempCount].SteamsCount := Length(Profiles[i].OtherSteams);
                  TempResults[TempCount].HWIDsCount := Length(Profiles[i].OtherHWIDs);
                  TempResults[TempCount].IPsCount := Length(Profiles[i].OtherIPs);
                  TempResults[TempCount].LastUsedDate := Profiles[i].Profile.LastPlayedTime;
                  TempResults[TempCount].TimePlayed := Profiles[i].Profile.TimePlayed;
                  TempResults[TempCount].Similarity := NameRank(MatchedStr, LowerCase(Trim(FTask.SearchPhrase)));
                  Inc(TempCount);
                end;
              finally UnlockProfiles; end;
              if (FTask.MaxResults > 0) and (TempCount >= FTask.MaxResults) then Break;
              if (i mod OPTIMIZE_COUNT = 0) then Sleep(1);
            end;
            if TempCount > 1 then QuickSortByRank(TempResults, 0, TempCount - 1);
          end;
        TASK_PRIVACY, TASK_PRIVACYID:
          begin
            LockProfiles;
            try
              if (FTask.TargetIndex >= 0) and (FTask.TargetIndex < ProfileCount) then begin
                List := OtherListOf(Profiles[FTask.TargetIndex], FTask.Kind);
                if List <> nil then
                  for j := 0 to High(List^) do
                    if (FTask.TaskType = TASK_PRIVACYID) or EntryIsActive(List^[j], NowT) then begin
                      Room;
                      TempResults[TempCount].ProfileIndex := FTask.TargetIndex;
                      TempResults[TempCount].SubIndex := j;
                      TempResults[TempCount].DataString := GetOtherDataString(List^[j]);
                      TempResults[TempCount].LoginCount := List^[j].LoginCount;
                      TempResults[TempCount].TimePlayed := List^[j].TimePlayed;
                      TempResults[TempCount].FirstUsedDate := List^[j].FirstUsedDate;
                      TempResults[TempCount].LastUsedDate := List^[j].LastUsedDate;
                      if FTask.Kind = KIND_IP then begin
                        EnterCriticalSection(GeoCritSec);
                        try
                          TempResults[TempCount].RiskLevel := GetRisk(FindGeoIndex(TempResults[TempCount].DataString));
                        finally LeaveCriticalSection(GeoCritSec); end;
                      end;
                      Inc(TempCount);
                    end;
              end;
            finally
              UnlockProfiles;
            end;
            if TempCount > 1 then QuickSortResults(TempResults, 0, TempCount - 1, FTask.SortMethod);
          end;
        TASK_CHECKP:
          begin
            FoundProfiles := TStringList.Create; FoundProfiles.Sorted := True; FoundProfiles.Duplicates := dupIgnore;
            try
              j := 0;
              while not Terminated do begin
                LockProfiles;
                try
                  List := nil;
                  if (FTask.TargetIndex >= 0) and (FTask.TargetIndex < ProfileCount) then
                    List := OtherListOf(Profiles[FTask.TargetIndex], FTask.Kind);
                  if (List = nil) or (j > High(List^)) then Break;
                  CheckStr := GetOtherDataString(List^[j]);
                finally UnlockProfiles; end;
                Inc(j);
                if CheckStr = '' then Continue;
                Inc(Compared);

                for c := 0 to MaxIdx do begin
                  if (c = FTask.TargetIndex) or Terminated then Continue;
                  if FoundProfiles.IndexOf(IntToStr(c)) >= 0 then Continue;
                  LockProfiles;
                  try
                    List := OtherListOf(Profiles[c], FTask.Kind);
                    for d := 0 to High(List^) do
                      if GetOtherDataString(List^[d]) = CheckStr then begin
                        { the row says what matched and which value it was }
                        AddShared(c, CheckStr, FTask.Kind);
                        Break;
                      end;
                  finally UnlockProfiles; end;
                  if (FTask.MaxResults > 0) and (TempCount >= FTask.MaxResults) then Break;
                end;
                if (FTask.MaxResults > 0) and (TempCount >= FTask.MaxResults) then Break;
              end;
            finally FoundProfiles.Free; end;
          end;
        TASK_VISITS_OF:
          begin
            { who comes from one country: the other way round from the country table.
              "PL" names the country straight away, a longer word is looked for in the names
              the location service gave us, and both end up as a short list of codes. }
            CountryCodeList := TStringList.Create;
            CountryCodeList.Sorted := True;
            CountryCodeList.Duplicates := dupIgnore;
            try
              Token := Trim(FTask.SearchPhrase);
              { the range may follow the country, so only the first word is the country }
              d := Pos(' ', Token);
              if d > 0 then Token := Copy(Token, 1, d - 1);
              if Length(Token) = 2 then
                CountryCodeList.Add(UpperCase(Token))
              else
              begin
                EnterCriticalSection(GeoCritSec);
                try
                  for i := 0 to GeoCount - 1 do
                    if ContainsText(string(GeoCache[i].Country), Token) then
                      CountryCodeList.Add(UpperCase(string(GeoCache[i].CountryCode)));
                finally LeaveCriticalSection(GeoCritSec); end;
              end;
              if CountryCodeList.Count > 0 then
                for i := 0 to MaxIdx do
                begin
                  if Terminated then Break;
                  LockProfiles;
                  try
                    if ProfileIsEmpty(i) then Continue;
                    c := 0;          { visits from there }
                    d := 0;          { seconds }
                    FromDate := 0;   { the last one }
                    for j := 0 to High(Profiles[i].Visits) do
                    begin
                      if not VisitWanted(Profiles[i].Visits[j], FromT, ToT,
                                         FTask.FilterFirst, FTask.FilterLast) then Continue;
                      LocStr := UpperCase(string(Profiles[i].Visits[j].CountryCode));
                      if LocStr = '' then LocStr := '??';
                      if CountryCodeList.IndexOf(LocStr) < 0 then Continue;
                      Inc(c);
                      Inc(d, Profiles[i].Visits[j].Seconds);
                      if Profiles[i].Visits[j].Started > FromDate then
                        FromDate := Profiles[i].Visits[j].Started;
                    end;
                    if c = 0 then Continue;
                    Room;
                    TempResults[TempCount].ProfileIndex := i;
                    TempResults[TempCount].SubIndex := i;
                    TempResults[TempCount].ActiveName := GetProfileActiveName(i);
                    TempResults[TempCount].DataString := GetProfileActiveName(i);
                    TempResults[TempCount].Location := CountryCodeList[0];
                    TempResults[TempCount].LoginCount := c;
                    TempResults[TempCount].TimePlayed := d;
                    TempResults[TempCount].LastUsedDate := FromDate;
                    TempResults[TempCount].FirstUsedDate := Profiles[i].Profile.RegisterTime;
                    Inc(TempCount);
                  finally UnlockProfiles; end;
                  if (i mod OPTIMIZE_COUNT = 0) then Sleep(1);
                end;
            finally CountryCodeList.Free; end;
            if TempCount > 1 then QuickSortResults(TempResults, 0, TempCount - 1, SORT_COUNT_DOWN);
          end;

        TASK_MULTI_TOP:
          begin
            { the computers (Kind 0) or the addresses (Kind 1) that the most accounts have
              played from. A computer with a dozen accounts behind it is the thing the whole
              multi-account check exists for, and it never shows up as one pair. The index is
              copied in one short hold and counted without the lock; only a key with two
              accounts or more takes it again, for the names. }
            TopKeys := nil;
            TopOwners := nil;
            TopGroup := nil;
            TopN := 0;
            if FTask.Kind = 1 then TempList := IpIndex else TempList := HwidIndex;
            { a few thousand entries per hold; a login in between may shift the index by one,
              which repeats or skips an entry at the edge - nothing for a top list }
            i := 0;
            while (TempList <> nil) and not Terminated do
            begin
              LockProfiles;
              try
                j := TempList.Count;
                if i >= j then Break;
                if j > i + 8192 then j := i + 8192;
                if TopN + (j - i) > Length(TopKeys) then
                begin
                  SetLength(TopKeys, TopN + (j - i) + TempList.Count div 4 + 64);
                  SetLength(TopOwners, Length(TopKeys));
                end;
                for c := i to j - 1 do
                begin
                  TopKeys[TopN] := TempList[c];
                  TopOwners[TopN] := Integer(PtrInt(TempList.Objects[c]));
                  Inc(TopN);
                end;
                i := j;
              finally UnlockProfiles; end;
            end;
            i := 0;
            while i < TopN do
            begin
              if Terminated then Break;
              Key := TopKeys[i];
              TopG := 0;
              j := i;
              while (j < TopN) and (TopKeys[j] = Key) do
              begin
                c := TopOwners[j];
                Found := False;
                for d := 0 to TopG - 1 do
                  if TopGroup[d] = c then begin Found := True; Break; end;
                if not Found then
                begin
                  if TopG >= Length(TopGroup) then SetLength(TopGroup, TopG * 2 + 8);
                  TopGroup[TopG] := c;
                  Inc(TopG);
                end;
                Inc(j);
              end;
              if TopG >= 2 then
              begin
                { the lowest account number first }
                for c := 1 to TopG - 1 do
                  for d := c downto 1 do
                    if TopGroup[d] < TopGroup[d - 1] then
                    begin
                      k := TopGroup[d];
                      TopGroup[d] := TopGroup[d - 1];
                      TopGroup[d - 1] := k;
                    end
                    else Break;
                LockProfiles;
                try
                  k := 0;
                  for c := 0 to TopG - 1 do
                    if (TopGroup[c] >= 0) and (TopGroup[c] < ProfileCount) then
                      if not ProfileIsEmpty(TopGroup[c]) then
                      begin
                        TopGroup[k] := TopGroup[c];
                        Inc(k);
                      end;
                  if k >= 2 then
                  begin
                    Room;
                    TempResults[TempCount].DataString := Key;
                    TempResults[TempCount].ProfileIndex := TopGroup[0];
                    TempResults[TempCount].SubIndex := k;
                    TempResults[TempCount].LoginCount := k;
                    TempResults[TempCount].ActiveName := GetProfileActiveName(TopGroup[0]);
                    LocStr := '';
                    for c := 0 to k - 1 do
                    begin
                      if c >= 4 then begin LocStr := LocStr + ', ...'; Break; end;
                      if LocStr <> '' then LocStr := LocStr + ', ';
                      LocStr := LocStr + GetProfileActiveName(TopGroup[c]);
                    end;
                    TempResults[TempCount].Location := LocStr;
                    TempResults[TempCount].MatchType := FTask.Kind;
                    Inc(TempCount);
                  end;
                finally UnlockProfiles; end;
              end;
              i := j;
            end;
            TopKeys := nil;
            TopOwners := nil;
            TopGroup := nil;
            if TempCount > 1 then QuickSortResults(TempResults, 0, TempCount - 1, SORT_COUNT_DOWN);
          end;

        TASK_MULTI:
          begin
            { one row per account that shares a computer or an address with another one:
              the number of accounts it is tied to, and what ties them }
            FoundProfiles := TStringList.Create;
            try
              for i := 0 to MaxIdx do
              begin
                if Terminated then Break;
                { the links, the names and the numbers of the row are taken under the lock; the
                  names are compared without it - an account on a computer shared by a hundred
                  others means a hundred name comparisons, and every join would wait for them }
                MultiLinks := 0;
                LockProfiles;
                try
                  if not ProfileIsEmpty(i) then
                  begin
                    CollectLinks(i, FoundProfiles);
                    if FoundProfiles.Count >= Settings.MultiMinLinks then
                    begin
                      MultiLinks := FoundProfiles.Count;
                      MultiName := GetProfileActiveName(i);
                      if Length(MultiNames) < MultiLinks then
                      begin
                        SetLength(MultiNames, MultiLinks + 16);
                        SetLength(MultiNamed, MultiLinks + 16);
                        SetLength(MultiRanks, MultiLinks + 16);
                      end;
                      for j := 0 to MultiLinks - 1 do
                      begin
                        k := StrToIntDef(FoundProfiles[j], -1);
                        MultiNamed[j] := (k >= 0) and (k < ProfileCount);
                        if MultiNamed[j] then MultiNames[j] := GetProfileActiveName(k) else MultiNames[j] := '';
                        { "strong" puts a pair an admin has judged behind the others, as the
                          notice at a join leaves it out }
                        MultiRanks[j] := 0;
                        if FTask.Kind = 1 then
                          if VerdictOf(i, k) = VERDICT_NONE then MultiRanks[j] := 1;
                      end;
                      MultiRow.TimePlayed := Profiles[i].Profile.TimePlayed;
                      MultiRow.LastUsedDate := Profiles[i].Profile.LastPlayedTime;
                      MultiRow.FirstUsedDate := Profiles[i].Profile.RegisterTime;
                      MultiRow.NamesCount := Length(Profiles[i].OtherNames);
                      MultiRow.SteamsCount := Length(Profiles[i].OtherSteams);
                      MultiRow.HWIDsCount := Length(Profiles[i].OtherHWIDs);
                      MultiRow.IPsCount := Length(Profiles[i].OtherIPs);
                    end;
                  end;
                finally UnlockProfiles; end;
                if MultiLinks = 0 then Continue;
                c := 0;
                d := 0;
                MultiRank := -1;
                SigLevel := 0;
                MultiMatch := '';
                for j := 0 to MultiLinks - 1 do
                begin
                  c := c or Integer(PtrInt(FoundProfiles.Objects[j]));
                  { the row carries the closest of the accounts it is tied to }
                  k := LinkScoreOf(MultiName, MultiNames[j], MultiNamed[j],
                                   Integer(PtrInt(FoundProfiles.Objects[j])), LocStr, TempNameCount);
                  { "strong" asks only for the pairs worth telling an admin about: enough
                    points and enough signals that agree }
                  if FTask.Kind = 1 then
                    if (k < Settings.MultiReportScore) or (TempNameCount < Settings.MultiMinSignals) then Continue;
                  if (MultiRanks[j] > MultiRank) or ((MultiRanks[j] = MultiRank) and (k > d)) then
                  begin
                    MultiRank := MultiRanks[j];
                    d := k;
                    SigLevel := TempNameCount;
                    CheckStr := LocStr;
                    MatchedStr := FoundProfiles[j];
                    MultiMatch := MultiNames[j];
                  end;
                end;
                if MultiRank < 0 then Continue;
                Room;
                TempResults[TempCount].ProfileIndex := i;
                TempResults[TempCount].ActiveName := MultiName;
                TempResults[TempCount].LoginCount := MultiLinks;
                TempResults[TempCount].MatchType := c;
                TempResults[TempCount].Similarity := d;
                TempResults[TempCount].RiskLevel := SigLevel;
                TempResults[TempCount].DataString := CheckStr;
                TempResults[TempCount].SubIndex := StrToIntDef(MatchedStr, -1);
                TempResults[TempCount].Location := MultiMatch;
                TempResults[TempCount].TimePlayed := MultiRow.TimePlayed;
                TempResults[TempCount].LastUsedDate := MultiRow.LastUsedDate;
                TempResults[TempCount].FirstUsedDate := MultiRow.FirstUsedDate;
                TempResults[TempCount].NamesCount := MultiRow.NamesCount;
                TempResults[TempCount].SteamsCount := MultiRow.SteamsCount;
                TempResults[TempCount].HWIDsCount := MultiRow.HWIDsCount;
                TempResults[TempCount].IPsCount := MultiRow.IPsCount;
                Inc(TempCount);
                if (i mod OPTIMIZE_COUNT = 0) then Sleep(1);
              end;
            finally FoundProfiles.Free; end;
            { the rows stand by the number of the account already; their SubIndex, by which every
              other list is sorted there, is the closest account }
            if TempCount > 1 then
              case FTask.SortMethod of
                SORT_CLOSEST: QuickSortBySimilarity(TempResults, 0, TempCount - 1);
                SORT_ID_UP: ;
                SORT_ID_DOWN:
                  for i := 0 to TempCount div 2 - 1 do
                  begin
                    MultiRow := TempResults[i];
                    TempResults[i] := TempResults[TempCount - 1 - i];
                    TempResults[TempCount - 1 - i] := MultiRow;
                  end;
              else
                QuickSortResults(TempResults, 0, TempCount - 1, FTask.SortMethod);
              end;
          end;
        TASK_CHECKD:
          begin
            FoundProfiles := TStringList.Create; FoundProfiles.Sorted := True; FoundProfiles.Duplicates := dupIgnore;
            AllSeen := ViewerAdmin[FTask.PlayerID];
            try
              for i := 0 to MaxIdx do begin
                if Terminated then Break;
                LockProfiles;
                try
                  Found := False;
                  MatchedStr := '';
                  List := OtherListOf(Profiles[i], FTask.Kind);
                  if List <> nil then
                    for j := 0 to High(List^) do begin
                      if FTask.FilterFirst and (List^[j].FirstUsed <> 1) then Continue;
                      if FTask.FilterLast and (List^[j].LastUsed <> 1) then Continue;
                      MatchedStr := GetOtherDataString(List^[j]);
                      { an address is compared as the asker is shown it, or a player could find the
                        hidden numbers digit by digit }
                      if (FTask.Kind <> KIND_IP) or AllSeen or (i = FTask.TargetIndex) then CheckStr := MatchedStr
                      else CheckStr := MaskedAddress(MatchedStr);
                      { a part is enough for a name and an address }
                      if FTask.ComparePartial and (FTask.Kind in [KIND_NAME, KIND_IP]) then
                        Found := ContainsText(CheckStr, FTask.SearchPhrase)
                      else if FTask.Kind = KIND_NAME then Found := LowerCase(CheckStr) = LowerCase(FTask.SearchPhrase)
                      else Found := CheckStr = FTask.SearchPhrase;
                      if Found then Break;
                    end;

                  { the value that matched, of the kind asked for (a part of a name or an address
                    finds whole ones) }
                  if Found and (FoundProfiles.IndexOf(IntToStr(i)) < 0) then begin
                    FoundProfiles.Add(IntToStr(i)); Room;
                    TempResults[TempCount].ProfileIndex := i;
                    TempResults[TempCount].DataString := MatchedStr;
                    TempResults[TempCount].MatchType := FTask.Kind;
                    TempResults[TempCount].ActiveName := GetProfileActiveName(i);
                    TempResults[TempCount].TimePlayed := Profiles[i].Profile.TimePlayed;
                    Inc(TempCount);
                  end;
                finally UnlockProfiles; end;

                if (FTask.MaxResults > 0) and (TempCount >= FTask.MaxResults) then Break;
                if (i mod OPTIMIZE_COUNT = 0) then Sleep(1);
              end;
            finally FoundProfiles.Free; end;
          end;
        TASK_STATUSA:
          begin
            TaskIsValid := False;
            LockProfiles;
            try
              if (FTask.TargetIndex >= 0) and (FTask.TargetIndex < ProfileCount) then TaskIsValid := True;
            finally UnlockProfiles; end;

            if TaskIsValid then begin
                TargetSteams := TStringList.Create; TargetSteams.Sorted := True; TargetSteams.Duplicates := dupIgnore;
                TargetHWIDs := TStringList.Create; TargetHWIDs.Sorted := True; TargetHWIDs.Duplicates := dupIgnore;
                TargetIPs := TStringList.Create; TargetIPs.Sorted := True; TargetIPs.Duplicates := dupIgnore;
                TargetNames := TStringList.Create; TargetNames.Sorted := True; TargetNames.Duplicates := dupIgnore;
                FoundProfiles := TStringList.Create; FoundProfiles.Sorted := True; FoundProfiles.Duplicates := dupIgnore;

                try
                   LockProfiles;
                   try
                      for j := 0 to Length(Profiles[FTask.TargetIndex].OtherNames) - 1 do TargetNames.Add(GetOtherDataString(Profiles[FTask.TargetIndex].OtherNames[j]));
                      for j := 0 to Length(Profiles[FTask.TargetIndex].OtherSteams) - 1 do TargetSteams.Add(GetOtherDataString(Profiles[FTask.TargetIndex].OtherSteams[j]));
                      for j := 0 to Length(Profiles[FTask.TargetIndex].OtherHWIDs) - 1 do TargetHWIDs.Add(GetOtherDataString(Profiles[FTask.TargetIndex].OtherHWIDs[j]));
                      for j := 0 to Length(Profiles[FTask.TargetIndex].OtherIPs) - 1 do TargetIPs.Add(GetOtherDataString(Profiles[FTask.TargetIndex].OtherIPs[j]));
                   finally UnlockProfiles; end;

                   if FTask.Kind = STATUS_TIES_KEYS then
                   begin
                      { a player: the accounts behind the Steam accounts, computers and addresses of
                        this one come from the indexes, and names are not compared - the work of
                        one account instead of a walk through all of them }
                      KeyLists[0] := TargetSteams; KeyIndexes[0] := SteamIndex;
                      KeyLists[1] := TargetHWIDs; KeyIndexes[1] := HwidIndex;
                      KeyLists[2] := TargetIPs; KeyIndexes[2] := IpIndex;
                      LockProfiles;
                      try
                         for k := 0 to 2 do
                         begin
                            { what /multi leaves out, this list does too (CollectLinks): addresses
                              only with MultiAccountByAddress, and a key more accounts share than
                              the limit - a school, a cafe - says nothing about anybody; it named
                              strangers to a player with PlayerMulti = self }
                            if (k = 2) and not Settings.MultiByAddress then Continue;
                            if k = 2 then KeyCap := Settings.MultiMaxShared else KeyCap := Settings.MultiMaxSharedPC;
                            for j := 0 to KeyLists[k].Count - 1 do
                            begin
                               KeyPos := IndexFirst(KeyIndexes[k], KeyLists[k][j]);
                               if KeyPos < 0 then Continue;
                               KeyEnd := KeyPos;
                               while (KeyEnd < KeyIndexes[k].Count) and (KeyIndexes[k][KeyEnd] = KeyLists[k][j]) do
                                  Inc(KeyEnd);
                               if KeyEnd - KeyPos > KeyCap then Continue;
                               while KeyPos < KeyEnd do
                               begin
                                  c := Integer(PtrInt(KeyIndexes[k].Objects[KeyPos]));
                                  if (c >= 0) and (c < ProfileCount) and (c <> FTask.TargetIndex) then
                                     FoundProfiles.Add(Format('%.9d', [c]));
                                  Inc(KeyPos);
                               end;
                            end;
                         end;
                         { FoundProfiles is sorted: the accounts come in their order, as in the walk }
                         for j := 0 to FoundProfiles.Count - 1 do
                         begin
                            c := StrToInt(FoundProfiles[j]);
                            Room;
                            TempResults[TempCount].ProfileIndex := c;
                            TempResults[TempCount].ActiveName := GetProfileActiveName(c);
                            TempResults[TempCount].DataString := GetProfileActiveName(c);
                            TempResults[TempCount].TimePlayed := Profiles[c].Profile.TimePlayed;
                            TempResults[TempCount].MatchType := 1;
                            Inc(TempCount);
                         end;
                      finally UnlockProfiles; end;
                   end;

                   if FTask.Kind = STATUS_TIES_ALL then
                   for c := 0 to MaxIdx do begin
                      if c = FTask.TargetIndex then Continue;
                      if Terminated then Break;

                      HasMatch := False;
                      HasNameMatch := False;

                      LockProfiles;
                      try
                         if not HasMatch then for d := 0 to Length(Profiles[c].OtherSteams) - 1 do if TargetSteams.IndexOf(GetOtherDataString(Profiles[c].OtherSteams[d])) >= 0 then begin HasMatch := True; Break; end;
                         if not HasMatch then for d := 0 to Length(Profiles[c].OtherHWIDs) - 1 do if TargetHWIDs.IndexOf(GetOtherDataString(Profiles[c].OtherHWIDs[d])) >= 0 then begin HasMatch := True; Break; end;
                         if not HasMatch then for d := 0 to Length(Profiles[c].OtherIPs) - 1 do if TargetIPs.IndexOf(GetOtherDataString(Profiles[c].OtherIPs[d])) >= 0 then begin HasMatch := True; Break; end;

                         if not HasMatch then begin
                            for d := 0 to Length(Profiles[c].OtherNames) - 1 do
                               if TargetNames.IndexOf(GetOtherDataString(Profiles[c].OtherNames[d])) >= 0 then begin HasNameMatch := True; Break; end;
                         end;

                         if HasMatch or HasNameMatch then begin
                             Room;
                             TempResults[TempCount].ProfileIndex := c;
                             TempResults[TempCount].ActiveName := GetProfileActiveName(c);
                             TempResults[TempCount].DataString := GetProfileActiveName(c);
                             TempResults[TempCount].TimePlayed := Profiles[c].Profile.TimePlayed;

                             if HasMatch then
                                TempResults[TempCount].MatchType := 1
                             else
                                TempResults[TempCount].MatchType := 2;

                             Inc(TempCount);
                         end;
                      finally UnlockProfiles; end;

                      if (c mod OPTIMIZE_COUNT = 0) then Sleep(1);
                   end;

                   LocCounts := TStringList.Create;
                   try
                      LockProfiles;
                      try
                         for j := 0 to Length(Profiles[FTask.TargetIndex].OtherIPs) - 1 do begin
                            CheckStr := GetOtherDataString(Profiles[FTask.TargetIndex].OtherIPs[j]);
                            EnterCriticalSection(GeoCritSec);
                            try
                               c := FindGeoIndex(CheckStr);
                               if c <> -1 then LocStr := PlaceText(GeoCache[c]) else LocStr := '';
                            finally LeaveCriticalSection(GeoCritSec); end;

                            if LocStr <> '' then begin
                               IdxOfLoc := LocCounts.IndexOf(LocStr);
                               if IdxOfLoc >= 0 then
                                  LocCounts.Objects[IdxOfLoc] := TObject(PtrInt(LocCounts.Objects[IdxOfLoc]) + 1)
                               else
                                  LocCounts.AddObject(LocStr, TObject(1));
                            end;
                         end;
                      finally UnlockProfiles; end;

                      TopLoc := '';
                      for k := 1 to 3 do begin
                         BestScore := 0;
                         GeoIdx := -1;
                         for d := 0 to LocCounts.Count - 1 do begin
                            if PtrInt(LocCounts.Objects[d]) > BestScore then begin
                               BestScore := PtrInt(LocCounts.Objects[d]);
                               GeoIdx := d;
                            end;
                         end;

                         if GeoIdx <> -1 then begin
                            if k > 1 then TopLoc := TopLoc + ' | ';
                            TopLoc := TopLoc + IntToStr(k) + '. ' + LocCounts[GeoIdx] + ' (' + IntToStr(BestScore) + ')';
                            LocCounts.Objects[GeoIdx] := TObject(-1);
                         end;
                      end;
                   finally LocCounts.Free; end;

                finally
                   TargetSteams.Free; TargetHWIDs.Free; TargetIPs.Free; FoundProfiles.Free; TargetNames.Free;
                end;
            end;
          end;
        TASK_VISITS:
          begin
            { The visits of one account, or the newest visits of the whole server (/lastvisits).
              For the server only the newest MaxResults stay: the list is cut back whenever it
              grows to four times that, so a big database is never held in memory whole. }
            for i := 0 to MaxIdx do
            begin
              if Terminated then Break;
              if (FTask.TargetIndex >= 0) and (i <> FTask.TargetIndex) then Continue;
              LockProfiles;
              try
                for j := 0 to High(Profiles[i].Visits) do
                begin
                  if not VisitWanted(Profiles[i].Visits[j], FromT, ToT, FTask.FilterFirst, FTask.FilterLast) then Continue;
                  Room;
                  TempResults[TempCount].ProfileIndex := i;
                  TempResults[TempCount].SubIndex := j;
                  TempResults[TempCount].ActiveName := string(Profiles[i].Visits[j].Name);
                  TempResults[TempCount].DataString := string(Profiles[i].Visits[j].IP);
                  TempResults[TempCount].FirstUsedDate := Profiles[i].Visits[j].Started;
                  TempResults[TempCount].LastUsedDate := Profiles[i].Visits[j].Started;
                  TempResults[TempCount].TimePlayed := Profiles[i].Visits[j].Seconds;
                  TempResults[TempCount].LoginCount := 1;
                  TempResults[TempCount].Similarity := Profiles[i].Visits[j].Confidence;
                  TempResults[TempCount].MatchType := Profiles[i].Visits[j].Flags;
                  TempResults[TempCount].RiskLevel := 0;
                  TempResults[TempCount].Location := '';
                  Inc(TempCount);
                end;
              finally UnlockProfiles; end;
              if (FTask.MaxResults > 0) and (TempCount >= FTask.MaxResults * 4) then
              begin
                QuickSortResults(TempResults, 0, TempCount - 1, SORT_LATEST_DOWN);
                TempCount := FTask.MaxResults;
              end;
              if (i mod OPTIMIZE_COUNT = 0) then Sleep(1);
            end;
            if TempCount > 1 then QuickSortResults(TempResults, 0, TempCount - 1, SORT_LATEST_DOWN);
            if (FTask.MaxResults > 0) and (TempCount > FTask.MaxResults) then TempCount := FTask.MaxResults;
            { the newest are chosen above (the last N of /lastvisits); they are shown in the order
              asked for (sort:time) }
            if (TempCount > 1) and (FTask.SortMethod <> SORT_LATEST_DOWN) then
              QuickSortResults(TempResults, 0, TempCount - 1, FTask.SortMethod);
            FillPlaces;
          end;

        TASK_UNIQUE_VISITS:
          if FTask.Kind = 2 then
          begin
            { /lastvisitors: one row per account - how often and how long it came, and its last
              visit (the address and how sure the place is are those of that visit) }
            for i := 0 to MaxIdx do
            begin
              if Terminated then Break;
              LockProfiles;
              try
                d := -1;
                for j := 0 to High(Profiles[i].Visits) do
                begin
                  if not VisitWanted(Profiles[i].Visits[j], FromT, ToT, FTask.FilterFirst, FTask.FilterLast) then Continue;
                  if d < 0 then
                  begin
                    Room;
                    d := TempCount;
                    Inc(TempCount);
                    TempResults[d].ProfileIndex := i;
                    TempResults[d].SubIndex := d;
                    TempResults[d].ActiveName := GetProfileActiveName(i);
                    TempResults[d].DataString := '';
                    TempResults[d].LoginCount := 0;
                    TempResults[d].TimePlayed := 0;
                    TempResults[d].FirstUsedDate := Profiles[i].Visits[j].Started;
                    TempResults[d].LastUsedDate := -1;
                    TempResults[d].Similarity := 0;
                    TempResults[d].MatchType := 0;
                    TempResults[d].RiskLevel := 0;
                    TempResults[d].Location := '';
                  end;
                  Inc(TempResults[d].LoginCount);
                  Inc(TempResults[d].TimePlayed, Profiles[i].Visits[j].Seconds);
                  if Profiles[i].Visits[j].Started < TempResults[d].FirstUsedDate then
                    TempResults[d].FirstUsedDate := Profiles[i].Visits[j].Started;
                  if Profiles[i].Visits[j].Started >= TempResults[d].LastUsedDate then
                  begin
                    TempResults[d].LastUsedDate := Profiles[i].Visits[j].Started;
                    TempResults[d].DataString := string(Profiles[i].Visits[j].IP);
                    TempResults[d].Similarity := Profiles[i].Visits[j].Confidence;
                  end;
                  TempResults[d].MatchType := TempResults[d].MatchType or Profiles[i].Visits[j].Flags;
                end;
              finally UnlockProfiles; end;
              if (i mod OPTIMIZE_COUNT = 0) then Sleep(1);
            end;
            if TempCount > 1 then QuickSortResults(TempResults, 0, TempCount - 1, FTask.SortMethod);
            if (FTask.MaxResults > 0) and (TempCount > FTask.MaxResults) then TempCount := FTask.MaxResults;
            FillPlaces;
          end
          else
          begin
            { one row per address (Kind 0) or per country (Kind 1) }
            UniqueIPs := TStringList.Create;
            UniqueIPs.Sorted := True;
            UniqueIPs.Duplicates := dupIgnore;
            try
              for i := 0 to MaxIdx do
              begin
                if Terminated then Break;
                if (FTask.TargetIndex >= 0) and (i <> FTask.TargetIndex) then Continue;
                LockProfiles;
                try
                  for j := 0 to High(Profiles[i].Visits) do
                  begin
                    if not VisitWanted(Profiles[i].Visits[j], FromT, ToT, FTask.FilterFirst, FTask.FilterLast) then Continue;
                    if FTask.Kind = 1 then
                      CurrentIP := string(Profiles[i].Visits[j].CountryCode)
                    else
                      CurrentIP := string(Profiles[i].Visits[j].IP);
                    if CurrentIP = '' then CurrentIP := '??';
                    d := UniqueIPs.IndexOf(CurrentIP);
                    if d < 0 then
                    begin
                      Room;
                      TempResults[TempCount].ProfileIndex := i;
                      TempResults[TempCount].SubIndex := TempCount;
                      TempResults[TempCount].DataString := CurrentIP;
                      TempResults[TempCount].ActiveName := GetProfileActiveName(i);
                      TempResults[TempCount].LoginCount := 1;
                      TempResults[TempCount].TimePlayed := Profiles[i].Visits[j].Seconds;
                      TempResults[TempCount].FirstUsedDate := Profiles[i].Visits[j].Started;
                      TempResults[TempCount].LastUsedDate := Profiles[i].Visits[j].Started;
                      TempResults[TempCount].Similarity := Profiles[i].Visits[j].Confidence;
                      TempResults[TempCount].MatchType := Profiles[i].Visits[j].Flags;
                      UniqueIPs.AddObject(CurrentIP, TObject(PtrInt(TempCount)));
                      Inc(TempCount);
                    end
                    else
                    begin
                      c := Integer(PtrInt(UniqueIPs.Objects[d]));
                      Inc(TempResults[c].LoginCount);
                      Inc(TempResults[c].TimePlayed, Profiles[i].Visits[j].Seconds);
                      if Profiles[i].Visits[j].Started < TempResults[c].FirstUsedDate then
                        TempResults[c].FirstUsedDate := Profiles[i].Visits[j].Started;
                      if Profiles[i].Visits[j].Started > TempResults[c].LastUsedDate then
                        TempResults[c].LastUsedDate := Profiles[i].Visits[j].Started;
                      TempResults[c].MatchType := TempResults[c].MatchType or Profiles[i].Visits[j].Flags;
                      if Profiles[i].Visits[j].Confidence > TempResults[c].Similarity then
                        TempResults[c].Similarity := Profiles[i].Visits[j].Confidence;
                    end;
                  end;
                finally UnlockProfiles; end;
                if (i mod OPTIMIZE_COUNT = 0) then Sleep(1);
              end;
            finally UniqueIPs.Free; end;
            if FTask.Kind <> 1 then FillPlaces;
            if TempCount > 1 then QuickSortResults(TempResults, 0, TempCount - 1, FTask.SortMethod);
          end;

        TASK_VISIT_STATS:
          begin
            { the whole server by country }
            LocCounts := TStringList.Create;
            LocCounts.Sorted := True;
            LocCounts.Duplicates := dupIgnore;
            try
              for i := 0 to MaxIdx do
              begin
                if Terminated then Break;
                LockProfiles;
                try
                  for j := 0 to High(Profiles[i].Visits) do
                  begin
                    if not VisitWanted(Profiles[i].Visits[j], FromT, ToT, FTask.FilterFirst, FTask.FilterLast) then Continue;
                    LocStr := string(Profiles[i].Visits[j].CountryCode);
                    if LocStr = '' then LocStr := '??';
                    d := LocCounts.IndexOf(LocStr);
                    if d < 0 then
                    begin
                      Room;
                      TempResults[TempCount].DataString := LocStr;
                      { one address of this country, so the name can be looked up below }
                      TempResults[TempCount].Location := string(Profiles[i].Visits[j].IP);
                      TempResults[TempCount].ProfileIndex := -1;
                      TempResults[TempCount].SubIndex := TempCount;
                      TempResults[TempCount].LoginCount := 1;
                      TempResults[TempCount].TimePlayed := Profiles[i].Visits[j].Seconds;
                      TempResults[TempCount].FirstUsedDate := Profiles[i].Visits[j].Started;
                      TempResults[TempCount].LastUsedDate := Profiles[i].Visits[j].Started;
                      TempResults[TempCount].MatchType := Profiles[i].Visits[j].Flags;
                      TempResults[TempCount].Similarity := Profiles[i].Visits[j].Confidence;
                      TempResults[TempCount].NamesCount := 1;
                      LocCounts.AddObject(LocStr, TObject(PtrInt(TempCount)));
                      Inc(TempCount);
                    end
                    else
                    begin
                      c := Integer(PtrInt(LocCounts.Objects[d]));
                      Inc(TempResults[c].LoginCount);
                      Inc(TempResults[c].TimePlayed, Profiles[i].Visits[j].Seconds);
                      TempResults[c].MatchType := TempResults[c].MatchType or Profiles[i].Visits[j].Flags;
                      if Profiles[i].Visits[j].Started > TempResults[c].LastUsedDate then
                        TempResults[c].LastUsedDate := Profiles[i].Visits[j].Started;
                      if Profiles[i].Visits[j].Confidence > TempResults[c].Similarity then
                        TempResults[c].Similarity := Profiles[i].Visits[j].Confidence;
                    end;
                  end;
                finally UnlockProfiles; end;
                if (i mod OPTIMIZE_COUNT = 0) then Sleep(1);
              end;
            finally LocCounts.Free; end;
            { the name of the country comes from the location cache, and the locks are taken
              one after another, never one inside the other }
            for i := 0 to TempCount - 1 do
            begin
              CurrentIP := TempResults[i].Location;
              TempResults[i].Location := '';
              if CurrentIP = '' then Continue;
              EnterCriticalSection(GeoCritSec);
              try
                c := FindGeoIndex(CurrentIP);
                if c >= 0 then TempResults[i].Location := string(GeoCache[c].Country);
              finally LeaveCriticalSection(GeoCritSec); end;
            end;
            if TempCount > 1 then QuickSortResults(TempResults, 0, TempCount - 1, SORT_COUNT_DOWN);
          end;

        TASK_LIST:
          begin
            for i := 0 to MaxIdx do begin
              if Terminated then Break;
              LockProfiles;
              try
                { a profile emptied by a rollback is not a row }
                if ProfileIsEmpty(i) then Continue;
                Room;
                TempResults[TempCount].ProfileIndex := i;
                TempResults[TempCount].ActiveName := GetProfileActiveName(i);
                TempResults[TempCount].DataString := GetProfileActiveName(i);
                TempResults[TempCount].SubIndex := i;
                TempResults[TempCount].TimePlayed := Profiles[i].Profile.TimePlayed;
                TempResults[TempCount].LastUsedDate := Profiles[i].Profile.LastPlayedTime;

                { the lists themselves, as every other table counts them, not the numbers kept
                  in the head of the profile for the file }
                TempResults[TempCount].NamesCount := Length(Profiles[i].OtherNames);
                TempResults[TempCount].SteamsCount := Length(Profiles[i].OtherSteams);
                TempResults[TempCount].HWIDsCount := Length(Profiles[i].OtherHWIDs);
                TempResults[TempCount].IPsCount := Length(Profiles[i].OtherIPs);

                Inc(TempCount);
              finally UnlockProfiles; end;

              if (i mod OPTIMIZE_COUNT = 0) then Sleep(1);
            end;
            if TempCount > 1 then QuickSortResults(TempResults, 0, TempCount - 1, FTask.SortMethod);
          end;
        TASK_ADVANCED_SEARCH:
          begin
            { The names are copied out under the lock and compared outside it: counting the distance
              between two nicks is the expensive part, and every join and every minute of play would
              wait behind it. }
            TargetNames := TStringList.Create;
            try
              for i := 0 to MaxIdx do
              begin
                if Terminated then Break;
                TargetNames.Clear;
                LockProfiles;
                try
                  CheckStr := GetProfileActiveName(i);
                  PlayTime := Profiles[i].Profile.TimePlayed;
                  if FTask.SearchAll then
                    for j := 0 to Length(Profiles[i].OtherNames) - 1 do
                      TargetNames.Add(GetOtherDataString(Profiles[i].OtherNames[j]));
                finally UnlockProfiles; end;

                Found := False;
                MatchedStr := '';
                CurrentScore := 0;
                if not FTask.SearchAll then
                begin
                  CurrentScore := CalculateSimilarityEx(CheckStr, FTask.SearchPhrase, FTask.Kind);
                  if CurrentScore >= FTask.SortMethod then
                  begin
                    Found := True;
                    MatchedStr := CheckStr;
                  end;
                end
                else
                begin
                  BestScore := 0;
                  for j := 0 to TargetNames.Count - 1 do
                  begin
                    CurrentScore := CalculateSimilarityEx(TargetNames[j], FTask.SearchPhrase, FTask.Kind);
                    if CurrentScore > BestScore then
                    begin
                      BestScore := CurrentScore;
                      MatchedStr := TargetNames[j];
                    end;
                  end;
                  if BestScore >= FTask.SortMethod then
                  begin
                    Found := True;
                    CurrentScore := BestScore;
                  end;
                end;

                if Found then
                begin
                  Room;
                  TempResults[TempCount].ProfileIndex := i;
                  TempResults[TempCount].ActiveName := CheckStr;
                  TempResults[TempCount].DataString := MatchedStr;
                  TempResults[TempCount].Similarity := CurrentScore;
                  TempResults[TempCount].TimePlayed := PlayTime;
                  Inc(TempCount);
                end;
                { every account is compared and the best MaxResults are kept: stopping at the first
                  MaxResults that pass the level would leave a perfect match further down the list
                  out of the answer }
                if (FTask.MaxResults > 0) and (TempCount >= 2 * FTask.MaxResults) then
                begin
                  QuickSortBySimilarity(TempResults, 0, TempCount - 1);
                  TempCount := FTask.MaxResults;
                end;
                if (i mod OPTIMIZE_COUNT_ADVANCED = 0) then Sleep(1);
              end;
            finally TargetNames.Free; end;
            if TempCount > 1 then QuickSortBySimilarity(TempResults, 0, TempCount - 1);
            if (FTask.MaxResults > 0) and (TempCount > FTask.MaxResults) then TempCount := FTask.MaxResults;
          end;

        TASK_GEOSEARCH:
          begin
             CityList := TStringList.Create;
             CountryList := TStringList.Create;
             CountryCodeList := TStringList.Create;
             RegionList := TStringList.Create;
             ZipList := TStringList.Create;
             TimezoneList := TStringList.Create;
             IspList := TStringList.Create;

             ContinentList := TStringList.Create;
             ContinentCodeList := TStringList.Create;
             ReverseList := TStringList.Create;

             OtherList := TStringList.Create;
             TempList := TStringList.Create;

             ReqMobile := -1; ReqProxy := -1; ReqHosting := -1;

             try
               TempList.Delimiter := ' ';
               TempList.StrictDelimiter := False;
               TempList.DelimitedText := FTask.SearchPhrase;

               for j := 0 to TempList.Count - 1 do begin
                  Token := TempList[j];
                  PosSep := Pos(':', Token);
                  if PosSep > 1 then begin
                     Key := Trim(LowerCase(Copy(Token, 1, PosSep - 1)));
                     Val := Trim(LowerCase(Copy(Token, PosSep + 1, Length(Token))));
                     if Val <> '' then begin
                        if Key = 'city' then CityList.Add(Val)
                        else if Key = 'country' then CountryList.Add(Val)
                        else if (Key = 'cc') or (Key = 'countrycode') then CountryCodeList.Add(Val)
                        else if (Key = 'region') or (Key = 'regionname') then RegionList.Add(Val)
                        else if Key = 'zip' then ZipList.Add(Val)
                        else if Key = 'timezone' then TimezoneList.Add(Val)

                        else if Key = 'isp' then IspList.Add(Val)
                        else if Key = 'mobile' then ReqMobile := ParseBoolFlag(Val)
                        else if Key = 'proxy' then ReqProxy := ParseBoolFlag(Val)
                        else if Key = 'hosting' then ReqHosting := ParseBoolFlag(Val)

                        else if (Key = 'continent') then ContinentList.Add(Val)
                        else if (Key = 'ctc') or (Key = 'code') or (Key = 'continentcode') then ContinentCodeList.Add(Val)
                        else if (Key = 'dns') or (Key = 'host') or (Key = 'reverse') then ReverseList.Add(Val)

                        else OtherList.Add(Val);
                     end;
                  end else begin
                     if Trim(Token) <> '' then OtherList.Add(Trim(LowerCase(Token)));
                  end;
               end;

               for i := 0 to MaxIdx do begin
                  if Terminated then Break;
                  LockProfiles;
                  try
                    Found := False;
                    MatchedStr := '';
                    GeoIdx := -1;
                    RiskOfMatch := 0;

                    for j := 0 to Length(Profiles[i].OtherIPs) - 1 do begin
                       CheckStr := GetOtherDataString(Profiles[i].OtherIPs[j]);
                       EnterCriticalSection(GeoCritSec);
                       try
                          c := FindGeoIndex(CheckStr);
                          if c <> -1 then begin

                             MatchCity := (CityList.Count = 0);
                             if not MatchCity then for k := 0 to CityList.Count - 1 do if ContainsText(string(GeoCache[c].City), CityList[k]) then begin MatchCity := True; Break; end;

                             MatchCountry := (CountryList.Count = 0);
                             if not MatchCountry then for k := 0 to CountryList.Count - 1 do if ContainsText(string(GeoCache[c].Country), CountryList[k]) then begin MatchCountry := True; Break; end;

                             MatchCountryCode := (CountryCodeList.Count = 0);
                             if not MatchCountryCode then for k := 0 to CountryCodeList.Count - 1 do if ContainsText(string(GeoCache[c].CountryCode), CountryCodeList[k]) then begin MatchCountryCode := True; Break; end;

                             MatchRegion := (RegionList.Count = 0);
                             if not MatchRegion then for k := 0 to RegionList.Count - 1 do if ContainsText(string(GeoCache[c].Region), RegionList[k]) then begin MatchRegion := True; Break; end;

                             MatchZip := (ZipList.Count = 0);
                             if not MatchZip then for k := 0 to ZipList.Count - 1 do if ContainsText(string(GeoCache[c].Zip), ZipList[k]) then begin MatchZip := True; Break; end;

                             MatchTimezone := (TimezoneList.Count = 0);
                             if not MatchTimezone then for k := 0 to TimezoneList.Count - 1 do if ContainsText(string(GeoCache[c].Timezone), TimezoneList[k]) then begin MatchTimezone := True; Break; end;

                             MatchIsp := (IspList.Count = 0);
                             if not MatchIsp then for k := 0 to IspList.Count - 1 do if ContainsText(string(GeoCache[c].ISP), IspList[k]) then begin MatchIsp := True; Break; end;

                             MatchContinent := (ContinentList.Count = 0);
                             if not MatchContinent then for k := 0 to ContinentList.Count - 1 do if ContainsText(string(GeoCache[c].Continent), ContinentList[k]) then begin MatchContinent := True; Break; end;

                             MatchContinentCode := (ContinentCodeList.Count = 0);
                             if not MatchContinentCode then for k := 0 to ContinentCodeList.Count - 1 do if ContainsText(string(GeoCache[c].ContinentCode), ContinentCodeList[k]) then begin MatchContinentCode := True; Break; end;

                             MatchReverse := (ReverseList.Count = 0);
                             if not MatchReverse then for k := 0 to ReverseList.Count - 1 do if ContainsText(string(GeoCache[c].ReverseDNS), ReverseList[k]) then begin MatchReverse := True; Break; end;

                             MatchMobile := (ReqMobile = -1) or (GeoCache[c].IsMobile = ReqMobile);
                             MatchProxy := (ReqProxy = -1) or (GeoCache[c].IsProxy = ReqProxy);
                             MatchHosting := (ReqHosting = -1) or (GeoCache[c].IsHosting = ReqHosting);

                             { a word without a key is a place: two letters are the code of a
                               country or a continent ("pl", "eu"), anything longer a part of the
                               name of a country, a region, a city or a continent. The provider,
                               the host name, the postcode and the time zone need their key
                               (isp:, dns:, zip:, timezone:), or "pl" would find every "PLC". }
                             MatchOther := (OtherList.Count = 0);
                             if not MatchOther then begin
                                for k := 0 to OtherList.Count - 1 do
                                   if Length(OtherList[k]) = 2 then begin
                                      if SameText(string(GeoCache[c].CountryCode), OtherList[k]) or
                                         SameText(string(GeoCache[c].ContinentCode), OtherList[k]) then
                                      begin MatchOther := True; Break; end;
                                   end
                                   else if ContainsText(string(GeoCache[c].City), OtherList[k]) or
                                      ContainsText(string(GeoCache[c].Country), OtherList[k]) or
                                      ContainsText(string(GeoCache[c].Region), OtherList[k]) or
                                      ContainsText(string(GeoCache[c].Continent), OtherList[k]) then
                                   begin MatchOther := True; Break; end;
                             end;

                             if MatchCity and MatchCountry and MatchCountryCode and MatchRegion and MatchZip and MatchTimezone and MatchIsp and
                                MatchContinent and MatchContinentCode and MatchReverse and
                                MatchOther and MatchMobile and MatchProxy and MatchHosting then begin
                                Found := True;
                                MatchedStr := CheckStr;
                                GeoIdx := c;
                                { the risk has to be read here: outside the lock another thread
                                  may have reallocated GeoCache }
                                RiskOfMatch := GetRisk(c);
                             end;
                          end;
                       finally LeaveCriticalSection(GeoCritSec); end;
                       if Found then Break;
                    end;

                    if Found then begin
                      Room;
                      TempResults[TempCount].ProfileIndex := i;
                      TempResults[TempCount].ActiveName := GetProfileActiveName(i);
                      TempResults[TempCount].DataString := MatchedStr;
                      TempResults[TempCount].TimePlayed := Profiles[i].Profile.TimePlayed;
                      TempResults[TempCount].RiskLevel := RiskOfMatch;
                      Inc(TempCount);
                    end;
                  finally UnlockProfiles; end;
                  if (FTask.MaxResults > 0) and (TempCount >= FTask.MaxResults) then Break;
                  if (i mod OPTIMIZE_COUNT = 0) then Sleep(1);
               end;
             finally
               CityList.Free; CountryList.Free; CountryCodeList.Free; RegionList.Free; ZipList.Free; TimezoneList.Free; IspList.Free;
               ContinentList.Free; ContinentCodeList.Free; ReverseList.Free;
               OtherList.Free; TempList.Free;
             end;
          end;

        TASK_LOCATE_ALL:
          begin
             UniqueIPs := TStringList.Create;
             UniqueIPs.Sorted := True;
             UniqueIPs.Duplicates := dupIgnore;

             try
                for i := 0 to MaxIdx do begin
                   if Terminated then Break;
                   LockProfiles;
                   try
                      HasMatch := False;
                      if (FTask.TargetIndex = i) then HasMatch := True
                      else begin
                         { the whole value; a part of a name would find every "Player" on the server }
                         List := OtherListOf(Profiles[i], FTask.Kind);
                         if List <> nil then
                            for j := 0 to High(List^) do begin
                               CheckStr := GetOtherDataString(List^[j]);
                               if FTask.Kind = KIND_NAME then HasMatch := SameText(CheckStr, FTask.SearchPhrase)
                               else HasMatch := CheckStr = FTask.SearchPhrase;
                               if HasMatch then Break;
                            end;
                      end;

                      if HasMatch then begin
                         for j := 0 to Length(Profiles[i].OtherIPs) - 1 do begin
                            CurrentIP := GetOtherDataString(Profiles[i].OtherIPs[j]);
                            if UniqueIPs.IndexOf(CurrentIP) < 0 then
                               UniqueIPs.AddObject(CurrentIP, TObject(PtrInt(i)));
                         end;
                      end;
                   finally UnlockProfiles; end;
                   if (i mod OPTIMIZE_COUNT = 0) then Sleep(1);
                end;

                for i := 0 to UniqueIPs.Count - 1 do begin
                   CurrentIP := UniqueIPs[i];
                   d := Integer(PtrInt(UniqueIPs.Objects[i]));
                   Room;
                   TempResults[TempCount].DataString := CurrentIP;
                   { the name first, then the location: every other task takes the locks in this
                     order, and two tasks with the opposite order block each other for good }
                   LockProfiles;
                   try
                      TempResults[TempCount].ActiveName := GetProfileActiveName(d);
                      TempResults[TempCount].ProfileIndex := d;
                   finally UnlockProfiles; end;
                   EnterCriticalSection(GeoCritSec);
                   try
                      c := FindGeoIndex(CurrentIP);
                      if c <> -1 then
                         TempResults[TempCount].RiskLevel := GetRisk(c)
                      else begin
                         TempResults[TempCount].RiskLevel := 0;
                         StartGeoLookup(CurrentIP);
                      end;
                   finally LeaveCriticalSection(GeoCritSec); end;
                   TempResults[TempCount].TimePlayed := 0;
                   Inc(TempCount);
                end;

             finally UniqueIPs.Free; end;
          end;
      end;

      { the other servers of the database, with SharedSearch or SharedLinks }
      ForeignRows := nil;
      ForeignWhy := '';
      if SharedReady and not Terminated then
        case FTask.TaskType of
          TASK_SEARCH:
            if Settings.SharedSearch then
              ForeignNames(FTask.SearchPhrase, False, ForeignRows, ForeignWhy);
          TASK_SEARCHID:
            if Settings.SharedSearch then
              ForeignNames(FTask.SearchPhrase, FTask.SearchAll, ForeignRows, ForeignWhy);
          TASK_CHECKD:
            if Settings.SharedSearch and (FTask.Kind >= KIND_NAME) and (FTask.Kind <= KIND_IP) then
              ForeignExact(FTask.Kind, FTask.SearchPhrase, ForeignRows, ForeignWhy);
          TASK_CHECKP:
            if Settings.SharedLinks and (FTask.Kind >= KIND_NAME) and (FTask.Kind <= KIND_IP) then
              ForeignLinks(FTask.TargetIndex, 1 shl FTask.Kind, ForeignRows, ForeignWhy);
          TASK_STATUSA:
            if Settings.SharedLinks and (FTask.Kind <> STATUS_TIES_NONE) then
              ForeignLinks(FTask.TargetIndex, FOREIGN_TIES, ForeignRows, ForeignWhy);
        end;

      { the account the result is about, read before the slot's lock: the game thread waits for that
        one, and a full write may hold the profiles }
      Subject := -1;
      if FTask.TaskType in [TASK_STATUSA, TASK_PRIVACY, TASK_PRIVACYID] then
      begin
        LockProfiles;
        try
          if (FTask.TargetIndex >= 0) and (FTask.TargetIndex < ProfileCount) then
          begin
            Subject := FTask.TargetIndex;
            SubjectName := GetProfileActiveName(Subject);
            SubjectHead := Profiles[Subject].Profile;
          end;
        finally UnlockProfiles; end;
      end;

      EnterCriticalSection(Contexts[FTask.PlayerID].Lock);
      try
        { the player who asked has left, or asked again: this result is nobody's any more }
        if Contexts[FTask.PlayerID].Gen <> FTask.Gen then Exit;
        Contexts[FTask.PlayerID].Result.Foreign := ForeignRows;
        Contexts[FTask.PlayerID].Result.ForeignNote := ForeignWhy;
        Contexts[FTask.PlayerID].Result.TopLocations := TopLoc;
        Contexts[FTask.PlayerID].Result.PlayerID := FTask.PlayerID;
        { the account asked about, -1 = the whole server (the tables of visits say which) }
        Contexts[FTask.PlayerID].Result.ProfileIndex := FTask.TargetIndex;
        Contexts[FTask.PlayerID].Result.TaskType := FTask.TaskType;
        Contexts[FTask.PlayerID].Result.Kind := FTask.Kind;
        Contexts[FTask.PlayerID].Result.SortMethod := FTask.SortMethod;
        Contexts[FTask.PlayerID].Result.Success := True;
        Contexts[FTask.PlayerID].Result.ResultCount := TempCount;
        Contexts[FTask.PlayerID].Result.Compared := Compared;
        Contexts[FTask.PlayerID].Result.ExecutionTime := (Now - StartTime) * 86400;
        SetLength(Contexts[FTask.PlayerID].Result.Results, TempCount);
        for i := 0 to TempCount - 1 do Contexts[FTask.PlayerID].Result.Results[i] := TempResults[i];

        if FTask.TaskType = TASK_STATUSA then Contexts[FTask.PlayerID].Result.ProfileIndex := Subject;
        if Subject >= 0 then begin
          Contexts[FTask.PlayerID].Result.ActiveName := SubjectName;
          Contexts[FTask.PlayerID].Result.RegisterTime := SubjectHead.RegisterTime;
          Contexts[FTask.PlayerID].Result.LastPlayedTime := SubjectHead.LastPlayedTime;
          Contexts[FTask.PlayerID].Result.TimePlayed := SubjectHead.TimePlayed;
          Contexts[FTask.PlayerID].Result.TimeOnSpectator := SubjectHead.TimeOnSpectator;
        end;
      finally LeaveCriticalSection(Contexts[FTask.PlayerID].Lock); end;
    except
      { an answer all the same: that it failed (Success), not that nothing was found }
      on E: Exception do
      begin
        LogEvent('the search of slot ' + IntToStr(FTask.PlayerID) + ' (task ' + IntToStr(FTask.TaskType) + ') failed: ' +
          E.Message);
        EnterCriticalSection(Contexts[FTask.PlayerID].Lock);
        try
          if Contexts[FTask.PlayerID].Gen = FTask.Gen then
          begin
            Contexts[FTask.PlayerID].Result := EmptyResult;
            Contexts[FTask.PlayerID].Result.PlayerID := FTask.PlayerID;
          end;
        finally LeaveCriticalSection(Contexts[FTask.PlayerID].Lock); end;
      end;
    end;
  finally
    EnterCriticalSection(Contexts[FTask.PlayerID].Lock);
    try
       if Contexts[FTask.PlayerID].Gen = FTask.Gen then
       begin
         Contexts[FTask.PlayerID].IsComplete := True;
         Contexts[FTask.PlayerID].IsBusy := False;
       end;
    finally LeaveCriticalSection(Contexts[FTask.PlayerID].Lock); end;
    SetLength(TempResults, 0);
  end;
end;
