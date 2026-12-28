{ ---------------------------------------------------------------------------------------
  AntiFake Extended - settings.ini: the defaults, the reading and the two ways to ask for a value.
  --------------------------------------------------------------------------------------- }

{ Two rows instead of the whole matrix: the distance only ever needs the row above and the
  one being filled, so a pair of 20-letter nicks wants 2 x 21 numbers, not 441 - and the
  fuzzy search compares one name against every profile there is. }
function LevenshteinDistance(S1, S2: string): Integer;
var
  Len1, Len2, i, j, Cost, Prev, Temp: Integer;
  Row: array of Integer;
begin
  Len1 := Length(S1);
  Len2 := Length(S2);
  if Len1 = 0 then Exit(Len2);
  if Len2 = 0 then Exit(Len1);
  Row := nil;
  SetLength(Row, Len2 + 1);
  for j := 0 to Len2 do Row[j] := j;
  for i := 1 to Len1 do
  begin
    Prev := Row[0];          { the value above and to the left }
    Row[0] := i;
    for j := 1 to Len2 do
    begin
      Temp := Row[j];
      if S1[i] = S2[j] then Cost := 0 else Cost := 1;
      Row[j] := Min(Min(Row[j] + 1, Row[j - 1] + 1), Prev + Cost);
      Prev := Temp;
    end;
  end;
  Result := Row[Len2];
end;

{ the limits of how long data is kept, by their numbers (the retention in effect, below) }
const
  RET_ADDRESS_DAYS = 0;
  RET_MAX_ADDRESSES = 1;
  RET_NAME_DAYS = 2;
  RET_HWID_DAYS = 3;
  RET_VISIT_DAYS = 4;
  RET_VISIT_COUNT = 5;
  RET_GEO_DAYS = 6;
  RET_KEYS: array[0..6] of string = ('AddressDays', 'MaxAddresses', 'NameDays', 'HwidDays', 'VisitKeepDays',
    'VisitKeepCount', 'GeoKeepDays');

{ ---------------- settings ---------------- }

{ Every value of S as it is without settings.ini. 2.2.0 reads into a record of its own as well
  (a change from the website is read on trial before it is written), so the parser fills the
  record it is given; Settings is the one the library runs on. }
procedure SetDefaultSettingsTo(var S: TAntiFakeSettings);
var
  k: Integer;
begin
  S.RetBad := [];
  for k := 0 to High(S.RetTypo) do S.RetTypo[k] := '';
  S.Setup := '';
  S.NotKeys := '';
  S.GeoEnabled := True;
  S.GeoMaxLookups := DEF_GEO_MAX_LOOKUPS;
  S.GeoRetrySeconds := DEF_GEO_RETRY_SECONDS;
  S.GeoTimeoutMs := DEF_GEO_TIMEOUT_MS;
  S.GeoRefreshDays := DEF_GEO_REFRESH_DAYS;
  S.GeoKeepDays := DEF_GEO_KEEP_DAYS;
  S.GeoTextPlain := False;
  S.VisitKeepCount := DEF_VISIT_KEEP_COUNT;
  S.VisitKeepDays := DEF_VISIT_KEEP_DAYS;
  S.VisitCooldownMinutes := DEF_VISIT_COOLDOWN_MINUTES;
  S.LastVisitsRows := 500;
  S.CommandCooldownSeconds := 3;
  S.HeavyCooldownSeconds := 10;
  S.MaxListsPerSecond := 3;
  S.PublicCommands := True;
  S.Trace := False;
  S.LogKeepDays := 0;
  S.LinesPerTick := 4;
  S.MaxQueuedLines := 200;
  S.ActiveDays := DEF_ACTIVE_DAYS;
  S.MysqlEngine := ENGINE_BIN;
  S.MysqlHost := '';
  S.MysqlPort := 3306;
  S.MysqlDatabase := 'soldat';
  S.MysqlUser := '';
  S.MysqlPassword := '';
  S.MysqlServerKey := '';
  S.MysqlServerId := 1;
  S.MysqlMinutes := 60;
  S.SyncSeconds := 3;
  S.MysqlCodepage := 1250;
  S.SharedSearch := False;
  S.SharedLinks := False;
  S.ColMain := $F0E68C;
  S.ColInfo := $87CEEB;
  S.ColData := $C0C0C0;
  S.ColWarn := $FFD700;
  S.ColError := $FF6347;
  S.ColGood := $66CC66;
  S.JournalSeconds := 10;
  S.BackupHours := 24;
  S.BackupKeep := 7;
  S.CmdVisits := 1;
  S.CmdVisitStats := 2;
  S.CmdVisitsOf := 0;
  S.CmdStatus := 1;
  S.CmdNames := 1;
  S.CmdStopSteam := 1;
  S.CmdLocate := 1;
  S.CmdProfiles := 0;
  S.CmdSearch := 0;
  S.CmdMulti := 0;
  S.CmdHelp := 2;
  S.CmdLastVisitors := 2;
  S.MultiNotice := True;
  S.MultiMinLinks := 1;
  S.MultiByAddress := True;
  S.MultiReportScore := 55;
  S.MultiMinSignals := 1;
  S.MultiMaxLinks := 25;
  S.MultiMaxShared := 20;
  S.MultiMaxSharedPC := 200;
  S.SteamKey := '';
  S.SteamRefreshDays := DEF_STEAM_REFRESH_DAYS;
  S.SteamBatch := DEF_STEAM_BATCH;
  S.CurlPath := 'curl';
  S.CurlTimeoutSeconds := 10;
  S.AddressDays := DEF_ADDRESS_DAYS;
  S.NameDays := DEF_NAME_DAYS;
  S.HwidDays := DEF_HWID_DAYS;
  S.MaxAddresses := DEF_MAX_ADDRESSES;
  S.ProfileDays := DEF_PROFILE_DAYS;
  S.SaveMinutes := DEF_SAVE_MINUTES;
  S.ResultsPerPage := DEF_RESULTS_PER_PAGE;
  S.TaskTimeoutSeconds := DEF_TASK_TIMEOUT_SECONDS;
  S.LocateTimeoutSeconds := DEF_LOCATE_TIMEOUT_SECONDS;
  S.AdminCommands := True;
  S.PlayerCommands := False;
  S.ChatCommands := False;
  S.DatabaseFile := 'nickreg/antifake.dat';
  S.WebState := True;
  S.WebSettings := False;
  S.WebVerdicts := False;
  S.WebRetentionFloor := DEF_WEB_RETENTION_FLOOR;
  S.Loaded := False;
  S.Message := '';
