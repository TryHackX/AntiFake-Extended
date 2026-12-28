{ ---------------------------------------------------------------------------------------
  AntiFake Extended - the searches of the slots: how one starts, its state and its result.
  --------------------------------------------------------------------------------------- }

{ whether an answer of the slot is on its way (Command_Started_Task) }
procedure MarkStartedTask(Slot: Integer; Started: Boolean);
begin
  EnterCriticalSection(CmdCS);
  try
    CmdStartedTask[Slot] := Started;
  finally LeaveCriticalSection(CmdCS); end;
end;

const
  { what StartSearch says }
  SEARCH_STARTED = 0;
  SEARCH_BUSY = 1;       { the slot's last search is still running }
  SEARCH_STOPPING = 2;   { the server is shutting down }
  SEARCH_GONE = 3;       { the slot is not the one that asked any more }

{ ForGen: the number of the slot (TPlayerContext.Gen) when the command was taken, -1 for a search
  that belongs to no command. A search that cannot be started raises, with the slot free again. }
function StartSearch(PlayerID, TaskType, Kind, SortMethod, TargetIndex, MaxResults: Integer; const SearchPhrase: string;
  SearchAll, ComparePartial, FilterFirst, FilterLast: Boolean; ForGen: Integer): Integer;
var Task: TSearchTask; Old: TThread;
begin
  if (PlayerID < 1) or (PlayerID > MAX_SLOTS) then Exit(SEARCH_GONE);
  { Cleanup collects the searches of every slot: one started after that would outlive the library }
  if ShuttingDown then Exit(SEARCH_STOPPING);
  EnterCriticalSection(Contexts[PlayerID].Lock);
  Result := SEARCH_STARTED;
  if ShuttingDown then Result := SEARCH_STOPPING
  else if (ForGen >= 0) and (Contexts[PlayerID].Gen <> ForGen) then Result := SEARCH_GONE
  else if Contexts[PlayerID].IsBusy then Result := SEARCH_BUSY;
  if Result <> SEARCH_STARTED then begin
     LeaveCriticalSection(Contexts[PlayerID].Lock);
     Exit;
  end;

  { the old thread is picked up here and waited for below: waiting while its own lock is held
    stops it from ever finishing }
  Old := Contexts[PlayerID].Thread;
  Contexts[PlayerID].Thread := nil;

  Task.PlayerID := PlayerID; Task.TaskType := TaskType; Task.Kind := Kind; Task.SortMethod := SortMethod;
  Task.TargetIndex := TargetIndex; Task.SearchPhrase := SearchPhrase; Task.SearchAll := SearchAll;
  Task.ComparePartial := ComparePartial; Task.FilterFirst := FilterFirst; Task.FilterLast := FilterLast;
  Task.MaxResults := MaxResults;
  Inc(Contexts[PlayerID].Gen);
  Task.Gen := Contexts[PlayerID].Gen;

  Contexts[PlayerID].IsBusy := True;
  Contexts[PlayerID].IsComplete := False;
  Contexts[PlayerID].Result := EmptyResult;
  LeaveCriticalSection(Contexts[PlayerID].Lock);

  try
    if Old <> nil then begin
      Old.Terminate;
      Old.WaitFor;
      Old.Free;
    end;

    Contexts[PlayerID].Thread := TSearchThread.Create(Task);
    Contexts[PlayerID].Thread.Start;
  except
    on E: Exception do
    begin
      FreeAndNil(Contexts[PlayerID].Thread);
      EnterCriticalSection(Contexts[PlayerID].Lock);
      if Contexts[PlayerID].Gen = Task.Gen then Contexts[PlayerID].IsBusy := False;
      LeaveCriticalSection(Contexts[PlayerID].Lock);
      LogEvent('a search could not be started: ' + E.Message);
      raise;
    end;
  end;
end;

{ FilterAll changes nothing; it is there for the callers of the function as it is exported }
procedure Start_Search_Task(PlayerID, TaskType, Kind, SortMethod, TargetIndex, MaxResults: Integer; SearchPhrase: PChar; SearchAll, ComparePartial, FilterFirst, FilterLast, FilterAll: Boolean); cdecl;
begin
  try
    StartSearch(PlayerID, TaskType, Kind, SortMethod, TargetIndex, MaxResults, string(SearchPhrase), SearchAll,
      ComparePartial, FilterFirst, FilterLast, -1);
  except
    ExportFailed('Start_Search_Task');
  end;
end;

function Is_Task_Complete(PlayerID: Integer): Boolean; cdecl;
begin
  Result := False;
  try
    if (PlayerID < 1) or (PlayerID > MAX_SLOTS) then Exit;
    EnterCriticalSection(Contexts[PlayerID].Lock);
    try
      Result := Contexts[PlayerID].IsComplete;
    finally
      LeaveCriticalSection(Contexts[PlayerID].Lock);
    end;
  except
    ExportFailed('Is_Task_Complete');
    Result := False;
  end;
end;

function Is_Task_In_Progress(PlayerID: Integer): Boolean; cdecl;
begin
  if (PlayerID < 1) or (PlayerID > MAX_SLOTS) then Exit(False);
  EnterCriticalSection(Contexts[PlayerID].Lock);
  try
    Result := Contexts[PlayerID].IsBusy;
  finally
    LeaveCriticalSection(Contexts[PlayerID].Lock);
  end;
end;

var
  { what Select_Task_Result took: a copy of the slot's result, made under the slot's lock }
  SelectedResult: TSearchResult;

{ Select_Task_Result and the Get_Result_* below are not used by the script (it draws the tables in
  the library, af_views.inc); they are kept for the test programs. The result is copied under the
  slot's lock: a search that ends (or a player who leaves) replaces it while the Get_Result_* read
  it, and the count could say more rows than the list had yet. }
procedure Select_Task_Result(PlayerID: Integer); cdecl;
begin
  try
    if (PlayerID < 1) or (PlayerID > MAX_SLOTS) then
    begin
      ActiveResult := @EmptyResult;
      Exit;
    end;
    EnterCriticalSection(Contexts[PlayerID].Lock);
    try
      SelectedResult := Contexts[PlayerID].Result;
    finally
      LeaveCriticalSection(Contexts[PlayerID].Lock);
    end;
    if SelectedResult.ResultCount > Length(SelectedResult.Results) then
      SelectedResult.ResultCount := Length(SelectedResult.Results);
    ActiveResult := @SelectedResult;
  except
    ExportFailed('Select_Task_Result');
    ActiveResult := @EmptyResult;
  end;
end;

procedure Clear_Task_Result(PlayerID: Integer); cdecl;
begin
  try
    if (PlayerID < 1) or (PlayerID > MAX_SLOTS) then Exit;
    EnterCriticalSection(Contexts[PlayerID].Lock);
    try
      { a search still running keeps its answer to itself (see TPlayerContext.Gen) }
      Inc(Contexts[PlayerID].Gen);
      Contexts[PlayerID].IsComplete := False;
      Contexts[PlayerID].IsBusy := False;
      Contexts[PlayerID].Result := EmptyResult;
    finally
      LeaveCriticalSection(Contexts[PlayerID].Lock);
    end;
    MarkStartedTask(PlayerID, False);
  except
    ExportFailed('Clear_Task_Result');
  end;
end;

function Get_Result_Count(): Integer; cdecl;
begin if ActiveResult = nil then Exit(0); Result := ActiveResult^.ResultCount; end;

function Get_Result_Item_Index(ItemIdx: Integer): Integer; cdecl;
begin if ActiveResult = nil then Exit(-1); if (ItemIdx >= 0) and (ItemIdx < ActiveResult^.ResultCount) then Result := ActiveResult^.Results[ItemIdx].ProfileIndex else Result := -1; end;

function Get_Result_Item_String(ItemIdx: Integer): PChar; cdecl;
begin if ActiveResult = nil then Exit(''); if (ItemIdx >= 0) and (ItemIdx < ActiveResult^.ResultCount) then begin TempStringResult := ActiveResult^.Results[ItemIdx].DataString; Result := PChar(TempStringResult); end else Result := ''; end;

function Get_Result_Item_LoginCount(ItemIdx: Integer): PChar; cdecl;
begin if ActiveResult = nil then Exit('0'); if (ItemIdx >= 0) and (ItemIdx < ActiveResult^.ResultCount) then TempStringResult := IntToStr(ActiveResult^.Results[ItemIdx].LoginCount) else TempStringResult := '0'; Result := PChar(TempStringResult); end;

function Get_Result_Item_TimePlayed(ItemIdx: Integer): PChar; cdecl;
begin if ActiveResult = nil then Exit('0'); if (ItemIdx >= 0) and (ItemIdx < ActiveResult^.ResultCount) then TempStringResult := IntToStr(ActiveResult^.Results[ItemIdx].TimePlayed) else TempStringResult := '0'; Result := PChar(TempStringResult); end;

function Get_Result_Item_FirstUsedDate(ItemIdx: Integer): PChar; cdecl;
begin if ActiveResult = nil then Exit('0'); if (ItemIdx >= 0) and (ItemIdx < ActiveResult^.ResultCount) then TempStringResult := FloatToStr(ActiveResult^.Results[ItemIdx].FirstUsedDate) else TempStringResult := '0'; Result := PChar(TempStringResult); end;

function Get_Result_Item_LastUsedDate(ItemIdx: Integer): PChar; cdecl;
begin if ActiveResult = nil then Exit('0'); if (ItemIdx >= 0) and (ItemIdx < ActiveResult^.ResultCount) then TempStringResult := FloatToStr(ActiveResult^.Results[ItemIdx].LastUsedDate) else TempStringResult := '0'; Result := PChar(TempStringResult); end;

function Get_Result_Item_IPsCount(ItemIdx: Integer): Integer; cdecl;
begin if ActiveResult = nil then Exit(0); if (ItemIdx >= 0) and (ItemIdx < ActiveResult^.ResultCount) then Result := ActiveResult^.Results[ItemIdx].IPsCount else Result := 0; end;

function Get_Result_Item_ActiveName(ItemIdx: Integer): PChar; cdecl;
begin if ActiveResult = nil then Exit(''); if (ItemIdx >= 0) and (ItemIdx < ActiveResult^.ResultCount) then begin TempStringResult := ActiveResult^.Results[ItemIdx].ActiveName; Result := PChar(TempStringResult); end else Result := ''; end;

function Get_Result_Item_Similarity(ItemIdx: Integer): Integer; cdecl;
begin if ActiveResult = nil then Exit(0); if (ItemIdx >= 0) and (ItemIdx < ActiveResult^.ResultCount) then Result := ActiveResult^.Results[ItemIdx].Similarity else Result := 0; end;
