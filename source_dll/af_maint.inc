{ ---------------------------------------------------------------------------------------
  AntiFake Extended - the daily cleanup (part of af_exports.inc).
  --------------------------------------------------------------------------------------- }

{ how many entries of a profile were thrown away in the last cleanup }
var
  MaintDroppedIPs: Integer = 0;
  MaintDroppedNames: Integer = 0;
  MaintDroppedHwids: Integer = 0;
  MaintDroppedGeo: Integer = 0;
  MaintDroppedVisits: Integer = 0;
  MaintDroppedProfiles: Integer = 0;
  { accounts of the demo recorder emptied (IsRecorderAccount) }
  MaintDroppedRecorders: Integer = 0;
  MaintProfiles: Integer = 0;
  MaintLast: Double = 0;
  MaintChanged: Boolean = False;
  MaintRunning: Boolean = False;
  MaintDone: Boolean = False;
  { the report is written by the cleanup's thread and read by the game thread: a string that is
    replaced while it is copied is freed under the copy, so it is kept behind a lock }
  MaintCS: TRTLCriticalSection;
  MaintReport: string = '';

procedure SetMaintReport(const Text: string);
begin
  EnterCriticalSection(MaintCS);
  try
    MaintReport := Text;
  finally LeaveCriticalSection(MaintCS); end;
end;

{ throws away what nobody has used for Days days; 0 means keep everything. The newest entry of
  a kind always stays, so a profile never loses its last name or its last computer. Idx holds
  the entries of the list (nil: no index), Net the networks of addresses (nil for the others). }
function CleanOtherData(var Arr: TBinaryOtherDataArray; Days, Keep: Integer;
  Index: LongInt; Idx, Net: TStringList): Integer;