end;

procedure SetDefaultSettings;
begin
  SetDefaultSettingsTo(Settings);
end;

function SettingBool(const V: string; Def: Boolean): Boolean;
var
  L: string;
begin
  L := LowerCase(Trim(V));
  if (L = '1') or (L = 'yes') or (L = 'true') or (L = 'on') then Result := True
  else if (L = '0') or (L = 'no') or (L = 'false') or (L = 'off') then Result := False
  else Result := Def;
end;

{ the same, and a word that is neither is counted with the values out of range }
function SettingBool(const V: string; Def: Boolean; var Bad: Integer): Boolean;
var
  L: string;
begin
  Result := SettingBool(V, Def);
  L := LowerCase(Trim(V));
  if (L <> '') and (L <> '1') and (L <> 'yes') and (L <> 'true') and (L <> 'on') and
     (L <> '0') and (L <> 'no') and (L <> 'false') and (L <> 'off') then Inc(Bad);
end;

{ off / self / all, or 0 / 1 / 2 for anybody who prefers numbers }
function SettingScope(const V: string; Def: Integer; var Bad: Integer): Integer;
var
  T: string;
begin
  T := LowerCase(Trim(V));
  if (T = 'off') or (T = 'no') or (T = 'none') or (T = '0') then Result := 0
  else if (T = 'self') or (T = 'own') or (T = 'me') or (T = '1') then Result := 1
  else if (T = 'all') or (T = 'yes') or (T = 'anybody') or (T = '2') then Result := 2
  else
  begin
    Result := Def;
    if T <> '' then Inc(Bad);
  end;
end;

