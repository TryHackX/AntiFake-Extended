{ ---------------------------------------------------------------------------------------
  AntiFake Extended - the plain calls the script may make.

  Nothing may leave an export as an exception: the script would be unloaded with the server
  still running. Every export catches what it may raise, answers empty (or "no", or -1) and
  names itself in the log (ExportFailed).
  --------------------------------------------------------------------------------------- }

{ settings.ini: its bytes are read here, for the hash a website compares before a change, and given
  to the parser of af_settings.inc. }
function Load_Settings(Path: PChar): Boolean; cdecl;
var
  Bad, Unknown: Integer;
  Text: AnsiString;
begin
  Result := False;
  try
    { the script reads its settings first thing, on the server's own thread }
    GameThread := GetCurrentThreadId;
    SetDefaultSettings;
    AfRememberSettingsFile('', '', 0);
    if (Path = nil) or (string(Path) = '') or not FileExists(string(Path)) then
    begin
      Settings.Message := 'no settings file, using the built-in values';
      Exit;
    end;
    if not AfReadFileBytes(string(Path), Text, AF_SETTINGS_MAX_BYTES) then
    begin
      Settings.Setup := 'settings.ini cannot be read';
      Settings.Message := Settings.Setup + ': the built-in values are used, nothing is cut, and a shared database gets ' +
        'nothing from this run';
      Exit;
    end;
    LoadSettingsText(Text, Settings, Bad, Unknown);
    AfRememberSettingsFile(ExpandFileName(string(Path)), AfSettingsHash(Text), Bad + Unknown);
    Settings.Loaded := True;
    Settings.Message := Format('settings read (%d out of range, %d unknown)', [Bad, Unknown]);
    if Settings.Setup <> '' then
      Settings.Message := Settings.Message + '; ' + Settings.Setup + ': this run works on the file alone, nothing is ' +
        'cut, and a shared database gets nothing from it';
    if Settings.NotKeys <> '' then Settings.Message := Settings.Message + '; not a key: ' + Settings.NotKeys;
    { the limits of keeping data that are empty or wrong, by name: nothing is cut until they are
      fixed }
    if Settings.RetBad <> [] then
      Settings.Message := Settings.Message + '; no valid value for ' + RetBadText(Settings) + ': trimming paused';
    Result := True;
  except
    ExportFailed('Load_Settings');
    Result := False;
  end;
end;

{ the script asks for the values it needs itself; the password and the Steam key are never
  handed out }
function Get_Setting_Int(Name: PChar): Integer; cdecl;
var
  K: string;
begin
  Result := -1;
  try
    K := LowerCase(Trim(string(Name)));
    if K = 'saveintervalminutes' then Result := Settings.SaveMinutes
    else if K = 'resultsperpage' then Result := Settings.ResultsPerPage
    else if K = 'tasktimeoutseconds' then Result := Settings.TaskTimeoutSeconds
    else if K = 'locatetimeoutseconds' then Result := Settings.LocateTimeoutSeconds
    else if K = 'admincommands' then Result := Ord(Settings.AdminCommands)
    else if K = 'playercommands' then Result := Ord(Settings.PlayerCommands)
    else if K = 'chatcommands' then Result := Ord(Settings.ChatCommands)
    else if K = 'geoenabled' then Result := Ord(Settings.GeoEnabled)
    else if K = 'maxlookups' then Result := Settings.GeoMaxLookups
    else if K = 'retryseconds' then Result := Settings.GeoRetrySeconds
    else if K = 'timeoutms' then Result := Settings.GeoTimeoutMs
    else if K = 'refreshdays' then Result := Settings.GeoRefreshDays
    else if K = 'geokeepdays' then Result := Settings.GeoKeepDays
    else if K = 'geotextplain' then Result := Ord(Settings.GeoTextPlain)
    else if K = 'visitkeepcount' then Result := Settings.VisitKeepCount
    else if K = 'visitkeepdays' then Result := Settings.VisitKeepDays
    else if K = 'visitcooldownminutes' then Result := Settings.VisitCooldownMinutes
    else if K = 'lastvisitsrows' then Result := Settings.LastVisitsRows
    else if K = 'commandcooldownseconds' then Result := Settings.CommandCooldownSeconds
    else if K = 'heavycooldownseconds' then Result := Settings.HeavyCooldownSeconds
    else if K = 'maxlistspersecond' then Result := Settings.MaxListsPerSecond
    else if K = 'publiccommands' then Result := Ord(Settings.PublicCommands)
    else if K = 'trace' then Result := Ord(Settings.Trace)
    else if K = 'logkeepdays' then Result := Settings.LogKeepDays
    else if K = 'linespertick' then Result := Settings.LinesPerTick
    else if K = 'maxqueuedlines' then Result := Settings.MaxQueuedLines
    else if K = 'activedays' then Result := Settings.ActiveDays
    else if K = 'journalseconds' then Result := Settings.JournalSeconds
    else if K = 'engine' then Result := Settings.MysqlEngine
    else if K = 'mysqlminutes' then Result := Settings.MysqlMinutes
    { the numbers of the other keys too, so every one of them can be asked for }
    else if K = 'mysqlport' then Result := Settings.MysqlPort
    else if K = 'mysqlserverid' then Result := Settings.MysqlServerId
    else if K = 'syncseconds' then Result := Settings.SyncSeconds
    else if K = 'mysqlcodepage' then Result := Settings.MysqlCodepage
    else if K = 'sharedsearch' then Result := Ord(Settings.SharedSearch)
    else if K = 'sharedlinks' then Result := Ord(Settings.SharedLinks)
    else if K = 'colormain' then Result := Settings.ColMain
    else if K = 'colorinfo' then Result := Settings.ColInfo
    else if K = 'colordata' then Result := Settings.ColData
    else if K = 'colorwarning' then Result := Settings.ColWarn
    else if K = 'colorerror' then Result := Settings.ColError
    else if K = 'colorgood' then Result := Settings.ColGood
    else if K = 'backuphours' then Result := Settings.BackupHours
    else if K = 'backupkeep' then Result := Settings.BackupKeep
    else if K = 'playervisits' then Result := Settings.CmdVisits
    else if K = 'playervisitstats' then Result := Settings.CmdVisitStats
    else if K = 'playervisitsof' then Result := Settings.CmdVisitsOf
    else if K = 'playerstatus' then Result := Settings.CmdStatus
    else if K = 'playernames' then Result := Settings.CmdNames
    else if K = 'playersteam' then Result := Settings.CmdStopSteam
    else if K = 'playerlocate' then Result := Settings.CmdLocate
    else if K = 'playerprofiles' then Result := Settings.CmdProfiles
    else if K = 'playersearch' then Result := Settings.CmdSearch
    else if K = 'playermulti' then Result := Settings.CmdMulti
    else if K = 'playerhelp' then Result := Settings.CmdHelp
    else if K = 'playerlastvisitors' then Result := Settings.CmdLastVisitors
    else if K = 'multiaccountnotice' then Result := Ord(Settings.MultiNotice)
    else if K = 'multiaccountminlinks' then Result := Settings.MultiMinLinks
    else if K = 'multiaccountbyaddress' then Result := Ord(Settings.MultiByAddress)
    else if K = 'multiaccountmaxlinks' then Result := Settings.MultiMaxLinks
    else if K = 'multiaccountreportscore' then Result := Settings.MultiReportScore
    else if K = 'multiaccountminsignals' then Result := Settings.MultiMinSignals
    else if K = 'multiaccountmaxshared' then Result := Settings.MultiMaxShared
    else if K = 'multiaccountmaxsharedcomputer' then Result := Settings.MultiMaxSharedPC
    else if K = 'steamenabled' then Result := Ord(Settings.SteamKey <> '')
    else if K = 'steamrefreshdays' then Result := Settings.SteamRefreshDays
    else if K = 'steambatchsize' then Result := Settings.SteamBatch
    else if K = 'steamtimeoutseconds' then Result := Settings.CurlTimeoutSeconds
    else if K = 'addressdays' then Result := Settings.AddressDays
    else if K = 'namedays' then Result := Settings.NameDays
    else if K = 'hwiddays' then Result := Settings.HwidDays
    else if K = 'maxaddresses' then Result := Settings.MaxAddresses
    else if K = 'profiledays' then Result := Settings.ProfileDays
    else if K = 'webcommands' then Result := Settings.WebCommands
    else if K = 'webstate' then Result := Ord(Settings.WebState)
    else if K = 'websettings' then Result := Ord(Settings.WebSettings)
    else if K = 'webverdicts' then Result := Ord(Settings.WebVerdicts)
    else if K = 'webretentionfloor' then Result := Settings.WebRetentionFloor
    else if K = 'loaded' then Result := Ord(Settings.Loaded)
    else Result := -1;
  except
    ExportFailed('Get_Setting_Int');
    Result := -1;
  end;
end;

{ exported for the tests, and useful for any text that comes from the web }
function Utf8_To_Console(Text: PChar): PChar; cdecl;
begin
  try
    TempStringResult := Utf8ToConsole(string(Text));
  except
    ExportFailed('Utf8_To_Console');
    TempStringResult := '';
  end;
  Result := PChar(TempStringResult);
end;

function Get_Setting_Str(Name: PChar): PChar; cdecl;
var
  K: string;
begin
  try
    K := LowerCase(Trim(string(Name)));
    if K = 'databasefile' then TempStringResult := Settings.DatabaseFile
    else if K = 'message' then TempStringResult := Settings.Message
    else TempStringResult := '';
  except
    ExportFailed('Get_Setting_Str');
    TempStringResult := '';
  end;
  Result := PChar(TempStringResult);
end;

var
  { a profile emptied by a rollback or by the cleanup may wait for the next new player; when
    the last look found none, the next new player does not read the whole list for one. The
    caller holds ProfilesCritSec, except Start_Load_Binary before its thread exists. }
  EmptyScanNeeded: Boolean = True;
  { how long the last reading of the database took, from Start_Load_Binary to the end of its
    thread, for the line the admins get after a /recompile: milliseconds, -1 while it runs. 32
    bits, so the game thread never reads half of what the load thread writes. }
  LoadStartMicro: Int64 = 0;
  LoadMillis: LongInt = -1;

type
  { the reading of af_file.inc, timed to its very end }
  TTimedLoadThread = class(TLoadThread)
  protected
    procedure Execute; override;
  end;

procedure TTimedLoadThread.Execute;
begin
  try
    inherited Execute;
  finally
    LoadMillis := LongInt((MicroClock - LoadStartMicro) div 1000);
  end;
end;

procedure Start_Load_Binary(FilePath: PChar); cdecl;
begin
  try
    if LoadInProgress then Exit;
    LoadInProgress := True; LoadComplete := False; LoadError := False; LoadFailed := False;
    LastWrite := False;
    { a database read now may bring profiles that were emptied before }
    EmptyScanNeeded := True;
    { the last load has finished its work (LoadInProgress went down at its end): this waits
      for the few lines of it that are left }
    if LoadThread <> nil then begin LoadThread.WaitFor; FreeAndNil(LoadThread); end;
    LoadMillis := -1;
    LoadStartMicro := MicroClock;
    LoadThread := TTimedLoadThread.Create(string(FilePath), Settings.MysqlEngine = ENGINE_MIRROR);
    LoadThread.Start;
  except
    ExportFailed('Start_Load_Binary');
    { no thread: the script is told the database could not be read, instead of waiting for
      it for ever (a thread that was made but not started is freed) }
    if LoadThread <> nil then
      try LoadThread.Free; except end;
    LoadThread := nil;
    LoadNote := 'the reading could not be started';
    LoadFailed := True;
    LoadError := True;
    LoadComplete := True;
    LoadInProgress := False;
  end;
end;

function Is_Load_Complete(): Boolean; cdecl;
begin
  try Result := LoadComplete; except Result := False; end;
end;

function Is_Load_Error(): Boolean; cdecl;
begin
  try Result := LoadError; except Result := False; end;
end;

function Is_Load_In_Progress(): Boolean; cdecl;
begin
  try Result := LoadInProgress; except Result := False; end;
end;

{ How long the last reading of the database took, in milliseconds: the script says it to the
  admins after a /recompile. Asked the moment the load says it is complete, before its thread
  has noted the end, it is the time until now - the same to a fraction of a millisecond. -1 when
  nothing was read yet. }
function Get_Load_Millis(): Integer; cdecl;
var
  T: Int64;
begin
  Result := -1;
  try
    T := LoadMillis;
    if (T < 0) and (LoadStartMicro > 0) then T := (MicroClock - LoadStartMicro) div 1000;
    if T > MaxInt then T := MaxInt;
    Result := Integer(T);
  except
    ExportFailed('Get_Load_Millis');
    Result := -1;
  end;
end;

{ the other exports are listed in af_main.pas }
exports
  Get_Load_Millis;

function Get_Profile_Count(): Integer; cdecl;
begin
  Result := 0;
  try
    LockProfiles;
    try Result := ProfileCount; finally UnlockProfiles; end;
  except
    ExportFailed('Get_Profile_Count');
  end;
end;

function Get_Profile_Active_Name(Index: Integer): PChar; cdecl;
begin
  try
    LockProfiles;
    try TempStringResult := GetProfileActiveName(Index); finally UnlockProfiles; end;
  except
    ExportFailed('Get_Profile_Active_Name');
    TempStringResult := '';
  end;
  Result := PChar(TempStringResult);
end;

function Get_Profile_Active_Steam(Index: Integer): PChar; cdecl;
begin
  try
    LockProfiles;
    try TempStringResult := GetProfileActiveSteam(Index); finally UnlockProfiles; end;
  except
    ExportFailed('Get_Profile_Active_Steam');
    TempStringResult := '';
  end;
  Result := PChar(TempStringResult);
end;

function Get_Profile_Active_HWID(Index: Integer): PChar; cdecl;
begin
  try
    LockProfiles;
    try TempStringResult := GetProfileActiveHWID(Index); finally UnlockProfiles; end;
  except
    ExportFailed('Get_Profile_Active_HWID');
    TempStringResult := '';
  end;
  Result := PChar(TempStringResult);
end;

function Get_Profile_Register_Time(Index: Integer): PChar; cdecl;
begin
  try
    LockProfiles;
    try
      if (Index >= 0) and (Index < ProfileCount) then
        TempStringResult := FloatToStr(Profiles[Index].Profile.RegisterTime)
      else TempStringResult := '0';
    finally UnlockProfiles; end;
  except
    ExportFailed('Get_Profile_Register_Time');
    TempStringResult := '0';
  end;
  Result := PChar(TempStringResult);
end;

function Get_Profile_Last_Played(Index: Integer): PChar; cdecl;
begin
  try
    LockProfiles;
    try
      if (Index >= 0) and (Index < ProfileCount) then
        TempStringResult := FloatToStr(Profiles[Index].Profile.LastPlayedTime)
      else TempStringResult := '0';
    finally UnlockProfiles; end;
  except
    ExportFailed('Get_Profile_Last_Played');
    TempStringResult := '0';
  end;
  Result := PChar(TempStringResult);
end;

function Get_Profile_Time_Played(Index: Integer): PChar; cdecl;
begin
  try
    LockProfiles;
    try
      if (Index >= 0) and (Index < ProfileCount) then
        TempStringResult := IntToStr(Profiles[Index].Profile.TimePlayed)
      else TempStringResult := '0';
    finally UnlockProfiles; end;
  except
    ExportFailed('Get_Profile_Time_Played');
    TempStringResult := '0';
  end;
  Result := PChar(TempStringResult);
end;

function Get_Profile_Time_Spectator(Index: Integer): PChar; cdecl;
begin
  try
    LockProfiles;
    try
      if (Index >= 0) and (Index < ProfileCount) then
        TempStringResult := IntToStr(Profiles[Index].Profile.TimeOnSpectator)
      else TempStringResult := '0';
    finally UnlockProfiles; end;
  except
    ExportFailed('Get_Profile_Time_Spectator');
    TempStringResult := '0';
  end;
  Result := PChar(TempStringResult);
end;

{ The play time goes into the journal like a login, so a server that stops without a full write
  loses a minute of it at most. The scripts before 2.2.1 call this every minute for every player,
  and at a change of team and at a leave (the script of today sends Add_Time_Sample): it never
  waits more than a moment for the lock. When a worker holds the profiles longer, the seconds wait
  in a short list (QueuePlayTime) and go in as soon as anybody takes the profiles - nothing is
  lost and the script need not ask again. Only when 64 accounts are waiting at once does it wait
  for the lock after all. }
procedure Add_Profile_Time(Index, TimePlayed, TimeSpectator: Integer); cdecl;
begin
  try
    if Index < 0 then Exit;
    if not GrabProfiles(20) then
    begin
      if QueuePlayTime(Index, TimePlayed, TimeSpectator) then Exit;
      LockProfiles;
    end;
    try
      ApplyPlayTime(Index, TimePlayed, TimeSpectator, Now);
    finally UnlockProfiles; end;
  except
    ExportFailed('Add_Profile_Time');
  end;
end;

{ the seconds of the entry that says V, played until At; the caller holds ProfilesCritSec }
procedure AddOtherTime(var Arr: TBinaryOtherDataArray; const V: string; Played, Spectator: Integer; At: Double);
var
  j: Integer;
begin
  if V = '' then Exit;
  for j := 0 to High(Arr) do
    if GetOtherDataString(Arr[j]) = V then
    begin
      Inc(Arr[j].TimePlayed, Played);
      Inc(Arr[j].TimeOnSpectator, Spectator);
      Arr[j].LastUsedDate := At;
      Exit;
    end;
end;

{ The same for one entry of an account, found by what it says: its place in the list changes when
  something is taken back or thrown away by the cleanup. For the scripts before 2.2.1 and the
  tests, like Add_Profile_Time. }
procedure Update_Other_Time_Value(Index, Kind: Integer; Value: PChar; TimePlayed, TimeSpectator: Integer); cdecl;
var
  V: string;
begin
  try
    { an entry holds MAX_STRING_LEN letters: a longer value is found by what was kept of it }
    V := Copy(string(Value), 1, MAX_STRING_LEN);
    if V = '' then Exit;
    if not GrabProfiles(20) then Exit;
    try
      if (Index < 0) or (Index >= ProfileCount) then Exit;
      SharedTouch(Index);
      case Kind of
        KIND_NAME: AddOtherTime(Profiles[Index].OtherNames, V, TimePlayed, TimeSpectator, Now);
        KIND_STEAM: AddOtherTime(Profiles[Index].OtherSteams, V, TimePlayed, TimeSpectator, Now);
        KIND_HWID: AddOtherTime(Profiles[Index].OtherHWIDs, V, TimePlayed, TimeSpectator, Now);
        KIND_IP: AddOtherTime(Profiles[Index].OtherIPs, V, TimePlayed, TimeSpectator, Now);
      end;
      MarkDirty(Index);
    finally UnlockProfiles; end;
  except
    ExportFailed('Update_Other_Time_Value');
  end;
end;

{ a sample of Add_Time_Sample, into the account; the caller holds ProfilesCritSec }
procedure ApplyTimeSample(const S: TPendingSample);
begin
  if (S.Index < 0) or (S.Index >= ProfileCount) then Exit;
  ApplyPlayTime(S.Index, S.Played, S.Spectator, S.At);
  AddOtherTime(Profiles[S.Index].OtherNames, S.Name, S.Played, S.Spectator, S.At);
  AddOtherTime(Profiles[S.Index].OtherSteams, S.Steam, S.Played, S.Spectator, S.At);
  AddOtherTime(Profiles[S.Index].OtherHWIDs, S.Hwid, S.Played, S.Spectator, S.At);
  AddOtherTime(Profiles[S.Index].OtherIPs, S.IP, S.Played, S.Spectator, S.At);
  NoteVisitLocked(S.Index, S.VisitName, S.Hwid, S.IP, S.Played + S.Spectator, S.At, S.Conf, S.Flags, S.Country);
end;

{ One sample of the play time of a player (every minute, at a change of team, at a leave) in one
  call: the seconds of the account, of the name, Steam id, computer and address the last login
  wrote, and the visit under VisitName. The game thread waits 20 ms at most for the location and the
  lock together; when a worker holds the profiles longer, the sample waits whole, with its moment,
  and goes in when anybody takes the profiles next (64 at most: then it waits for the lock after
  all). Play and spectating stay apart. }
procedure Add_Time_Sample(Index: Integer; Name, Steam, Hwid, IP, VisitName: PChar; TimePlayed, TimeSpectator: Integer); cdecl;
var
  S: TPendingSample;
  Start: Int64;
  GeoIdx, Left: Integer;
  Where: string;
begin
  try
    if Index < 0 then Exit;
    Start := MicroClock;
    S.Index := Index;
    S.Played := TimePlayed;
    S.Spectator := TimeSpectator;
    S.At := Now;
    { an entry holds MAX_STRING_LEN letters: a longer value is found by what was kept of it }
    S.Name := Copy(string(Name), 1, MAX_STRING_LEN);
    S.Steam := Copy(string(Steam), 1, MAX_STRING_LEN);
    S.Hwid := Copy(string(Hwid), 1, MAX_STRING_LEN);
    S.IP := Copy(string(IP), 1, MAX_STRING_LEN);
    S.VisitName := string(VisitName);
    S.Conf := 0;
    S.Flags := 0;
    S.Country := '';
    Where := '';
    if GrabLock(GeoCritSec, 20) then
    try
      GeoIdx := FindGeoIndex(S.IP);
      S.Conf := VisitConfidence(GeoIdx, S.Flags, S.Country, Where);
    finally LeaveCriticalSection(GeoCritSec); end;
    Left := 20 - Integer((MicroClock - Start) div 1000);
    if Left < 0 then Left := 0;
    if not GrabProfiles(Left) then
    begin
      SampleApply := @ApplyTimeSample;
      if QueueSample(S) then Exit;
      LockProfiles;
    end;
    try
      ApplyTimeSample(S);
    finally UnlockProfiles; end;
  except
    ExportFailed('Add_Time_Sample');
  end;
end;

function Find_Profile_By_Steam(SteamID: PChar): Integer; cdecl;
var
  P: Integer;
  S: string;
begin
  Result := -1;
  try
    S := Copy(string(SteamID), 1, MAX_STRING_LEN);
    if S = '' then Exit;
    LockProfiles;
    try
      P := IndexFirst(SteamIndex, S);
      if P >= 0 then Result := Integer(PtrInt(SteamIndex.Objects[P]));
      if (Result < 0) or (Result >= ProfileCount) then Result := -1;
    finally UnlockProfiles; end;
  except
    ExportFailed('Find_Profile_By_Steam');
    Result := -1;
  end;
end;

function Find_Profile_By_HWID(HWID: PChar): Integer; cdecl;
var
  P: Integer;
  S: string;
begin
  Result := -1;
  try
    S := Copy(string(HWID), 1, MAX_STRING_LEN);
    if S = '' then Exit;
    LockProfiles;
    try
      P := IndexFirst(HwidIndex, S);
      if P >= 0 then Result := Integer(PtrInt(HwidIndex.Objects[P]));
      if (Result < 0) or (Result >= ProfileCount) then Result := -1;
    finally UnlockProfiles; end;
  except
    ExportFailed('Find_Profile_By_HWID');
    Result := -1;
  end;
end;

const
  { the address of the demo recorder of a server (AutoRecord = 1 in server.ini) }
  RECORDER_IP = '0.0.0.0';

{ The demo recorder sits in a slot as a human player ("DEMO") with the Steam id of the server, no
  computer and the address 0.0.0.0. Both together, never the name: no real client joins from
  0.0.0.0, and every real client has a computer. }
function IsRecorderLogin(const Hwid, IP: string): Boolean;
begin
  Result := (IP = RECORDER_IP) and (Hwid = '');
end;

{ The account of a player whose Steam account is not known, from the computer: first one without a
  Steam account of its own - of several the one this computer was used on last, then the lowest
  number. An account with a Steam account belongs to somebody: it is taken in the same order, but
  only when there is no other one and the player has no Steam (WithSteam False). -1 for none. The
  caller holds ProfilesCritSec. }
function AccountOfComputer(const Hwid: string; WithSteam: Boolean): Integer;
var
  i, j, k: Integer;
  Used, BestUsed: Double;
  Own, BestOwn, Better: Boolean;
begin
  Result := -1;
  BestUsed := 0;
  BestOwn := False;
  j := IndexFirst(HwidIndex, Hwid);
  while (j >= 0) and (j < HwidIndex.Count) and (HwidIndex[j] = Hwid) do
  begin
    i := Integer(PtrInt(HwidIndex.Objects[j]));
    Inc(j);
    if (i < 0) or (i >= ProfileCount) then Continue;
    Own := Length(Profiles[i].OtherSteams) > 0;
    if Own and WithSteam then Continue;
    Used := 0;
    for k := 0 to High(Profiles[i].OtherHWIDs) do
      if GetOtherDataString(Profiles[i].OtherHWIDs[k]) = Hwid then Used := Profiles[i].OtherHWIDs[k].LastUsedDate;
    if Result < 0 then Better := True
    else if Own <> BestOwn then Better := BestOwn
    else if Used <> BestUsed then Better := Used > BestUsed
    else Better := i < Result;
    if not Better then Continue;
    Result := i;
    BestUsed := Used;
    BestOwn := Own;
  end;
end;

{ Which account a player is, on every join and every change of name, on the game thread: the
  Steam account, or else the computer (AccountOfComputer). Nothing known: a new account. The
  number returned is the place of the account in the list, which never moves while the server
  runs. }
procedure ForgetVerdictsOf(Index: Integer); forward;

function Login_Player(Name, SteamID, HWID, IP: PChar; IncLoginCount: Boolean): Integer; cdecl;
var
  i, j, FoundIdx: Integer;
  SName, SSteam, SHWID, SIP: string;
  ShouldInc: Boolean;
begin
  Result := -1;
  try
    { an entry keeps MAX_STRING_LEN letters: a longer value, stored cut, would never match the whole
      one again and make a new entry at every join }
    SName := Copy(string(Name), 1, MAX_STRING_LEN);
    SSteam := Copy(string(SteamID), 1, MAX_STRING_LEN);
    SHWID := Copy(string(HWID), 1, MAX_STRING_LEN);
    SIP := Copy(string(IP), 1, MAX_STRING_LEN);
    if Settings.Trace then TraceStep('Login_Player in: ' + SName + ' hwid ' + SHWID);
    if (SSteam = 'S0') or (SSteam = '0') then SSteam := '';

    LoginResult_Flags := 0; LoginResult_NameIdx := -1; LoginResult_SteamIdx := -1; LoginResult_HWIDIdx := -1; LoginResult_IPIdx := -1;
    LoginRestIdx := -1;
    LoginRest[KIND_NAME] := ''; LoginRest[KIND_STEAM] := ''; LoginRest[KIND_HWID] := ''; LoginRest[KIND_IP] := '';
    { the demo recorder of the server (no computer, the address 0.0.0.0, which no real client joins
      from) never gets an account; the script leaves it out as well (IsDemoRecorder) }
    if IsRecorderLogin(SHWID, SIP) then Exit;
    LockProfiles;
    try
      { the Steam account and the computer are looked up in the sorted indexes: this runs on the
        game thread and under the lock, no place to read every profile and every entry of it }
      FoundIdx := -1;
      if SSteam <> '' then begin
        j := IndexFirst(SteamIndex, SSteam);
        if j >= 0 then begin
          i := Integer(PtrInt(SteamIndex.Objects[j]));
          if (i >= 0) and (i < ProfileCount) then FoundIdx := i;
        end;
      end;

      { an empty HWID matches every profile that has one, so it must not be searched for }
      if (FoundIdx < 0) and (SHWID <> '') then FoundIdx := AccountOfComputer(SHWID, SSteam <> '');

      if FoundIdx < 0 then begin
        { a profile emptied by a rollback or by the cleanup is reused before the list grows -
          not with Engine = mysql, where its number may belong to an account of the shared
          database. The list is read only while there may be one. }
        if not SharedEngine and EmptyScanNeeded then
        begin
          for i := 0 to ProfileCount - 1 do
            if ProfileIsEmpty(i) then begin FoundIdx := i; Break; end;
          if FoundIdx < 0 then EmptyScanNeeded := False;
        end;
        if FoundIdx < 0 then begin
          Inc(ProfileCount);
          { the list grows by a quarter: by 100 it would be moved (megabytes of it, on the game
            thread) at every hundredth new player }
          if ProfileCount > Length(Profiles) then
            SetLength(Profiles, ProfileCount + ProfileCount div 4 + 100);
          FoundIdx := ProfileCount - 1;
        end;
        { a new account starts empty: what a slot held before (an emptied account, or an older
          database read over this one) must not come with it - its visits, its Steam data }
        FillChar(Profiles[FoundIdx].Profile, SizeOf(TBinaryProfile), 0);
        SetLength(Profiles[FoundIdx].OtherNames, 0); SetLength(Profiles[FoundIdx].OtherSteams, 0);
        SetLength(Profiles[FoundIdx].OtherHWIDs, 0); SetLength(Profiles[FoundIdx].OtherIPs, 0);
        SetLength(Profiles[FoundIdx].Visits, 0);
        FillChar(Profiles[FoundIdx].Steam, SizeOf(TSteamInfo), 0);
        { nor a decision about the number left over from before (Engine = local or mirror;
          with the shared database a number is never given again) }
        ForgetVerdictsOf(FoundIdx);
        Profiles[FoundIdx].Profile.RegisterTime := Now;
        LoginResult_Flags := LoginResult_Flags or 16;
      end;
      SharedTouch(FoundIdx);

      { only a profile that really has no date gets one: a broken date is left alone, so it does
        not quietly become "registered today" }
      if (Profiles[FoundIdx].Profile.RegisterTime = 0) and (Profiles[FoundIdx].Profile.LastPlayedTime = 0) then
        Profiles[FoundIdx].Profile.RegisterTime := Now;

      Profiles[FoundIdx].Profile.LastPlayedTime := Now;

      { empty values are not data: they would make every later player with an empty field
        look like the same account }
      { a value that was there and active is not counted without IncLoginCount (bits 1, 2, 4, 8 of
        LoginResult_Flags: added now, counted as 1) - kept for Count_Login_Rest }
      if SName <> '' then begin
        ShouldInc := IncLoginCount or (SName <> GetProfileActiveName(FoundIdx));
        LoginResult_NameIdx := UpdateOrAddOther(FoundIdx, KIND_NAME, SName, ShouldInc);
        if not ShouldInc and ((LoginResult_Flags and 1) = 0) then LoginRest[KIND_NAME] := SName;
      end;

      if SSteam <> '' then begin
        ShouldInc := IncLoginCount or (SSteam <> GetProfileActiveSteam(FoundIdx));
        LoginResult_SteamIdx := UpdateOrAddOther(FoundIdx, KIND_STEAM, SSteam, ShouldInc);
        if not ShouldInc and ((LoginResult_Flags and 2) = 0) then LoginRest[KIND_STEAM] := SSteam;
      end;

      if SHWID <> '' then begin
        ShouldInc := IncLoginCount or (SHWID <> GetProfileActiveHWID(FoundIdx));
        LoginResult_HWIDIdx := UpdateOrAddOther(FoundIdx, KIND_HWID, SHWID, ShouldInc);
        if not ShouldInc and ((LoginResult_Flags and 4) = 0) then LoginRest[KIND_HWID] := SHWID;
      end;

      if SIP <> '' then begin
        ShouldInc := IncLoginCount or (SIP <> GetProfileActiveIP(FoundIdx));
        LoginResult_IPIdx := UpdateOrAddOther(FoundIdx, KIND_IP, SIP, ShouldInc);
        if not ShouldInc and ((LoginResult_Flags and 8) = 0) then LoginRest[KIND_IP] := SIP;
      end;
      LoginRestIdx := FoundIdx;

      if SName <> '' then SetProfileActiveName(FoundIdx, SName);
      if SSteam <> '' then SetProfileActiveSteam(FoundIdx, SSteam);
      if SHWID <> '' then SetProfileActiveHWID(FoundIdx, SHWID);
      if SIP <> '' then SetProfileActiveIP(FoundIdx, SIP);

      Result := FoundIdx;
    finally UnlockProfiles; end;
    if Settings.Trace then TraceStep('Login_Player out');
  except
    ExportFailed('Login_Player');
    Result := -1;
  end;
end;

{ what the last Login_Player did: 0-3 the place of the name, Steam id, computer and address in
  their lists, 4 the flags (1 new name, 2 new Steam id, 4 new computer, 8 new address, 16 new
  account) }
function Get_Login_Result(Field: Integer): Integer; cdecl;
begin
  try
    case Field of
      0: Result := LoginResult_NameIdx;
      1: Result := LoginResult_SteamIdx;
      2: Result := LoginResult_HWIDIdx;
      3: Result := LoginResult_IPIdx;
      4: Result := LoginResult_Flags;
    else Result := -1;
    end;
  except
    Result := -1;
  end;
end;

procedure RemoveOtherData(var Arr: TBinaryOtherDataArray; Index: Integer);
var k: Integer;
begin
  if (Index < 0) or (Index >= Length(Arr)) then Exit;
  for k := Index to Length(Arr) - 2 do
    Arr[k] := Arr[k+1];
  SetLength(Arr, Length(Arr) - 1);
end;

{ what the admins decided about an account that is gone, or that a new player is about to
  take, means nothing any more. With Engine = mysql an emptied number is never given to
  anybody else, and the decisions belong to the shared database. The caller holds
  ProfilesCritSec. }
procedure ForgetVerdictsOf(Index: Integer);
var
  k, n: Integer;
begin
  if SharedEngine then Exit;
  n := 0;
  for k := 0 to VerdictCount - 1 do
    if (Verdicts[k].A <> Index) and (Verdicts[k].B <> Index) then
    begin
      if n <> k then Verdicts[n] := Verdicts[k];
      Inc(n);
    end;
  if n = VerdictCount then Exit;
  VerdictCount := n;
  RebuildVerdictIndex;
  VerdictsDirty := True;
end;

{ the entry of this list used last, for the active name, computer or address after the one
  that was active went; '' when the list is empty }
function NewestOtherValue(const Arr: TBinaryOtherDataArray): string;
var
  k, Best: Integer;
begin
  Result := '';
  Best := -1;
  for k := 0 to High(Arr) do
    if (Best < 0) or (Arr[k].LastUsedDate >= Arr[Best].LastUsedDate) then Best := k;
  if Best >= 0 then Result := GetOtherDataString(Arr[Best]);
end;

{ A correction moved a player into ProfileIdx. Login_Player has counted there the values it added or
  that were not the active ones; this counts the ones that were active there (LoginRest), so every
  value of the login is counted exactly once (a second Login_Player with IncLoginCount would count
  the first ones twice). Only right after the Login_Player that found ProfileIdx. The number of
  values counted. }
function Count_Login_Rest(ProfileIdx: Integer): Integer; cdecl;
var
  k: Integer;
begin
  Result := 0;
  try
    LockProfiles;
    try
      if (ProfileIdx < 0) or (ProfileIdx >= ProfileCount) or (ProfileIdx <> LoginRestIdx) then Exit;
      SharedTouch(ProfileIdx);
      for k := KIND_NAME to KIND_IP do
        if LoginRest[k] <> '' then
        begin
          UpdateOrAddOther(ProfileIdx, k, LoginRest[k], True);
          LoginRest[k] := '';
          Inc(Result);
        end;
      LoginRestIdx := -1;
      MarkDirty(ProfileIdx);
    finally UnlockProfiles; end;
  except
    ExportFailed('Count_Login_Rest');
    Result := 0;
  end;
end;

{ After an entry went out, the newest one left carries the mark of the last use again -
  exactly one in a list that is not empty, as before the login that added the other (its date and
  count were never touched by it). The caller holds ProfilesCritSec. }
procedure MarkLastUsedNewest(var Arr: TBinaryOtherDataArray);
var
  k, Best: Integer;
begin
  Best := -1;
  for k := 0 to High(Arr) do
  begin
    Arr[k].LastUsed := 0;
    if (Best < 0) or (Arr[k].LastUsedDate >= Arr[Best].LastUsedDate) then Best := k;
  end;
  if Best >= 0 then Arr[Best].LastUsed := 1;
end;

{ The script asks for this when a join turned out to be another account (a correction): what
  that join added to the old account goes again - with Flags as Login_Player gave them, 1 the
  name, 4 the computer, 8 the address - and what it only counted is counted back. A Steam id is
  never taken back (the script does not pass it). }
procedure Rollback_Profile_Changes(ProfileIdx: Integer; Name, HWID, IP: PChar; Flags: Integer); cdecl;
var
  i, FoundIdx: Integer;
  SName, SHWID, SIP, Key: string;
begin
  try
    SName := Copy(string(Name), 1, MAX_STRING_LEN);
    SHWID := Copy(string(HWID), 1, MAX_STRING_LEN);
    SIP := Copy(string(IP), 1, MAX_STRING_LEN);
    if Settings.Trace then TraceStep('Rollback in: profile ' + IntToStr(ProfileIdx));

    LockProfiles;
    try
      if (ProfileIdx < 0) or (ProfileIdx >= ProfileCount) then Exit;
      SharedTouch(ProfileIdx);

      FoundIdx := -1;
      if SName <> '' then
        for i := 0 to Length(Profiles[ProfileIdx].OtherNames) - 1 do
          if GetOtherDataString(Profiles[ProfileIdx].OtherNames[i]) = SName then begin FoundIdx := i; Break; end;

      if FoundIdx >= 0 then begin
         if (Flags and 1) <> 0 then begin
            RemoveOtherData(Profiles[ProfileIdx].OtherNames, FoundIdx);
            MarkFirstUsed(Profiles[ProfileIdx].OtherNames);
            MarkLastUsedNewest(Profiles[ProfileIdx].OtherNames);
         end else begin
            if Profiles[ProfileIdx].OtherNames[FoundIdx].LoginCount > 0 then
               Dec(Profiles[ProfileIdx].OtherNames[FoundIdx].LoginCount);
         end;
      end;

      FoundIdx := -1;
      if SHWID <> '' then
        for i := 0 to Length(Profiles[ProfileIdx].OtherHWIDs) - 1 do
          if GetOtherDataString(Profiles[ProfileIdx].OtherHWIDs[i]) = SHWID then begin FoundIdx := i; Break; end;

      if FoundIdx >= 0 then begin
         if (Flags and 4) <> 0 then begin
            RemoveOtherData(Profiles[ProfileIdx].OtherHWIDs, FoundIdx);
            MarkFirstUsed(Profiles[ProfileIdx].OtherHWIDs);
            MarkLastUsedNewest(Profiles[ProfileIdx].OtherHWIDs);
            IndexRemove(HwidIndex, SHWID, ProfileIdx);
            { the account showed a computer it no longer has }
            if GetProfileActiveHWID(ProfileIdx) = Copy(SHWID, 1, 31) then
              SetProfileActiveHWID(ProfileIdx, NewestOtherValue(Profiles[ProfileIdx].OtherHWIDs));
         end else begin
            if Profiles[ProfileIdx].OtherHWIDs[FoundIdx].LoginCount > 0 then
               Dec(Profiles[ProfileIdx].OtherHWIDs[FoundIdx].LoginCount);
         end;
      end;

      FoundIdx := -1;
      if SIP <> '' then
        for i := 0 to Length(Profiles[ProfileIdx].OtherIPs) - 1 do
          if GetOtherDataString(Profiles[ProfileIdx].OtherIPs[i]) = SIP then begin FoundIdx := i; Break; end;

      if FoundIdx >= 0 then begin
         if (Flags and 8) <> 0 then begin
            RemoveOtherData(Profiles[ProfileIdx].OtherIPs, FoundIdx);
            MarkFirstUsed(Profiles[ProfileIdx].OtherIPs);
            MarkLastUsedNewest(Profiles[ProfileIdx].OtherIPs);
            IndexRemove(IpIndex, SIP, ProfileIdx);
            IndexRemove(Net24Index, Net24Of(SIP), ProfileIdx);
            { and an address it no longer has }
            if GetProfileActiveIP(ProfileIdx) = Copy(SIP, 1, 23) then
              SetProfileActiveIP(ProfileIdx, NewestOtherValue(Profiles[ProfileIdx].OtherIPs));
         end else begin
            if Profiles[ProfileIdx].OtherIPs[FoundIdx].LoginCount > 0 then
               Dec(Profiles[ProfileIdx].OtherIPs[FoundIdx].LoginCount);
         end;
      end;

      { the counts in the header follow the lists (a Dec of a count that is 0 already would make it
        65535) }
      CountOthers(Profiles[ProfileIdx], Profiles[ProfileIdx].Profile);

      if (SName <> '') and (GetProfileActiveName(ProfileIdx) = SName) then
      begin
        { the name used last before it; never an empty one, which is what showed up as an
          empty row in "list profiles" }
        Key := NewestOtherValue(Profiles[ProfileIdx].OtherNames);
        if Key <> '' then SetProfileActiveName(ProfileIdx, Key);
      end;
      if ProfileIsEmpty(ProfileIdx) then
      begin
        { nothing is left: the next new player takes this number, with nothing of this one }
        FillChar(Profiles[ProfileIdx].Profile, SizeOf(TBinaryProfile), 0);
        SetLength(Profiles[ProfileIdx].Visits, 0);
        FillChar(Profiles[ProfileIdx].Steam, SizeOf(TSteamInfo), 0);
        ForgetVerdictsOf(ProfileIdx);
        EmptyScanNeeded := True;
      end;
      MarkDirty(ProfileIdx);
    finally UnlockProfiles; end;
  except
    ExportFailed('Rollback_Profile_Changes');
  end;
end;

{$I af_maint.inc}

var
  { A full write was asked for while one was running. That one had passed some accounts before they
    changed, and with the journal off (or full) nothing else keeps those changes: Cleanup writes
    once more; any write that starts later takes them anyway. }
  SaveAgain: Boolean = False;
  SaveAgainPath: string = '';

{ A full write, on the game thread only. Nothing is written before the database has been read
  completely: a server stopped (or a script reloaded) while the reading runs would otherwise
  write the empty memory over the file, and the next start would read that. After a load that
  failed, what is in memory is not the database either. }
function StartSave(const FilePath: string; Asker, Session: Integer): Boolean;
var
  Restoring: Boolean;
begin
  Result := False;
  if SaveInProgress then
  begin
    SaveAgain := True;
    SaveAgainPath := FilePath;
    Exit;
  end;
  if LoadError then begin SaveError := True; SaveComplete := True; Exit; end;
  if not LoadComplete or LoadInProgress then Exit;
  { an admin puts a copy in place of the file right now (Restore_Backup): this write would put
    the memory over it. Taken under the lock the restore takes, so one of the two waits. }
  EnterCriticalSection(JournalCS);
  try
    Restoring := RestoreRunning;
    if not Restoring then SaveInProgress := True;
  finally LeaveCriticalSection(JournalCS); end;
  if Restoring then begin SaveError := True; SaveComplete := True; Exit; end;
  SaveAgain := False;
  SaveComplete := False; SaveError := False;
  try
    { the last write has finished its work (SaveInProgress went down at its end): this waits
      for the few lines of it that are left }
    if SaveThread <> nil then begin SaveThread.WaitFor; FreeAndNil(SaveThread); end;
    SaveThread := TSaveThread.Create(FilePath, Asker, Session);
    SaveThread.Start;
  except
    { no thread: nothing is being written, and the script may try again (a thread that was
      made but not started is freed) }
    if SaveThread <> nil then
      try SaveThread.Free; except end;
    SaveThread := nil;
    SaveInProgress := False;
    SaveError := True;
    SaveComplete := True;
    raise;
  end;
  Result := True;
end;

procedure Start_Save_Binary(FilePath: PChar); cdecl;
begin
  try
    StartSave(string(FilePath), 0, 0);
  except
    ExportFailed('Start_Save_Binary');
  end;
end;

{ /storage save: the same write, and Slot hears how it went. False when a write is running
  already, or the database is still being read or could not be read (then nothing may be
  written over it). }
function Start_Save_For(FilePath: PChar; Slot: Integer): Boolean; cdecl;
begin
  Result := False;
  try
    Result := StartSave(string(FilePath), Slot, SessionOf(Slot));
  except
    ExportFailed('Start_Save_For');
    Result := False;
  end;
end;

{ the database was read from MySQL, the journal was put on top of the file, or there was no file
  yet (Engine = local): True once, and the script writes the file from it }
function Save_After_Load(): Boolean; cdecl;
begin
  try
    Result := SaveAfterLoad and LoadComplete and not LoadInProgress and not LoadError;
    if Result then SaveAfterLoad := False;
  except
    Result := False;
  end;
end;

{ the next line of how something in the background ended, "slot|color|text", '' for none.
  Slot 0 is every admin in the game and the console (Multi_Notice), CONSOLE_SLOT the console
  alone. The script calls it every tick, so it also frees the background threads that have
  finished, and starts a full write that one of them waits for. }
function Notice_Line(): PChar; cdecl;
begin
  TempStringResult := '';
  try
    SweepBackground(4);
    if SaveWanted and not SaveInProgress then
      try
        StartSave(CurrentDbPath, 0, 0);
      finally SaveWanted := False; end;
    if NoticeList <> nil then
    begin
      EnterCriticalSection(NoticeCS);
      try
        if NoticeList.Count > 0 then
        begin
          TempStringResult := NoticeList[0];
          NoticeList.Delete(0);
        end;
      finally LeaveCriticalSection(NoticeCS); end;
    end;
  except
    ExportFailed('Notice_Line');
    TempStringResult := '';
  end;
  Result := PChar(TempStringResult);
end;

{ where the database was read from at start (and whether it was moved there first), '' when
  there was nothing to say }
function Get_Load_Note(): PChar; cdecl;
begin
  try
    TempStringResult := MoveNote;
    if LoadNote <> '' then
    begin
      if TempStringResult <> '' then TempStringResult := TempStringResult + '; ';
      TempStringResult := TempStringResult + LoadNote;
    end;
  except
    ExportFailed('Get_Load_Note');
    TempStringResult := '';
  end;
  Result := PChar(TempStringResult);
end;

{ What waits for an admin, in one line; '' when nothing does. The script asks once a second and shows
  it once to every admin in the game, also to one who comes an hour later. }
function Admin_Warning(): PChar; cdecl;
var
  Twin: Boolean;
begin
  TempStringResult := '';
  try
    if LoadFailed then
      TempStringResult := 'AntiFake could not read its database: nobody gets an account. /storage says why.'
    else if Settings.Setup <> '' then
      TempStringResult := 'settings.ini: ' + Settings.Setup + ' - this server uses its file alone.'
    else if Settings.RetBad <> [] then
      TempStringResult := 'settings.ini: a limit of [Retention] has no valid value, so nothing is cut (/storage retention).'
    else if SharedPaused(Twin) then
    begin
      if Twin then
        TempStringResult := Format('Another running server has MysqlServerId = %d too: give each its own and start both again.',
          [Settings.MysqlServerId])
      else
        TempStringResult := 'The shared database went back to an older copy, nothing is exchanged: start every server again.';
    end;
  except
    ExportFailed('Admin_Warning');
    TempStringResult := '';
  end;
  Result := PChar(TempStringResult);
end;

{ a line the script writes to the console, kept in logs/antifake/antifake.log as well }
procedure Log_Line(Text: PChar); cdecl;
begin
  try
    LogEvent(string(Text));
  except
    { the log itself failed: there is nowhere to say so }
  end;
end;

function Is_Save_Complete(): Boolean; cdecl;
begin
  try Result := SaveComplete; except Result := False; end;
end;

function Is_Save_Error(): Boolean; cdecl;
begin
  try Result := SaveError; except Result := False; end;
end;

function Is_Save_In_Progress(): Boolean; cdecl;
begin
  try Result := SaveInProgress; except Result := False; end;
end;

var
  { the addresses whose place had a "?" and were asked about again since the library started }
  GeoAskedAgain: TStringList = nil;

{ A letter of a place that an older version lost is a "?" in it ("Poland, ?wilcza"). Such a place is
  asked about again once per start of the library, not only after RefreshDays: a place that really
  has a sign the console cannot show keeps its "?" and is not asked about over and over. Under
  GeoCritSec. }
function GeoAskAgain(Idx: Integer; const SIP: string): Boolean;
begin
  Result := False;
  if (Pos('?', string(GeoCache[Idx].City)) = 0) and (Pos('?', string(GeoCache[Idx].Region)) = 0) and
     (Pos('?', string(GeoCache[Idx].Country)) = 0) then Exit;
  if GeoAskedAgain = nil then
  begin
    GeoAskedAgain := TStringList.Create;
    GeoAskedAgain.Sorted := True;
  end;
  if GeoAskedAgain.IndexOf(SIP) >= 0 then Exit;
  GeoAskedAgain.Add(SIP);
  Result := True;
end;

procedure Check_And_Update_Geo(IP: PChar); cdecl;
var
  SIP: string;
  Idx: Integer;
  NeedsUpdate: Boolean;
begin
  try
    SIP := string(IP);
    if IsLocalAddress(SIP) then Exit;

    NeedsUpdate := False;

    { called at every join and once a minute for whoever is here, on the game thread: it asks again
      a minute later rather than wait }
    if not GrabLock(GeoCritSec, 5) then
    begin
      if Settings.Trace then TraceStep('geo check of ' + SIP + ': busy, asked again in a minute');
      Exit;
    end;
    try
      Idx := FindGeoIndex(SIP);
      if Idx = -1 then NeedsUpdate := True
      else if (Now - GeoCache[Idx].LastUpdated) > Settings.GeoRefreshDays then NeedsUpdate := True
      else if GeoAskAgain(Idx, SIP) then NeedsUpdate := True;
      if Settings.Trace then
        if Idx = -1 then
          TraceStep('geo check of ' + SIP + ': not known yet')
        else if NeedsUpdate then
          TraceStep('geo check of ' + SIP + ': ' + TraceBytes(string(GeoCache[Idx].City)) + ', asked again')
        else
          TraceStep('geo check of ' + SIP + ': ' + TraceBytes(string(GeoCache[Idx].City)) + ', kept');
    finally
      LeaveCriticalSection(GeoCritSec);
    end;

    if NeedsUpdate then
      StartGeoLookup(SIP);
  except
    ExportFailed('Check_And_Update_Geo');
  end;
end;

{ "Europe, Poland, Mazovia, Warsaw"; a part the lookup did not know is left out instead of
  leaving ", ," behind }
function Get_Geo_String(IP: PChar): PChar; cdecl;
var
  Idx: Integer;
  SIP: string;

  procedure Part(const S: string);
  begin
    if S = '' then Exit;
    if TempStringResult <> '' then TempStringResult := TempStringResult + ', ';
    TempStringResult := TempStringResult + S;
  end;

begin
  TempStringResult := '';
  try
    SIP := string(IP);
    if IsLocalAddress(SIP) then
      TempStringResult := 'Local network'
    else if not GrabLock(GeoCritSec, 5) then
      TempStringResult := 'Locating...'
    else
      try
        Idx := FindGeoIndex(SIP);
        if Idx <> -1 then
        begin
          Part(string(GeoCache[Idx].Continent));
          Part(string(GeoCache[Idx].Country));
          Part(string(GeoCache[Idx].Region));
          Part(string(GeoCache[Idx].City));
          if TempStringResult = '' then TempStringResult := 'Unknown';
        end
        { drawing a table never starts a lookup: the join asks for an address once, and a page
          that is redrawn (or paged through) would otherwise ask again and again }
        else if GeoPending.IndexOf(SIP) >= 0 then
          TempStringResult := 'Locating...'
        else
          TempStringResult := 'Unknown';
      finally
        LeaveCriticalSection(GeoCritSec);
      end;
  except
    ExportFailed('Get_Geo_String');
    TempStringResult := '';
  end;
  Result := PChar(TempStringResult);
end;