var
  k, Newest, Oldest: Integer;
  Limit: Double;

  procedure DropAt(At: Integer);
  var
    Key: string;
  begin
    Key := GetOtherDataString(Arr[At]);
    if Idx <> nil then IndexRemove(Idx, Key, Index);
    { the network of an address that went leaves its index too, or /multi would go on saying "same
      network" about an address the account no longer has }
    if Net <> nil then IndexRemove(Net, Net24Of(Key), Index);
    RemoveOtherData(Arr, At);
  end;

begin
  Result := 0;
  if Length(Arr) = 0 then Exit;
  Limit := Now - Days;
  { the entry used last always stays }
  Newest := 0;
  for k := 1 to High(Arr) do
    if Arr[k].LastUsedDate > Arr[Newest].LastUsedDate then
      Newest := k;
  if Days > 0 then
    for k := High(Arr) downto 0 do
      if (k <> Newest) and (Arr[k].LastUsedDate > 0) and (Arr[k].LastUsedDate < Limit) then
      begin
        DropAt(k);
        Inc(Result);
        if Newest > k then Dec(Newest);
      end;
  { still too many: the least recently used go first, ties included }
  while (Keep > 0) and (Length(Arr) > Keep) do
  begin
    Oldest := -1;
    for k := 0 to High(Arr) do
      if (k <> Newest) and ((Oldest < 0) or (Arr[k].LastUsedDate < Arr[Oldest].LastUsedDate)) then
        Oldest := k;
    if Oldest < 0 then Break;
    DropAt(Oldest);
    Inc(Result);
    if Newest > Oldest then Dec(Newest);
  end;
end;

{ ProfileDays: everything of an account nobody has played on for that long goes - its entries
  (and their places in the indexes), its visits, what Steam said about it and what the admins
  decided about it. Its number stays, since the list would move under everybody who holds one,
  and the next new player takes it (Login_Player). The caller holds ProfilesCritSec. }
procedure ForgetProfile(Index: Integer);
var
  k: Integer;
  Key: string;
begin
  for k := 0 to High(Profiles[Index].OtherSteams) do
    IndexRemove(SteamIndex, GetOtherDataString(Profiles[Index].OtherSteams[k]), Index);
  for k := 0 to High(Profiles[Index].OtherHWIDs) do
    IndexRemove(HwidIndex, GetOtherDataString(Profiles[Index].OtherHWIDs[k]), Index);
  for k := 0 to High(Profiles[Index].OtherIPs) do
  begin
    Key := GetOtherDataString(Profiles[Index].OtherIPs[k]);
    IndexRemove(IpIndex, Key, Index);
    IndexRemove(Net24Index, Net24Of(Key), Index);
  end;
  SetLength(Profiles[Index].OtherNames, 0);
  SetLength(Profiles[Index].OtherSteams, 0);
  SetLength(Profiles[Index].OtherHWIDs, 0);
  SetLength(Profiles[Index].OtherIPs, 0);
  SetLength(Profiles[Index].Visits, 0);
  FillChar(Profiles[Index].Steam, SizeOf(TSteamInfo), 0);
  FillChar(Profiles[Index].Profile, SizeOf(TBinaryProfile), 0);
  ForgetVerdictsOf(Index);
  EmptyScanNeeded := True;
end;

{ An account the demo recorder of a server got from a version before 2.2.0 (IsRecorderLogin), or
  still gets from such a server on the same database. Only an account that cannot be a player: every
  address 0.0.0.0 and every visit from there without a computer, no computer at all, no time played
  (the recorder watches as a spectator), no decision of an admin about it, and no Steam id that any
  other account has too. The name is not looked at. The caller holds ProfilesCritSec. }
function IsRecorderAccount(Index: Integer): Boolean;
var
  k, j, q: Integer;
  Steam: string;
begin
  Result := False;
  if Profiles[Index].Profile.TimePlayed <> 0 then Exit;
  if (Length(Profiles[Index].OtherHWIDs) <> 0) or (GetProfileActiveHWID(Index) <> '') then Exit;
  if Length(Profiles[Index].OtherIPs) = 0 then Exit;
  for k := 0 to High(Profiles[Index].OtherIPs) do
    if GetOtherDataString(Profiles[Index].OtherIPs[k]) <> RECORDER_IP then Exit;
  if (GetProfileActiveIP(Index) <> '') and (GetProfileActiveIP(Index) <> RECORDER_IP) then Exit;
  for k := 0 to High(Profiles[Index].Visits) do
    if (string(Profiles[Index].Visits[k].IP) <> RECORDER_IP) or (string(Profiles[Index].Visits[k].Hwid) <> '') then Exit;
  for k := 0 to VerdictCount - 1 do
    if (Verdicts[k].A = Index) or (Verdicts[k].B = Index) then Exit;
  { the Steam ids, the one in use and every one it had, are its own: every other account is read
    (only for an account that got this far, a handful a day) }
  for k := -1 to High(Profiles[Index].OtherSteams) do
  begin
    if k < 0 then Steam := GetProfileActiveSteam(Index)
    else Steam := GetOtherDataString(Profiles[Index].OtherSteams[k]);
    if Steam = '' then Continue;
    for j := 0 to ProfileCount - 1 do
    begin
      if j = Index then Continue;
      if GetProfileActiveSteam(j) = Steam then Exit;
      for q := 0 to High(Profiles[j].OtherSteams) do
        if GetOtherDataString(Profiles[j].OtherSteams[q]) = Steam then Exit;
    end;
  end;
  Result := True;
end;

var
  { the addresses whose place the cleanup forgot, for the exchange thread to take out of
    af_db_geo as well (af_web.inc), each with the limit it was forgotten by (in minutes, in its
    Objects); GeoCritSec }
  GeoForgotten: TStringList = nil;

const
  GEO_FORGOTTEN_MAX = 100000;

{ the daily cleanup: old addresses, names and computers of a profile, accounts nobody has used for
  ProfileDays, and locations nobody needs any more. One profile at a time under the lock, so a join
  never waits for all of them; what changed goes into the journal. The limits are the ones in effect
  (af_retention.inc) - with Engine = mysql the ones that keep the most of every server of the
  database - and nothing is cut while RetentionHold says so. The accounts of the demo recorder go
  all the same (IsRecorderAccount): they hold nothing of a player, and a server before 2.2.0 on the
  database - one reason to hold - keeps making them. }
procedure DoMaintenance(Background: Boolean);
var
  i, k, Alive, Dropped, Visits, Hold, AddrDays, AddrMax, NameKeep, HwidKeep, GeoKeep: Integer;
  Limit, Unused: Double;
  More, Recorders: Boolean;
  Before, Rec: AnsiString;
begin
  MaintDroppedIPs := 0;
  MaintDroppedNames := 0;
  MaintDroppedHwids := 0;
  MaintDroppedGeo := 0;
  MaintDroppedVisits := 0;
  MaintDroppedProfiles := 0;
  MaintDroppedRecorders := 0;
  MaintProfiles := 0;
  { with the shared database only after the first exchange of this run (a forced cleanup can come
    sooner): the decisions of the admins and the Steam ids of every server are known then }
  Recorders := not SharedEngine or RetFirstRound;
  Unused := Now - Settings.ProfileDays;
  { one set of limits for the whole run }
  Hold := RetentionHold;
  AddrDays := RetEffective(RET_ADDRESS_DAYS);
  AddrMax := RetEffective(RET_MAX_ADDRESSES);
  NameKeep := RetEffective(RET_NAME_DAYS);
  HwidKeep := RetEffective(RET_HWID_DAYS);
  GeoKeep := RetEffective(RET_GEO_DAYS);

  i := 0;
  repeat
    if Background and ShuttingDown then Break;
    LockProfiles;
    try
      More := i < ProfileCount;
      if More then
      begin
        if Recorders and IsRecorderAccount(i) then
        begin
          { the way of ProfileDays; with Engine = mysql the emptied account goes to the database
            at the next exchange like any change (the state before is kept for the merge), and
            from there to every server }
          Before := SharedBefore(i);
          ForgetProfile(i);
          SharedKeep(i, Before);
          MarkDirty(i);
          Inc(MaintDroppedRecorders);
        end
        { with Engine = mysql an account is used by the other servers as well: its last game
          here says nothing about it }
        else if (Settings.ProfileDays > 0) and (Hold <> HOLD_SETUP) and not SharedEngine and not ProfileIsEmpty(i) and
           (Profiles[i].Profile.LastPlayedTime > 0) and (Profiles[i].Profile.LastPlayedTime < Unused) then
        begin
          ForgetProfile(i);
          Inc(MaintDroppedProfiles);
          MarkDirty(i);
        end
        else if Hold = HOLD_NONE then
        begin
          Visits := Length(Profiles[i].Visits);
          Before := SharedBefore(i);
          Dropped := CleanOtherData(Profiles[i].OtherIPs, AddrDays, AddrMax, i, IpIndex, Net24Index);
          Inc(MaintDroppedIPs, Dropped);
          k := CleanOtherData(Profiles[i].OtherNames, NameKeep, 0, i, nil, nil);
          Inc(MaintDroppedNames, k);
          Inc(Dropped, k);
          k := CleanOtherData(Profiles[i].OtherHWIDs, HwidKeep, 0, i, HwidIndex, nil);
          Inc(MaintDroppedHwids, k);
          Inc(Dropped, k);
          TrimVisits(i);
          { the visits cut count in the report too }
          Inc(MaintDroppedVisits, Visits - Length(Profiles[i].Visits));
          CountOthers(Profiles[i], Profiles[i].Profile);
          { the oldest entry that is left is the first one now, as after a restart }
          if Dropped > 0 then MarkProfileFirstUsed(Profiles[i]);
          if (Dropped > 0) or (Length(Profiles[i].Visits) <> Visits) then
          begin
            SharedKeep(i, Before);
            MarkDirty(i);
          end;
          if not ProfileIsEmpty(i) then Inc(MaintProfiles);
        end
        else if not ProfileIsEmpty(i) then
          Inc(MaintProfiles);
      end;
    finally UnlockProfiles; end;
    Inc(i);
  until not More;

  { a location goes when nobody has looked it up for GeoKeepDays (not when no profile has the
    address any more - nothing here asks that): an address a player keeps coming from is looked
    up again every RefreshDays at a join, so it stays. The index is built again only when
    something went. With Engine = mysql the address goes out of af_db_geo too, unless another
    server looked it up since (the exchange thread, af_web.inc). }
  if (Hold = HOLD_NONE) and (GeoKeep > 0) and not (Background and ShuttingDown) then
  begin
    Limit := Now - GeoKeep;
    EnterCriticalSection(GeoCritSec);
    try
      Alive := 0;
      for k := 0 to GeoCount - 1 do
      begin
        if (GeoCache[k].LastUpdated > 0) and (GeoCache[k].LastUpdated < Limit) then
        begin
          Inc(MaintDroppedGeo);
          if SharedOn and (GeoCache[k].IP[0] <> #0) then
          begin
            if GeoForgotten = nil then GeoForgotten := TStringList.Create;
            { each address keeps the limit of its own run, in minutes: with one limit for all of
              them, the oldest, an address of a later run would outlive it in SQL }
            if GeoForgotten.Count < GEO_FORGOTTEN_MAX then
              GeoForgotten.AddObject(string(GeoCache[k].IP), TObject(PtrInt(Trunc(Limit * 1440))));
          end;
          Continue;
        end;
        if Alive <> k then
          GeoCache[Alive] := GeoCache[k];
        Inc(Alive);
      end;
      GeoCount := Alive;
      if MaintDroppedGeo > 0 then RebuildGeoIndex;
    finally LeaveCriticalSection(GeoCritSec); end;
  end;

  { the accounts of the demo recorder are counted in the same line (the script writes it into the
    console and the log when anything went) }
  if MaintDroppedRecorders > 0 then
    Rec := Format(', %d account(s) of the demo recorder emptied', [MaintDroppedRecorders])
  else
    Rec := '';
  if Hold <> HOLD_NONE then
    SetMaintReport(Format('cleanup: nothing trimmed - %s; %d unused profiles dropped%s, %d profiles left',
      [RetHoldText, MaintDroppedProfiles, Rec, MaintProfiles]))
  else
    SetMaintReport(Format('cleanup: %d addresses, %d names, %d computers, %d visits, %d locations and %d unused ' +
      'profiles dropped%s, %d profiles left',
      [MaintDroppedIPs, MaintDroppedNames, MaintDroppedHwids, MaintDroppedVisits, MaintDroppedGeo, MaintDroppedProfiles,
       Rec, MaintProfiles]));
  MaintChanged := (MaintDroppedIPs + MaintDroppedNames + MaintDroppedHwids + MaintDroppedVisits + MaintDroppedGeo +
    MaintDroppedProfiles + MaintDroppedRecorders) > 0;
end;

type
  TMaintThread = class(TThread)
  protected
    procedure Execute; override;
  end;

procedure TMaintThread.Execute;
begin
  GuardWorkerThread;
  try
    DoMaintenance(True);
  except
    try SetMaintReport('cleanup: it stopped with an error'); except end;
    MaintChanged := False;
  end;
  MaintDone := True;
  MaintRunning := False;
end;

{ The script asks once a minute; the library decides whether a day has passed and then runs the
  cleanup on a worker. The answer of a finished run (True: something was dropped, the report is in
  Get_Maintenance_Report) comes with the next question. Force runs it here and now, on the thread
  that asks and over every profile: the tests do that, the script never does. Engine = mysql: the
  first cleanup of a run waits for the first whole exchange with the shared database
  (RetFirstRound): the limits of the other servers read, the values a website set for all of them
  put into settings.ini. A run that never reaches the database never cleans. }
function Run_Maintenance(Force: Boolean): Boolean; cdecl;
begin
  Result := False;
  try
    if Force then
    begin
      if MaintRunning then Exit;
      MaintLast := Now;
      DoMaintenance(False);
      Result := MaintChanged;
      Exit;
    end;
    if MaintDone then
    begin
      MaintDone := False;
      Result := MaintChanged;
      Exit;
    end;
    if MaintRunning or ShuttingDown then Exit;
    if (MaintLast > 0) and (Now - MaintLast < 1) then Exit;
    if SharedEngine and not RetFirstRound then
    begin
      SetMaintReport('cleanup: waits for the first exchange with the shared database');
      Exit;
    end;
    MaintLast := Now;
    MaintRunning := True;
    try
      StartBackground(TMaintThread.Create(True));
    except
      MaintRunning := False;
    end;
  except
    ExportFailed('Run_Maintenance');
    Result := False;
  end;
end;

function Get_Maintenance_Report(): PChar; cdecl;
begin
  try
    EnterCriticalSection(MaintCS);
    try
      TempStringResult := MaintReport;
    finally LeaveCriticalSection(MaintCS); end;
  except
    ExportFailed('Get_Maintenance_Report');
    TempStringResult := '';
  end;
  Result := PChar(TempStringResult);
end;