{ a colour written as RRGGBB, with or without a # or a 0x in front }
function SettingColor(const V: string; Def: Integer; var Bad: Integer): Integer;
var
  T: string;
  n: Int64;
begin
  Result := Def;
  T := Trim(V);
  if T = '' then Exit;
  if Copy(T, 1, 1) = '#' then Delete(T, 1, 1)
  else if (Copy(LowerCase(T), 1, 2) = '0x') then Delete(T, 1, 2)
  else if Copy(T, 1, 1) = '$' then Delete(T, 1, 1);
  if not TryStrToInt64('$' + T, n) then
  begin
    Inc(Bad);
    Exit;
  end;
  if (n < 0) or (n > $FFFFFF) then
  begin
    Inc(Bad);
    Exit;
  end;
  Result := Integer(n);
end;

{ An empty value says nothing and keeps the default. Text that is no number used to become
  Def - 1, which was taken without a word whenever it was inside the range ("SyncSeconds = x"
  gave 2); now it is counted and the default is kept, like a number out of range. }
function SettingInt(const V: string; Def, Lo, Hi: Integer; var Bad: Integer): Integer;
var
  T: string;
begin
  Result := Def;
  T := Trim(V);
  if T = '' then Exit;
  if not TryStrToInt(T, Result) or (Result < Lo) or (Result > Hi) then
  begin
    Inc(Bad);
    Result := Def;
  end;
end;

{ AF-01: a limit of how long data is kept (Key: its number in RET_KEYS). A valid number is taken;
  an empty value or one that is no valid number keeps the default as SettingInt does, but marks
  the key in Held, and the cutting waits for a fixed value (RetentionHold) - a typo never cuts
  more than was meant. A later valid line of the key takes the mark back. }
function SettingRet(const V: string; Def, Lo, Hi: Integer; var Bad: Integer; var Held: TAntiFakeRetBad; Key: Integer): Integer;
var
  T: string;
begin
  T := Trim(V);
  if (T <> '') and TryStrToInt(T, Result) and (Result >= Lo) and (Result <= Hi) then
  begin
    Exclude(Held, Key);
    Exit;
  end;
  if T <> '' then Inc(Bad);
  Include(Held, Key);
  Result := Def;
end;

{ a password or a key: the spaces around it are not part of it, and one that has to begin or
  end with a space is written in double quotes }
function SettingSecret(const V: string): string;
begin
  Result := Trim(V);
  if (Length(Result) >= 2) and (Result[1] = '"') and (Result[Length(Result)] = '"') then
    Result := Copy(Result, 2, Length(Result) - 2);
end;

{ a Steam Web API key is letters and digits (Steam hands out 32 of them) }
function SettingKeyOk(const S: string): Boolean;
var
  k: Integer;
begin
  Result := True;
  for k := 1 to Length(S) do
    if not (S[k] in ['0'..'9', 'A'..'Z', 'a'..'z']) then
    begin
      Result := False;
      Exit;
    end;
end;

{ settings.ini: sections are only a comment here, the key alone decides. Every key this knows is
  either one a website may change (AF_SETTINGS_ALLOWED, af_setedit.inc) or one it never changes
  (AF_SETTINGS_NEVER below): tests/afcore.pas reads this procedure and checks both lists. }
procedure ApplySettingTo(var S: TAntiFakeSettings; const Key, Value: string; var Bad, Unknown: Integer);
var
  K: string;
begin
  K := LowerCase(Trim(Key));
  if K = 'databasefile' then
    S.DatabaseFile := {$IFDEF UNIX}StringReplace(Trim(Value), '\', '/', [rfReplaceAll]){$ELSE}Trim(Value){$ENDIF}
  else if K = 'saveintervalminutes' then S.SaveMinutes := SettingInt(Value, DEF_SAVE_MINUTES, 1, 1440, Bad)
  else if K = 'resultsperpage' then S.ResultsPerPage := SettingInt(Value, DEF_RESULTS_PER_PAGE, 3, 30, Bad)
  else if K = 'tasktimeoutseconds' then S.TaskTimeoutSeconds := SettingInt(Value, DEF_TASK_TIMEOUT_SECONDS, 5, 600, Bad)
  else if K = 'locatetimeoutseconds' then S.LocateTimeoutSeconds := SettingInt(Value, DEF_LOCATE_TIMEOUT_SECONDS, 5, 600, Bad)
  else if K = 'admincommands' then S.AdminCommands := SettingBool(Value, True, Bad)
  else if K = 'playercommands' then S.PlayerCommands := SettingBool(Value, False, Bad)
  else if K = 'chatcommands' then S.ChatCommands := SettingBool(Value, False, Bad)
  else if K = 'enabled' then S.GeoEnabled := SettingBool(Value, True, Bad)
  else if K = 'maxlookups' then S.GeoMaxLookups := SettingInt(Value, DEF_GEO_MAX_LOOKUPS, 1, 32, Bad)
  else if K = 'retryseconds' then S.GeoRetrySeconds := SettingInt(Value, DEF_GEO_RETRY_SECONDS, 10, 86400, Bad)
  else if K = 'timeoutms' then S.GeoTimeoutMs := SettingInt(Value, DEF_GEO_TIMEOUT_MS, 500, 60000, Bad)
  else if K = 'refreshdays' then S.GeoRefreshDays := SettingInt(Value, DEF_GEO_REFRESH_DAYS, 1, 3650, Bad)
  { the limits of how long data is kept, with their numbers of RET_KEYS (6, 5, 4, 0, 2, 3, 1) }
  else if K = 'geokeepdays' then S.GeoKeepDays := SettingRet(Value, DEF_GEO_KEEP_DAYS, 0, 3650, Bad, S.RetBad, 6)
  else if K = 'geotextplain' then S.GeoTextPlain := SettingBool(Value, False, Bad)
  else if K = 'visitkeepcount' then S.VisitKeepCount := SettingRet(Value, DEF_VISIT_KEEP_COUNT, 0, MAX_VISITS_HARD, Bad, S.RetBad, 5)
  else if K = 'visitkeepdays' then S.VisitKeepDays := SettingRet(Value, DEF_VISIT_KEEP_DAYS, 0, 3650, Bad, S.RetBad, 4)
  else if K = 'visitcooldownminutes' then S.VisitCooldownMinutes := SettingInt(Value, DEF_VISIT_COOLDOWN_MINUTES, 0, 1440, Bad)
  else if K = 'lastvisitsrows' then S.LastVisitsRows := SettingInt(Value, 500, 10, 5000, Bad)
  else if K = 'commandcooldownseconds' then S.CommandCooldownSeconds := SettingInt(Value, 3, 0, 120, Bad)
  else if K = 'heavycooldownseconds' then S.HeavyCooldownSeconds := SettingInt(Value, 10, 0, 600, Bad)
  else if K = 'maxlistspersecond' then S.MaxListsPerSecond := SettingInt(Value, 3, 1, 60, Bad)
  else if K = 'publiccommands' then S.PublicCommands := SettingBool(Value, True, Bad)
  else if K = 'trace' then S.Trace := SettingBool(Value, False, Bad)
  { a value out of the range is 0 as well: a typo deletes nothing }
  else if K = 'logkeepdays' then S.LogKeepDays := SettingInt(Value, 0, 0, 3650, Bad)
  else if K = 'linespertick' then S.LinesPerTick := SettingInt(Value, 4, 1, 10, Bad)
  else if K = 'maxqueuedlines' then S.MaxQueuedLines := SettingInt(Value, 200, 20, 2000, Bad)
  else if K = 'activedays' then S.ActiveDays := SettingInt(Value, DEF_ACTIVE_DAYS, 0, 3650, Bad)
  else if K = 'journalseconds' then S.JournalSeconds := SettingInt(Value, 10, 0, 3600, Bad)
  else if K = 'engine' then
  begin
    if LowerCase(Trim(Value)) = 'mirror' then S.MysqlEngine := ENGINE_MIRROR
    else if (LowerCase(Trim(Value)) = 'mysql') or (LowerCase(Trim(Value)) = 'shared') then S.MysqlEngine := ENGINE_MYSQL
    else if (LowerCase(Trim(Value)) = 'local') or (LowerCase(Trim(Value)) = 'bin') or (LowerCase(Trim(Value)) = 'file') then
      S.MysqlEngine := ENGINE_BIN
    else begin S.MysqlEngine := ENGINE_BIN; if Trim(Value) <> '' then Inc(Bad); end;
  end
  else if K = 'mysqlhost' then S.MysqlHost := Trim(Value)
  else if K = 'mysqlport' then S.MysqlPort := SettingInt(Value, 3306, 1, 65535, Bad)
  else if K = 'mysqldatabase' then S.MysqlDatabase := Trim(Value)
  else if K = 'mysqluser' then S.MysqlUser := Trim(Value)
  else if K = 'mysqlpassword' then S.MysqlPassword := SettingSecret(Value)
  else if K = 'mysqlserverkey' then S.MysqlServerKey := SettingSecret(Value)
  else if K = 'mysqlserverid' then S.MysqlServerId := SettingInt(Value, 1, 1, 100000, Bad)
  else if K = 'mysqlminutes' then S.MysqlMinutes := SettingInt(Value, 60, 1, 10080, Bad)
  else if K = 'syncseconds' then S.SyncSeconds := SettingInt(Value, 3, 1, 60, Bad)
  else if K = 'mysqlcodepage' then S.MysqlCodepage := SettingInt(Value, 1250, 0, 65535, Bad)
  else if K = 'sharedsearch' then S.SharedSearch := SettingBool(Value, False, Bad)
  else if K = 'sharedlinks' then S.SharedLinks := SettingBool(Value, False, Bad)
  else if K = 'colormain' then S.ColMain := SettingColor(Value, $F0E68C, Bad)
  else if K = 'colorinfo' then S.ColInfo := SettingColor(Value, $87CEEB, Bad)
  else if K = 'colordata' then S.ColData := SettingColor(Value, $C0C0C0, Bad)
  else if K = 'colorwarning' then S.ColWarn := SettingColor(Value, $FFD700, Bad)
  else if K = 'colorerror' then S.ColError := SettingColor(Value, $FF6347, Bad)
  else if K = 'colorgood' then S.ColGood := SettingColor(Value, $66CC66, Bad)
  else if K = 'backuphours' then S.BackupHours := SettingInt(Value, 24, 0, 8760, Bad)
  else if K = 'backupkeep' then S.BackupKeep := SettingInt(Value, 7, 1, 100, Bad)
  else if K = 'playervisits' then S.CmdVisits := SettingScope(Value, 1, Bad)
  else if K = 'playervisitstats' then S.CmdVisitStats := SettingScope(Value, 2, Bad)
  else if K = 'playervisitsof' then S.CmdVisitsOf := SettingScope(Value, 0, Bad)
  else if K = 'playerstatus' then S.CmdStatus := SettingScope(Value, 1, Bad)
  else if K = 'playernames' then S.CmdNames := SettingScope(Value, 1, Bad)
  else if K = 'playersteam' then S.CmdStopSteam := SettingScope(Value, 1, Bad)
  else if K = 'playerlocate' then S.CmdLocate := SettingScope(Value, 1, Bad)
  else if K = 'playerprofiles' then S.CmdProfiles := SettingScope(Value, 0, Bad)
  else if K = 'playersearch' then S.CmdSearch := SettingScope(Value, 0, Bad)
  else if K = 'playermulti' then S.CmdMulti := SettingScope(Value, 0, Bad)
  else if K = 'playerhelp' then S.CmdHelp := SettingScope(Value, 2, Bad)
  else if K = 'playerlastvisitors' then S.CmdLastVisitors := SettingScope(Value, 2, Bad)
  else if K = 'multiaccountnotice' then S.MultiNotice := SettingBool(Value, True, Bad)
  else if K = 'multiaccountminlinks' then S.MultiMinLinks := SettingInt(Value, 1, 1, 100, Bad)
  else if K = 'multiaccountbyaddress' then S.MultiByAddress := SettingBool(Value, True, Bad)
  else if K = 'multiaccountmaxlinks' then S.MultiMaxLinks := SettingInt(Value, 25, 1, 500, Bad)
  else if K = 'multiaccountreportscore' then S.MultiReportScore := SettingInt(Value, 55, 1, 100, Bad)
  { a pair has four signals at most (computer, Steam, address or network, name): 5 and 6 asked
    for more than there is, and nobody was ever reported; they mean all four }
  else if K = 'multiaccountminsignals' then S.MultiMinSignals := Min(4, SettingInt(Value, 1, 1, 6, Bad))
  else if K = 'multiaccountmaxshared' then S.MultiMaxShared := SettingInt(Value, 20, 2, 1000, Bad)
  else if K = 'multiaccountmaxsharedcomputer' then S.MultiMaxSharedPC := SettingInt(Value, 200, 2, 5000, Bad)
  { the names of the keys are read without their section, so the Steam ones carry it }
  { a key in double quotes (as a password may be written) was taken with its quotes. One with
    anything but letters and digits in it would change the address curl asks: it is counted
    with the values out of range and left out (the Steam part stays off) - and never shown. }
  else if K = 'steamapikey' then
  begin
    S.SteamKey := SettingSecret(Value);
    if not SettingKeyOk(S.SteamKey) then
    begin
      Inc(Bad);
      S.SteamKey := '';
    end;
  end
  else if K = 'steamrefreshdays' then S.SteamRefreshDays := SettingInt(Value, DEF_STEAM_REFRESH_DAYS, 1, 365, Bad)
  else if K = 'steambatchsize' then S.SteamBatch := SettingInt(Value, DEF_STEAM_BATCH, 1, 100, Bad)
  else if K = 'steamcurlpath' then S.CurlPath := Trim(Value)
  { at most 30: a question to Steam that hangs is waited for that long, and every second of it
    is a second the end of the server may have to wait }
  else if K = 'steamtimeoutseconds' then S.CurlTimeoutSeconds := SettingInt(Value, 10, 2, 30, Bad)
  else if K = 'addressdays' then S.AddressDays := SettingRet(Value, DEF_ADDRESS_DAYS, 0, 3650, Bad, S.RetBad, 0)
  else if K = 'namedays' then S.NameDays := SettingRet(Value, DEF_NAME_DAYS, 0, 3650, Bad, S.RetBad, 2)
  else if K = 'hwiddays' then S.HwidDays := SettingRet(Value, DEF_HWID_DAYS, 0, 3650, Bad, S.RetBad, 3)
  else if K = 'maxaddresses' then S.MaxAddresses := SettingRet(Value, DEF_MAX_ADDRESSES, 0, 1000, Bad, S.RetBad, 1)
  else if K = 'profiledays' then S.ProfileDays := SettingInt(Value, DEF_PROFILE_DAYS, 0, 3650, Bad)
  { [Website], 2.2.0 }
  else if K = 'webstate' then S.WebState := SettingBool(Value, True, Bad)
  else if K = 'websettings' then S.WebSettings := SettingBool(Value, False, Bad)
  else if K = 'webverdicts' then S.WebVerdicts := SettingBool(Value, False, Bad)
  else if K = 'webretentionfloor' then S.WebRetentionFloor := SettingInt(Value, DEF_WEB_RETENTION_FLOOR, 1, 3650, Bad)
  else
    Inc(Unknown);
end;

{ The value of a line without the comment behind it. The README writes the settings as
  "Engine = mirror   ; local | mirror | mysql", and that comment used to become part of the
  value: an Engine nobody knew, a SteamApiKey of "; empty = ...". A comment starts at a ';'
  that follows a space or a tab, or at a ';' right after the '='. A value that has to keep
  such a ';' (a password) is written in double quotes, and the closing quote ends it. }
function SettingValueOf(const Raw: string): string;
var
  p: Integer;
begin
  Result := Trim(Raw);
  if Result = '' then Exit;
  if Result[1] = '"' then
  begin
    p := Pos('"', Copy(Result, 2, Length(Result)));
    if p > 0 then Result := Copy(Result, 1, p + 1);
    Exit;
  end;
  if Result[1] = ';' then
  begin
    Result := '';
    Exit;
  end;
  for p := 2 to Length(Result) do
    if (Result[p] = ';') and ((Result[p - 1] = ' ') or (Result[p - 1] = #9)) then
    begin
      Result := TrimRight(Copy(Result, 1, p - 1));
      Exit;
    end;
end;

{ a word of settings.ini as a message shows it: its letters, digits and _, 40 of them at most }
function SettingWord(const S: string): string;
var
  k: Integer;
begin
  Result := '';
  for k := 1 to Length(S) do
    if (S[k] in ['0'..'9', 'A'..'Z', 'a'..'z', '_']) and (Length(Result) < 40) then Result := Result + S[k];
end;

{ The text of settings.ini into S, the way 2.1.1 read the file: the lines as TStringList splits
  them (CR, LF or both; a UTF-8 BOM is taken off and the text after it turned into the code page
  of the system, as LoadFromFile did), the defaults first, then every line that sets a key, the
  last one of a key winning. Bad counts the values out of range, Unknown the keys nobody knows.
  What needs the whole file is settled at the end: S.Setup and the mistyped limits. }
procedure LoadSettingsText(const Text: AnsiString; var S: TAntiFakeSettings; out Bad, Unknown: Integer);
var
  L, Strange: TStringList;
  M: TMemoryStream;
  i, k, Eq, WasBad, WasUnknown: Integer;
  Line, Key, Val, EngineWord, IdWord: string;
  EngineBad, IdBad: Boolean;
  Seen: TAntiFakeRetBad;
begin
  Bad := 0;
  Unknown := 0;
  EngineWord := '';
  IdWord := '';
  EngineBad := False;
  IdBad := False;
  Seen := [];
  SetDefaultSettingsTo(S);
  L := TStringList.Create;
  Strange := TStringList.Create;
  M := TMemoryStream.Create;
  try
    if Text <> '' then M.WriteBuffer(Text[1], Length(Text));
    M.Position := 0;
    L.LoadFromStream(M);
    for i := 0 to L.Count - 1 do
    begin
      Line := Trim(L[i]);
      if (Line = '') or (Line[1] = ';') or (Line[1] = '#') or (Line[1] = '[') then Continue;
      Eq := Pos('=', Line);
      if Eq < 2 then Continue;
      Key := Copy(Line, 1, Eq - 1);
      Val := SettingValueOf(Copy(Line, Eq + 1, Length(Line)));
      WasBad := Bad;
      WasUnknown := Unknown;
      ApplySettingTo(S, Key, Val, Bad, Unknown);
      Key := Trim(Key);
      if Unknown > WasUnknown then
      begin
        Key := SettingWord(Key);
        if Strange.Count < 3 then
        begin
          if S.NotKeys <> '' then S.NotKeys := S.NotKeys + ', ';
          if Key = '' then S.NotKeys := S.NotKeys + '?' else S.NotKeys := S.NotKeys + Key;
        end;
        Strange.Add(Key);
      end
      else if SameText(Key, 'Engine') then
      begin
        EngineBad := Bad > WasBad;
        EngineWord := SettingWord(Val);
      end
      else if SameText(Key, 'MysqlServerId') then
      begin
        IdBad := (Bad > WasBad) or (Val = '');
        IdWord := SettingWord(Val);
      end
      else
        for k := 0 to High(RET_KEYS) do
          if SameText(Key, RET_KEYS[k]) then Include(Seen, k);
    end;
    if Strange.Count > 3 then S.NotKeys := S.NotKeys + ', ...';
    { a name that is no key, one or two letters away from a limit the file has no line for: that
      limit was meant, and it has no valid value }
    for i := 0 to Strange.Count - 1 do
      for k := 0 to High(RET_KEYS) do
        if not (k in (Seen + S.RetBad)) and
           (LevenshteinDistance(LowerCase(Strange[i]), LowerCase(RET_KEYS[k])) <= 2) then
        begin
          Include(S.RetBad, k);
          S.RetTypo[k] := Strange[i];
        end;
    if EngineBad then
      S.Setup := 'Engine = ' + EngineWord + ' is none of local, mirror, mysql'
    else if IdBad and (S.MysqlEngine <> ENGINE_BIN) then
      S.Setup := 'MysqlServerId = ' + IdWord + ' is not a number from 1 to 100000';
    if S.Setup <> '' then S.MysqlEngine := ENGINE_BIN;
  finally
    M.Free;
    Strange.Free;
    L.Free;
  end;
end;

{ The keys of ApplySettingTo a website never changes (PLAN 5.4): it may show them (Secret: only
  whether one is set), and a change of one takes the file and a new start of the script. }
type
  TAfNeverKey = record
    Section, Key: string;
    Secret: Boolean;
  end;

const
  AF_SETTINGS_NEVER: array[0..50] of TAfNeverKey = (
    (Section: 'General'; Key: 'DatabaseFile'; Secret: False),
    (Section: 'General'; Key: 'SaveIntervalMinutes'; Secret: False),
    (Section: 'Storage'; Key: 'JournalSeconds'; Secret: False),
    (Section: 'Storage'; Key: 'BackupHours'; Secret: False),
    (Section: 'Storage'; Key: 'BackupKeep'; Secret: False),
    (Section: 'MySQL'; Key: 'Engine'; Secret: False),
    (Section: 'MySQL'; Key: 'MysqlHost'; Secret: False),
    (Section: 'MySQL'; Key: 'MysqlPort'; Secret: False),
    (Section: 'MySQL'; Key: 'MysqlDatabase'; Secret: False),
    (Section: 'MySQL'; Key: 'MysqlUser'; Secret: True),
    (Section: 'MySQL'; Key: 'MysqlPassword'; Secret: True),
    (Section: 'MySQL'; Key: 'MysqlServerKey'; Secret: False),
    (Section: 'MySQL'; Key: 'MysqlServerId'; Secret: False),
    (Section: 'MySQL'; Key: 'MysqlMinutes'; Secret: False),
    (Section: 'MySQL'; Key: 'SyncSeconds'; Secret: False),
    (Section: 'MySQL'; Key: 'MysqlCodepage'; Secret: False),
    (Section: 'MySQL'; Key: 'SharedSearch'; Secret: False),
    (Section: 'MySQL'; Key: 'SharedLinks'; Secret: False),
    (Section: 'Commands'; Key: 'AdminCommands'; Secret: False),
    (Section: 'Commands'; Key: 'PlayerCommands'; Secret: False),
    (Section: 'Commands'; Key: 'ChatCommands'; Secret: False),
    (Section: 'Commands'; Key: 'PublicCommands'; Secret: False),
    (Section: 'Commands'; Key: 'CommandCooldownSeconds'; Secret: False),
    (Section: 'Commands'; Key: 'HeavyCooldownSeconds'; Secret: False),
    (Section: 'Commands'; Key: 'MaxListsPerSecond'; Secret: False),
    (Section: 'Commands'; Key: 'LinesPerTick'; Secret: False),
    (Section: 'Commands'; Key: 'MaxQueuedLines'; Secret: False),
    (Section: 'Commands'; Key: 'ResultsPerPage'; Secret: False),
    (Section: 'Commands'; Key: 'TaskTimeoutSeconds'; Secret: False),
    (Section: 'Commands'; Key: 'LocateTimeoutSeconds'; Secret: False),
    (Section: 'Colors'; Key: 'ColorMain'; Secret: False),
    (Section: 'Colors'; Key: 'ColorInfo'; Secret: False),
    (Section: 'Colors'; Key: 'ColorData'; Secret: False),
    (Section: 'Colors'; Key: 'ColorWarning'; Secret: False),
    (Section: 'Colors'; Key: 'ColorError'; Secret: False),
    (Section: 'Colors'; Key: 'ColorGood'; Secret: False),
    (Section: 'Diagnostics'; Key: 'Trace'; Secret: False),
    (Section: 'Diagnostics'; Key: 'LogKeepDays'; Secret: False),
    (Section: 'Geo'; Key: 'MaxLookups'; Secret: False),
    (Section: 'Geo'; Key: 'RetrySeconds'; Secret: False),
    (Section: 'Geo'; Key: 'TimeoutMs'; Secret: False),
    (Section: 'Geo'; Key: 'GeoTextPlain'; Secret: False),
    (Section: 'Steam'; Key: 'SteamApiKey'; Secret: True),
    (Section: 'Steam'; Key: 'SteamBatchSize'; Secret: False),
    (Section: 'Steam'; Key: 'SteamCurlPath'; Secret: False),
    (Section: 'Steam'; Key: 'SteamTimeoutSeconds'; Secret: False),
    (Section: 'Retention'; Key: 'ProfileDays'; Secret: False),
    (Section: 'Website'; Key: 'WebState'; Secret: False),
    (Section: 'Website'; Key: 'WebSettings'; Secret: False),
    (Section: 'Website'; Key: 'WebVerdicts'; Secret: False),
    (Section: 'Website'; Key: 'WebRetentionFloor'; Secret: False));

function ColorText(C: Integer): string;
begin
  Result := IntToHex(C and $FFFFFF, 6);
end;

function EngineText(E: Integer): string;
begin
  if E = ENGINE_MIRROR then Result := 'mirror'
  else if E = ENGINE_MYSQL then Result := 'mysql'
  else Result := 'local';
end;

{ a key of AF_SETTINGS_NEVER as S has it, for a website to show; '' for a secret (the caller says
  only whether one is set) }
function NeverKeyValue(const S: TAntiFakeSettings; const Key: string): string;
var
  K: string;
begin
  K := LowerCase(Key);
  Result := '';
  if K = 'databasefile' then Result := S.DatabaseFile
  else if K = 'saveintervalminutes' then Result := IntToStr(S.SaveMinutes)
  else if K = 'journalseconds' then Result := IntToStr(S.JournalSeconds)
  else if K = 'backuphours' then Result := IntToStr(S.BackupHours)
  else if K = 'backupkeep' then Result := IntToStr(S.BackupKeep)
  else if K = 'engine' then Result := EngineText(S.MysqlEngine)
  else if K = 'mysqlhost' then Result := S.MysqlHost
  else if K = 'mysqlport' then Result := IntToStr(S.MysqlPort)
  else if K = 'mysqldatabase' then Result := S.MysqlDatabase
  else if K = 'mysqlserverkey' then Result := S.MysqlServerKey
  else if K = 'mysqlserverid' then Result := IntToStr(S.MysqlServerId)
  else if K = 'mysqlminutes' then Result := IntToStr(S.MysqlMinutes)
  else if K = 'syncseconds' then Result := IntToStr(S.SyncSeconds)
  else if K = 'mysqlcodepage' then Result := IntToStr(S.MysqlCodepage)
  else if K = 'sharedsearch' then Result := IntToStr(Ord(S.SharedSearch))
  else if K = 'sharedlinks' then Result := IntToStr(Ord(S.SharedLinks))
  else if K = 'admincommands' then Result := IntToStr(Ord(S.AdminCommands))
  else if K = 'playercommands' then Result := IntToStr(Ord(S.PlayerCommands))
  else if K = 'chatcommands' then Result := IntToStr(Ord(S.ChatCommands))
  else if K = 'publiccommands' then Result := IntToStr(Ord(S.PublicCommands))
  else if K = 'commandcooldownseconds' then Result := IntToStr(S.CommandCooldownSeconds)
  else if K = 'heavycooldownseconds' then Result := IntToStr(S.HeavyCooldownSeconds)
  else if K = 'maxlistspersecond' then Result := IntToStr(S.MaxListsPerSecond)
  else if K = 'linespertick' then Result := IntToStr(S.LinesPerTick)
  else if K = 'maxqueuedlines' then Result := IntToStr(S.MaxQueuedLines)
  else if K = 'resultsperpage' then Result := IntToStr(S.ResultsPerPage)
  else if K = 'tasktimeoutseconds' then Result := IntToStr(S.TaskTimeoutSeconds)
  else if K = 'locatetimeoutseconds' then Result := IntToStr(S.LocateTimeoutSeconds)
  else if K = 'colormain' then Result := ColorText(S.ColMain)
  else if K = 'colorinfo' then Result := ColorText(S.ColInfo)
  else if K = 'colordata' then Result := ColorText(S.ColData)
  else if K = 'colorwarning' then Result := ColorText(S.ColWarn)
  else if K = 'colorerror' then Result := ColorText(S.ColError)
  else if K = 'colorgood' then Result := ColorText(S.ColGood)
  else if K = 'trace' then Result := IntToStr(Ord(S.Trace))
  else if K = 'logkeepdays' then Result := IntToStr(S.LogKeepDays)
  else if K = 'maxlookups' then Result := IntToStr(S.GeoMaxLookups)
  else if K = 'retryseconds' then Result := IntToStr(S.GeoRetrySeconds)
  else if K = 'timeoutms' then Result := IntToStr(S.GeoTimeoutMs)
  else if K = 'geotextplain' then Result := IntToStr(Ord(S.GeoTextPlain))
  else if K = 'steambatchsize' then Result := IntToStr(S.SteamBatch)
  else if K = 'steamcurlpath' then Result := S.CurlPath
  else if K = 'steamtimeoutseconds' then Result := IntToStr(S.CurlTimeoutSeconds)
  else if K = 'profiledays' then Result := IntToStr(S.ProfileDays)
  else if K = 'webstate' then Result := IntToStr(Ord(S.WebState))
  else if K = 'websettings' then Result := IntToStr(Ord(S.WebSettings))
  else if K = 'webverdicts' then Result := IntToStr(Ord(S.WebVerdicts))
  else if K = 'webretentionfloor' then Result := IntToStr(S.WebRetentionFloor);
end;

{ whether a secret of AF_SETTINGS_NEVER is set in S }
function NeverKeySet(const S: TAntiFakeSettings; const Key: string): Boolean;
var
  K: string;
begin
  K := LowerCase(Key);
  if K = 'mysqluser' then Result := S.MysqlUser <> ''
  else if K = 'mysqlpassword' then Result := S.MysqlPassword <> ''
  else if K = 'steamapikey' then Result := S.SteamKey <> ''
  else Result := NeverKeyValue(S, Key) <> '';
end;

{ "83.24.17.9" -> "83.24.17.": two addresses of one network start with the same three numbers.
  An address that is not four numbers (or is IPv6) has no network here and is left whole. }
function Net24Of(const IP: string): string;
var
  i, Dots: Integer;
begin
  Result := IP;
  Dots := 0;
  for i := 1 to Length(IP) do
    if IP[i] = '.' then
    begin
      Inc(Dots);
      if Dots = 3 then
      begin
        Result := Copy(IP, 1, i);
        Exit;
      end;
    end;
end;

{ the first entry with this key, or -1: with duplicates the binary search can land in the
  middle of them, so it walks back to the first one }
function IndexFirst(L: TStringList; const Key: string): Integer;
var
  P: Integer;
begin
  Result := -1;
  if (L = nil) or (Key = '') then Exit;
  if not L.Find(Key, P) then Exit;
  while (P > 0) and (L[P - 1] = Key) do Dec(P);
  Result := P;
end;

procedure IndexAdd(L: TStringList; const Key: string; Value: Integer);
begin
  if (L = nil) or (Key = '') then Exit;
  L.AddObject(Key, TObject(PtrInt(Value)));
end;

procedure IndexRemove(L: TStringList; const Key: string; Value: Integer);
var
  P: Integer;
begin
  P := IndexFirst(L, Key);
  while (P >= 0) and (P < L.Count) and (L[P] = Key) do
  begin
    if Integer(PtrInt(L.Objects[P])) = Value then
    begin
      L.Delete(P);
      Exit;
    end;
    Inc(P);
  end;
end;

procedure InitGeoEntry(var Entry: TGeoEntry; IP: string);
begin
  FillChar(Entry, SizeOf(TGeoEntry), 0);
  if Length(IP) > 23 then SetLength(IP, 23);
  Move(IP[1], Entry.IP, Length(IP));
end;

function FindGeoIndex(const IP: string): Integer;
var
  P: Integer;
begin
  Result := -1;
  P := IndexFirst(GeoIndex, IP);
  if P < 0 then Exit;
  Result := Integer(PtrInt(GeoIndex.Objects[P]));
  { a stale entry is no answer: the cache is rebuilt after every load }
  if (Result < 0) or (Result >= GeoCount) or (string(GeoCache[Result].IP) <> IP) then
    Result := -1;
end;

{ the caller holds GeoCritSec }
procedure RebuildGeoIndex;
var
  i: Integer;
begin
  if GeoIndex = nil then Exit;
  GeoIndex.Sorted := False;
  GeoIndex.Clear;
  for i := 0 to GeoCount - 1 do
    if GeoCache[i].IP[0] <> #0 then
      GeoIndex.AddObject(string(GeoCache[i].IP), TObject(PtrInt(i)));
  GeoIndex.Sorted := True;
end;

{ the letters of Latin Extended-A written with the closest plain letter, in codepoint order
  from U+0100; the few that CP1252 really has are handled separately below }
const
  LATIN_A_PLAIN =
    'AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlL' +
    'lLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs';

{ ip-api.com answers in UTF-8 and the game console draws one byte per character, so "Vasterbotten
  County" arrived as mojibake. Text is converted once, when it is stored: the Latin-1 range keeps
  its byte, the handful of characters CP1252 adds get theirs, everything else is written with the
  closest plain letter (and an unknown sign becomes '?'). }

{ ---------------- the retention in effect (2.2.0) ----------------

  With Engine = mysql what the cleanup of one server throws away goes on every other server too,
  so a server never cuts by its own settings.ini alone. For each of the seven keys of how long
  the data is kept it takes the value that keeps the most among its own, the ones the other
  servers of the database published (af_web_servers.retention) and the one a website set for all
  of them (af_web_shared): 0 (no limit) wins, else the largest; VisitKeepCount 0 is 200. A server
  that joined the database and published nothing (2.1.1, or one that never ran 2.2.0) stops the
  cutting of lists and visits altogether, until it publishes or is retired, and so does a run that
  has not read the others yet (the hard limit of 200 visits always holds). Without Engine = mysql
  the own values are the ones in effect, as before. The numbers are written by the exchange thread
  and read anywhere without a lock: a reader sees the old or the new one. }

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

{ Engine = mysql: the other servers' cleanups count here }
function RetentionShared: Boolean;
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
  { AF-01: a limit whose value is not valid holds the cutting in every engine (the lists keep their
    most, MAX_VISITS_HARD visits) until settings.ini is fixed }
  if Settings.RetBad <> [] then
  begin
    Result := HOLD_BAD_SETTING;
    Exit;
  end;
  if not RetentionShared then Exit;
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
  if not RetentionShared then Exit;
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
