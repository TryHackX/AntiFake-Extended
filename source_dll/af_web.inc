{ ---------------------------------------------------------------------------------------
  AntiFake Extended - a website beside the shared database (2.2.0).

  With Engine = mysql every server publishes its state in af_web_servers (version, name, port,
  its limits of how long the data is kept, settings.ini as JSON and a short status) and reads the
  requests a website leaves in af_web_requests: a change of settings.ini of one server, a value
  every server of the database takes (af_web_shared), the decision of an admin about two accounts
  and the retirement of a server that is gone. It also reads what the other servers published,
  for the limits in effect here (af_settings.inc).

  All of it runs on the exchange thread, after an exchange that went through (SharedRound), on the
  connection of that exchange, never on the game thread. Every step has a try/except of its own
  and waits at most AFW_LOCK_WAIT seconds for a lock: what goes wrong is kept for /storage and
  the log, and the exchange of the game's data goes on as before. Every time is the clock of the
  database (NOW()).
  --------------------------------------------------------------------------------------- }

const
  AFW_SERVERS_COLS: array[0..12] of AnsiString = (
    'server_id INT NOT NULL', 'version VARCHAR(16) NOT NULL DEFAULT ''''', 'name VARCHAR(64) NULL',
    'port INT NOT NULL DEFAULT 0', 'codepage INT NOT NULL DEFAULT 1250', 'data_format INT NOT NULL DEFAULT 6',
    'started_at DATETIME NULL', 'seen_at DATETIME NULL', 'retention VARCHAR(255) NOT NULL DEFAULT ''''',
    'shared_gen BIGINT NOT NULL DEFAULT 0', 'settings_gen INT NOT NULL DEFAULT 0', 'settings MEDIUMTEXT NULL',
    'status MEDIUMTEXT NULL');
  AFW_SERVERS_KEYS = 'PRIMARY KEY (server_id)';
  AFW_REQUESTS_COLS: array[0..11] of AnsiString = (
    'id BIGINT NOT NULL AUTO_INCREMENT', 'server_id INT NOT NULL', 'kind VARCHAR(16) NOT NULL',
    'batch CHAR(16) NULL', 'admin VARCHAR(64) NULL', 'created_at TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP',
    'file_hash CHAR(64) NOT NULL DEFAULT ''''', 'payload MEDIUMTEXT NULL', 'taken_by INT NOT NULL DEFAULT 0',
    'applied_at DATETIME NULL', 'result VARCHAR(255) NULL', 'changes MEDIUMTEXT NULL');
  AFW_REQUESTS_KEYS = 'PRIMARY KEY (id), KEY idx_open (applied_at, server_id), KEY idx_batch (batch)';
  AFW_SHARED_COLS: array[0..4] of AnsiString = (
    'name VARCHAR(40) NOT NULL', 'value VARCHAR(32) NOT NULL', 'admin VARCHAR(64) NULL',
    'changed_at DATETIME NULL', 'gen BIGINT NOT NULL DEFAULT 0');
  AFW_SHARED_KEYS = 'PRIMARY KEY (name)';

  AFW_BEAT_MS = 30000;            { seen_at and the status, at most this often }
  AFW_OPEN_MAX = 20;              { open requests looked at in one exchange }
  AFW_PAYLOAD_MAX = 16384;
  AFW_SETTINGS_PER_HOUR = 30;     { settings, shared values and retirements }
  AFW_VERDICTS_PER_HOUR = 300;
  AFW_DEFER_MS = 30000;           { a request this server leaves for later is looked at again then }
  AFW_DEFERRED_MAX = 1000;
  AFW_APPLY_RETRY_MS = 300000;    { the shared values could not be put into settings.ini }
  AFW_PREPARE_RETRY_MS = 30000;
  AFW_LOCK_WAIT = 5;              { seconds a statement here waits for a lock }
  AFW_RETIRE_DAYS = 7;
  AFW_GEO_BATCH = 200;
  AFW_TIDY_MS = 600000;           { answered requests older than a year: looked for this often }
  AFW_TIDY_ROWS = 500;            { and at most this many go at a time, the oldest first }
  AFW_ERROR_LOG_MS = 600000;      { the same problem goes to the log once in this time }
  AFW_EXPIRE_MAX = 1000;          { requests expired in one statement }
  AFW_UNANSWERED_MAX = 100;       { answers that could not be written, kept to be written again }
  AFW_QUIET_SECS = 300;           { a published row this old, of a server that still changes accounts ... }
  AFW_QUIET_CONFIRM_MS = 60000;   { ... and still is a minute later: its limits are no longer its own }

type
  TWebRequest = record
    Id: Int64;
    ServerId: Integer;
    Kind, Admin, Hash, Payload: string;
    PayloadLen: Int64;
  end;

  TWebPendingVerdict = record
    Id: Int64;
    Push: Int64;                  { SharedPushNo when it was taken: a later push sent it }
    Text: string;
  end;

  { an answer the database did not take (WebAnswer failed): written again at every exchange and
    at the stop, so a request is never left "running" until the next start (AF220-06) }
  TWebUnanswered = record
    Id: Int64;
    Res, Changes: string;
  end;

  { AF220-03: what this server knows of the writes of another one (WebPeerQuiet) }
  TWebPeerMark = record
    Id: Integer;
    Seq: Int64;                   { its changes up to this number of the database are accounted for }
    FoundAt: QWord;               { a change after Seq was found then, the row being old; 0 none }
    Told: Boolean;
  end;

  TWebDeferred = record
    Id: Int64;
    At: QWord;
  end;

  TWebDesired = record
    Idx: Integer;                 { in AF_SETTINGS_ALLOWED }
    Value: Integer;
    Admin: string;
    Gen: Int64;
  end;

  TWebTimes = array of QWord;

var
  { Set_Server_Info, from the script; WebCS }
  WebName: string = '';
  WebPort: Integer = 0;
  { for /storage and the status; WebCS }
  WebLastError: string = '';
  WebLastErrorAt: TDateTime = 0;
  WebLastLogged: string = '';
  WebLastLoggedAt: QWord = 0;
  WebLastRequest: string = '';
  WebLastBeatAt: TDateTime = 0;
  WebApplyNote: string = '';
  { the exchange thread alone }
  WebTaken: Integer = 0;
  WebGeoDeleted: Int64 = 0;
  WebPrepared: Boolean = False;
  WebPrepareAt: QWord = 0;
  WebSwept: Boolean = False;
  WebTidyAt: QWord = 0;
  WebBeatAt: QWord = 0;
  WebFullRow: Boolean = True;
  WebStartedSent: Boolean = False;
  WebRoundNo: Int64 = 0;
  WebFileStamp: string = '';
  WebJsonCache: string = '';
  WebJsonKey: string = '';
  WebPublishedRetention: string = '';
  WebSettingsTimes: TWebTimes;
  WebVerdictTimes: TWebTimes;
  WebPending: array of TWebPendingVerdict;
  WebUnanswered: array of TWebUnanswered;
  WebUnretirePending: Boolean = False;
  WebPeerMarks: array of TWebPeerMark;
  WebDeferredList: array of TWebDeferred;
  WebDesired: array of TWebDesired;
  WebDesiredGen: Int64 = 0;       { the newest gen of af_web_shared }
  WebDesiredKey: string = '';     { the shared values as text: what WebSharedApply compares }
  WebSharedGen: Int64 = 0;        { the shared values settings.ini has (published as shared_gen) }
  WebApplyRetryAt: QWord = 0;
  WebApplyStamp: string = '';
  WebApplyKnownKey: string = '-';
  WebWarned: array[0..6] of Boolean;
  WebHoldTold: Integer = 0;

{ ---------------- small things ---------------- }

{ a problem of the website part: kept for /storage, and in the log once in AFW_ERROR_LOG_MS }
procedure WebError(const Text: string);
var
  Log: Boolean;
begin
  Log := False;
  EnterCriticalSection(WebCS);
  try
    WebLastError := Copy(Text, 1, 300);
    WebLastErrorAt := Now;
    if (Text <> WebLastLogged) or (GetTickCount64 - WebLastLoggedAt > AFW_ERROR_LOG_MS) then
    begin
      WebLastLogged := Text;
      WebLastLoggedAt := GetTickCount64;
      Log := True;
    end;
  finally LeaveCriticalSection(WebCS); end;
  if Log then LogEvent('website: ' + Copy(Text, 1, 300));
end;

{ a table of the website is missing (somebody dropped it) }
function WebIsMissingTable(E: Exception): Boolean;
begin
  Result := (E is EMyError) and (EMyError(E).Code = 1146);
end;

{ What went wrong in a step; a table that is missing or lacks a column is made again at the start
  of a later exchange (WebPrepare, at most every AFW_PREPARE_RETRY_MS). }
procedure WebFailed(const What: string; E: Exception);
begin
  if WebIsMissingTable(E) or ((E is EMyError) and (EMyError(E).Code = 1054)) then WebPrepared := False;
  WebError(What + ': ' + E.Message);
end;

procedure WebNoteRequest(const Text: string);
begin
  EnterCriticalSection(WebCS);
  try
    WebLastRequest := Copy(Text, 1, 300);
  finally LeaveCriticalSection(WebCS); end;
end;

function WebSid: string;
begin
  Result := IntToStr(Settings.MysqlServerId);
end;

{ the name an admin gave on the website, fit for the log and an answer: printable ASCII, "web:"
  in front, at most MaxLen characters }
function WebWho(const Admin: string; MaxLen: Integer): string;
var
  k: Integer;
  S: string;
begin
  S := Trim(Admin);
  if SameText(Copy(S, 1, 4), 'web:') then Delete(S, 1, 4);
  Result := '';
  for k := 1 to Length(S) do
    if S[k] in ['A'..'Z', 'a'..'z', '0'..'9', '.', '_', '-'] then Result := Result + S[k];
  if Result = '' then Result := 'website';
  Result := Copy('web:' + Result, 1, MaxLen);
end;

{ size and time of a file: whether it changed since the last look }
function WebFileStampOf(const Path: string): string;
var
  Info: TSearchRec;
begin
  Result := '';
  if Path = '' then Exit;
  if FindFirst(Path, faAnyFile, Info) = 0 then
  begin
    Result := IntToStr(Info.Size) + ':' + IntToStr(Info.Time);
    FindClose(Info);
  end;
end;

{ fewer than Limit in the last hour: True, and this one is counted }
function WebCountHour(var Times: TWebTimes; Limit: Integer): Boolean;
var
  k, n: Integer;
  T: QWord;
begin
  T := GetTickCount64;
  n := 0;
  for k := 0 to High(Times) do
    if T - Times[k] < 3600000 then
    begin
      Times[n] := Times[k];
      Inc(n);
    end;
  SetLength(Times, n);
  Result := n < Limit;
  if Result then
  begin
    SetLength(Times, n + 1);
    Times[n] := T;
  end;
end;

procedure WebDefer(Id: Int64);
var
  k, n: Integer;
begin
  n := Length(WebDeferredList);
  for k := 0 to n - 1 do
    if WebDeferredList[k].Id = Id then
    begin
      WebDeferredList[k].At := GetTickCount64 + AFW_DEFER_MS;
      Exit;
    end;
  if n >= AFW_DEFERRED_MAX then
  begin
    for k := 1 to n - 1 do WebDeferredList[k - 1] := WebDeferredList[k];
    Dec(n);
  end;
  SetLength(WebDeferredList, n + 1);
  WebDeferredList[n].Id := Id;
  WebDeferredList[n].At := GetTickCount64 + AFW_DEFER_MS;
end;

{ " AND id NOT IN (...)" for the requests left for later whose time has not come }
function WebDeferredSql: string;
var
  k, n: Integer;
  T: QWord;
begin
  Result := '';
  T := GetTickCount64;
  n := 0;
  for k := 0 to High(WebDeferredList) do
    if WebDeferredList[k].At > T then
    begin
      WebDeferredList[n] := WebDeferredList[k];
      Inc(n);
    end;
  SetLength(WebDeferredList, n);
  for k := 0 to n - 1 do
  begin
    if Result <> '' then Result := Result + ', ';
    Result := Result + IntToStr(WebDeferredList[k].Id);
  end;
  if Result <> '' then Result := ' AND id NOT IN (' + Result + ')';
end;

{ ---------------- the start ---------------- }

{ a new run (SharedStart): nothing is cut before the other servers are read again }
procedure WebStartRun;
var
  k: Integer;
begin
  RetPeersRead := False;
  RetHoldServer := 0;
  RetFirstRound := False;
  for k := 0 to High(RetPeer) do RetPeer[k] := -1;
  WebPrepared := False;
  WebSwept := False;
  WebTidyAt := 0;
  WebBeatAt := 0;
  WebFullRow := True;
  WebStartedSent := False;
  WebPublishedRetention := '';
  WebRoundNo := 0;
  WebPending := nil;
  WebUnanswered := nil;
  WebUnretirePending := False;
  WebPeerMarks := nil;
  WebDeferredList := nil;
  WebDesired := nil;
  WebDesiredGen := 0;
  WebDesiredKey := '';
  WebSharedGen := 0;
  WebApplyRetryAt := 0;
  WebApplyStamp := '';
  WebApplyKnownKey := '-';
  WebHoldTold := 0;
  for k := 0 to High(WebWarned) do WebWarned[k] := False;
end;

{ A server a website retired (WebRetireRequest) that runs again counts again. Tried at the start
  and then at every exchange until it worked: once it failed (a lock), the server stayed retired
  for the whole run and the others cut without its limits (AF220-04). }
procedure WebUnretire(C: TMyConnection);
begin
  try
    C.Exec('UPDATE af_db_meta SET value = 0 WHERE name = ' + MyStr('retired_' + WebSid) + ' AND value <> 0');
    if C.AffectedRows > 0 then
      LogEvent('shared database: this server (' + WebSid + ') had been retired from it and counts again');
    WebUnretirePending := False;
  except
    on E: Exception do
    begin
      WebUnretirePending := True;
      WebError('the retirement of this server could not be taken back (again at the next exchange): ' + E.Message);
    end;
  end;
end;

{ the tables of the website, on the connection of the start (or of the first exchange of a server
  that started without the database); a failure is the website's alone. The connection of the
  start waits up to 600 s for a lock; nothing here waits more than AFW_LOCK_WAIT, and the start
  gets its own time back afterwards. }
procedure WebPrepare(C: TMyConnection);
var
  R: TMyResult;
  Wait: Integer;
begin
  WebPrepareAt := GetTickCount64;
  Wait := -1;
  try
    R := C.Query('SELECT @@SESSION.innodb_lock_wait_timeout');
    try
      if R.RowCount > 0 then Wait := StrToIntDef(R.Str(0, 0), -1);
    finally R.Free; end;
    if Wait <> AFW_LOCK_WAIT then C.Exec('SET SESSION innodb_lock_wait_timeout = ' + IntToStr(AFW_LOCK_WAIT));
  except
    on E: Exception do WebError('the lock wait could not be set: ' + E.Message);
  end;
  WebUnretire(C);
  try
    MyPrepareTable(C, 'af_web_servers', AFW_SERVERS_COLS, AFW_SERVERS_KEYS);
    MyPrepareTable(C, 'af_web_requests', AFW_REQUESTS_COLS, AFW_REQUESTS_KEYS);
    MyPrepareTable(C, 'af_web_shared', AFW_SHARED_COLS, AFW_SHARED_KEYS);
    WebPrepared := True;
  except
    on E: Exception do
    begin
      WebPrepared := False;
      WebError('the tables of the website could not be made: ' + E.Message);
    end;
  end;
  if (Wait > 0) and (Wait <> AFW_LOCK_WAIT) then
    try
      C.Exec('SET SESSION innodb_lock_wait_timeout = ' + IntToStr(Wait));
    except
      on E: Exception do WebError('the lock wait could not be set back: ' + E.Message);
    end;
end;

{ After a start: what this server had taken and not answered when it stopped is answered
  "unknown" (whether it was done is not known). Once per run; the old answers go in
  WebTidyAnswers. }
procedure WebSweep(C: TMyConnection);
begin
  try
    C.Exec('UPDATE af_web_requests SET applied_at = NOW(), result = ' +
      MyStr('unknown: the game server stopped before it answered; look at the server before you repeat it') +
      ' WHERE taken_by = ' + WebSid + ' AND result = ''running'' AND applied_at IS NULL');
    if C.AffectedRows > 0 then
      LogEvent('website: ' + IntToStr(C.AffectedRows) + ' request(s) taken before the last stop answered "unknown"');
    WebSwept := True;
  except
    on E: Exception do WebFailed('the requests of the last run could not be closed', E);
  end;
end;

{ AF-24: the answered requests older than a year go, the oldest first, AFW_TIDY_ROWS every
  AFW_TIDY_MS - a backlog and the ones that come of age while the server runs alike (it was
  1000 once after a start, and the rest waited for the next one) }
procedure WebTidyAnswers(C: TMyConnection);
begin
  if (WebTidyAt <> 0) and (GetTickCount64 - WebTidyAt < AFW_TIDY_MS) then Exit;
  WebTidyAt := GetTickCount64;
  try
    C.Exec('DELETE FROM af_web_requests WHERE applied_at IS NOT NULL AND applied_at < NOW() - INTERVAL 365 DAY ' +
      'ORDER BY applied_at LIMIT ' + IntToStr(AFW_TIDY_ROWS));
  except
    on E: Exception do WebError('the old answers to the website could not be taken out: ' + E.Message);
  end;
end;

{ ---------------- the other servers ---------------- }

function WebPeerMarkOf(Id: Integer; Top: Int64): Integer;
var
  k: Integer;
begin
  for k := 0 to High(WebPeerMarks) do
    if WebPeerMarks[k].Id = Id then Exit(k);
  Result := Length(WebPeerMarks);
  SetLength(WebPeerMarks, Result + 1);
  WebPeerMarks[Result].Id := Id;
  WebPeerMarks[Result].Seq := Top;
  WebPeerMarks[Result].FoundAt := 0;
  WebPeerMarks[Result].Told := False;
end;

{ AF220-03: True when a server whose row in af_web_servers has gone quiet still changes accounts -
  it went back to a version before 2.2.0, or its website part fails - so the limits it published
  are not the ones it cuts by, and count as not published. While its row is fresh, every change
  up to the newest number of the database (Top) is its own as published; once the row is
  AFW_QUIET_SECS old, a change of an account by it after that is looked for (only the changes
  since the last look, through the index of seq), and a server whose row is still old
  AFW_QUIET_CONFIRM_MS after one was found is quiet. A server that stopped wrote its last changes
  while its row was fresh; one that starts again publishes within seconds of its first change.
  Age < 0: the row has no time. }
function WebPeerQuiet(C: TMyConnection; Id: Integer; Age, Top: Int64): Boolean;
var
  M: Integer;
  R: TMyResult;
  Wrote: Boolean;
begin
  Result := False;
  M := WebPeerMarkOf(Id, Top);
  if (Age >= 0) and (Age < AFW_QUIET_SECS) then
  begin
    WebPeerMarks[M].Seq := Top;
    WebPeerMarks[M].FoundAt := 0;
    WebPeerMarks[M].Told := False;
    Exit;
  end;
  if WebPeerMarks[M].FoundAt = 0 then
  begin
    if Top <= WebPeerMarks[M].Seq then Exit;
    R := C.Query('SELECT id FROM af_db_profiles WHERE seq > ' + MyInt(WebPeerMarks[M].Seq) + ' AND seq <= ' +
      MyInt(Top) + ' AND updated_by = ' + MyInt(Id) + ' LIMIT 1');
    try
      Wrote := R.RowCount > 0;
    finally R.Free; end;
    if Wrote then WebPeerMarks[M].FoundAt := GetTickCount64
    else WebPeerMarks[M].Seq := Top;
    Exit;
  end;
  Result := GetTickCount64 - WebPeerMarks[M].FoundAt >= AFW_QUIET_CONFIRM_MS;
  if Result and not WebPeerMarks[M].Told then
  begin
    WebPeerMarks[M].Told := True;
    if Age >= 0 then
      LogEvent(Format('shared database: server %d changes accounts but has not published its limits for %d min ' +
        '(AntiFake before 2.2.0 again?) - the limits it published before no longer count', [Id, Age div 60]))
    else
      LogEvent(Format('shared database: server %d changes accounts but has never published when it was seen - ' +
        'its limits do not count', [Id]));
  end;
end;

{ The limits of the other servers: every server that joined the database (joined_<id>) and is not
  retired (retired_<id> = 1) has published its own in af_web_servers.retention, and a website may
  have set values for all of them in af_web_shared; the limits in effect here keep at least what
  each of them keeps (af_settings.inc). A server without its limits holds the cutting. Also the
  shared values themselves, for WebSharedApply. False when the database could not say. }
function WebReadPeers(C: TMyConnection): Boolean;
var
  R: TMyResult;
  Joined, Retired, PubIds: array of Integer;
  PubText: array of string;
  PubAge: array of Int64;
  Agg, V: TRetValues;
  Desired: array of TWebDesired;
  k, i, j, Id, Hold, Sid, Key, N, Own: Integer;
  Name, Value: string;
  MaxGen, Gen, Top: Int64;
  Retire: Boolean;
begin
  Result := False;
  try
    Sid := Settings.MysqlServerId;
    Joined := nil;
    Retired := nil;
    Top := 0;
    R := C.Query('SELECT name, value FROM af_db_meta WHERE name LIKE ''joined%'' OR name LIKE ''retired%'' OR ' +
      'name = ''seq''');
    try
      for k := 0 to R.RowCount - 1 do
      begin
        Name := R.Str(k, 0);
        if Name = 'seq' then Top := R.Int(k, 1)
        else if (Copy(Name, 1, 7) = 'joined_') and TryStrToInt(Copy(Name, 8, MaxInt), Id) then
        begin
          SetLength(Joined, Length(Joined) + 1);
          Joined[High(Joined)] := Id;
        end
        else if (Copy(Name, 1, 8) = 'retired_') and TryStrToInt(Copy(Name, 9, MaxInt), Id) and (R.Int(k, 1) <> 0) then
        begin
          SetLength(Retired, Length(Retired) + 1);
          Retired[High(Retired)] := Id;
        end;
      end;
    finally R.Free; end;
    PubIds := nil;
    PubText := nil;
    PubAge := nil;
    try
      R := C.Query('SELECT server_id, retention, TIMESTAMPDIFF(SECOND, seen_at, NOW()) FROM af_web_servers');
      try
        SetLength(PubIds, R.RowCount);
        SetLength(PubText, R.RowCount);
        SetLength(PubAge, R.RowCount);
        for k := 0 to R.RowCount - 1 do
        begin
          PubIds[k] := R.Int(k, 0);
          PubText[k] := R.Str(k, 1);
          if R.IsNull(k, 2) then PubAge[k] := -1 else PubAge[k] := R.Int(k, 2);
        end;
      finally R.Free; end;
    except
      on E: Exception do
        if not WebIsMissingTable(E) then raise;
    end;
    Desired := nil;
    MaxGen := 0;
    try
      R := C.Query('SELECT name, value, admin, gen FROM af_web_shared');
      try
        for k := 0 to R.RowCount - 1 do
        begin
          i := AfSetIndex(R.Str(k, 0));
          Gen := R.Int(k, 3);
          if Gen > MaxGen then MaxGen := Gen;
          if (i < 0) or not AF_SETTINGS_ALLOWED[i].Shared then Continue;
          if not AfSetParseValue(i, R.Str(k, 1), N) then Continue;
          SetLength(Desired, Length(Desired) + 1);
          Desired[High(Desired)].Idx := i;
          Desired[High(Desired)].Value := N;
          Desired[High(Desired)].Admin := R.Str(k, 2);
          Desired[High(Desired)].Gen := Gen;
        end;
      finally R.Free; end;
    except
      on E: Exception do
        if not WebIsMissingTable(E) then raise;
    end;

    for k := 0 to High(Agg) do Agg[k] := -1;
    Hold := 0;
    for i := 0 to High(Joined) do
    begin
      Id := Joined[i];
      if Id = Sid then Continue;
      Retire := False;
      for j := 0 to High(Retired) do
        if Retired[j] = Id then Retire := True;
      if Retire then Continue;
      N := -1;
      for j := 0 to High(PubIds) do
        if PubIds[j] = Id then N := j;
      { a row a server left behind when it went back to an older version counts as none (AF220-03) }
      if (N < 0) or not RetParse(PubText[N], V) or WebPeerQuiet(C, Id, PubAge[N], Top) then
      begin
        if (Hold = 0) or (Id < Hold) then Hold := Id;
        Continue;
      end;
      for Key := 0 to High(Agg) do
      begin
        if Agg[Key] < 0 then Agg[Key] := V[Key] else Agg[Key] := RetMoreKept(Key, Agg[Key], V[Key]);
        { the files of the servers say different things: once a run, in the console and the log }
        Own := RetOwn(Settings, Key);
        if (RetMoreKept(Key, Own, Own) <> RetMoreKept(Key, V[Key], V[Key])) and not WebWarned[Key] then
        begin
          WebWarned[Key] := True;
          Name := Format('%s is %d here and %d on server %d; the cleanup of every 2.2.0 server keeps the most of them',
            [RET_KEYS[Key], Own, V[Key], Id]);
          Notice(MAX_SLOTS, Settings.ColWarn, 'AntiFake: ' + Name);
          LogEvent('shared database: ' + Name);
        end;
      end;
    end;
    { the values a website set for every server count as well, before every server has them }
    for i := 0 to High(Desired) do
      for Key := 0 to High(RET_KEYS) do
        if SameText(AF_SETTINGS_ALLOWED[Desired[i].Idx].Key, RET_KEYS[Key]) then
        begin
          if Agg[Key] < 0 then Agg[Key] := Desired[i].Value
          else Agg[Key] := RetMoreKept(Key, Agg[Key], Desired[i].Value);
        end;

    WebDesired := Desired;
    WebDesiredGen := MaxGen;
    Value := IntToStr(MaxGen);
    for i := 0 to High(Desired) do
      Value := Value + ';' + IntToStr(Desired[i].Idx) + '=' + IntToStr(Desired[i].Value);
    WebDesiredKey := Value;
    for Key := 0 to High(Agg) do RetPeer[Key] := Agg[Key];
    RetHoldServer := Hold;
    WriteBarrier;
    RetPeersRead := True;
    if Hold <> WebHoldTold then
    begin
      if Hold <> 0 then
        LogEvent('shared database: trimming paused - server ' + IntToStr(Hold) + ' has not published its limits')
      else
        LogEvent('shared database: trimming goes on - every server published its limits');
      WebHoldTold := Hold;
    end;
    Result := True;
  except
    on E: Exception do WebFailed('the state of the other servers could not be read', E);
  end;
end;

{ ---------------- settings.ini ---------------- }

{ The change of a request on the text of the file as it is now: checked on trial, the old file
  kept, the new one put in place with its rights, the values in use at once, the log and the
  admins told. The answer ('done: ...', 'refused: ...', 'failed: ...'); Changes as JSON. }
function WebChangeSettings(const Path, Text, Payload: AnsiString; Shared: Boolean; const Who, Why: string;
  out Changes: string): string;
var
  NewText, Again, Warning, CopyPath, LoadedPath, LoadedHash, Summary, Also: string;
  Fresh: TAntiFakeSettings;
  Bad, Unknown, k, j, Idx, Count: Integer;
  Ch: TAfChanges;
  Parsed: string;
  Asked: Boolean;
begin
  Changes := '';
  Result := AfEditText(Text, Payload, Shared, Settings.WebRetentionFloor, NewText, Changes, Warning);
  if Copy(Result, 1, 5) <> 'done:' then Exit;
  if not AfKeepSettingsCopy(Text, CopyPath) then
  begin
    Result := 'failed: the copy of settings.ini could not be written to ' + AfSettingsCopyDir + '; nothing was changed';
    Exit;
  end;
  { the file has to be the one the change was made on }
  if not AfReadFileBytes(Path, Again, AF_SETTINGS_MAX_BYTES) or (Again <> Text) then
  begin
    Result := 'refused: settings.ini was changed on the game server meanwhile; load the page again and repeat the change';
    Exit;
  end;
  if not AfReplaceKeepingRights(Path, NewText) then
  begin
    Result := 'failed: settings.ini could not be written (the rights of the file or of its folder); nothing was changed';
    Exit;
  end;
  LoadSettingsText(NewText, Fresh, Bad, Unknown);
  if not AfParseChanges(Payload, Shared, Settings.WebRetentionFloor, Ch, Parsed) then Ch := nil;
  { AF220-07: the values the file had by hand, not in use since the start, come into use with the
    change as well - said in the log and to the admins like the change itself }
  Also := '';
  for k := 0 to High(AF_SETTINGS_ALLOWED) do
    if AfSetGet(Settings, k) <> AfSetGet(Fresh, k) then
    begin
      Asked := False;
      for j := 0 to High(Ch) do
        if Ch[j].Idx = k then Asked := True;
      if Asked then Continue;
      if Also <> '' then Also := Also + ', ';
      Also := Also + AF_SETTINGS_ALLOWED[k].Key + ' ' + AfSetText(k, AfSetGet(Fresh, k));
    end;
  ApplyLiveSettings(Fresh);
  { the file in use is the new one, unless the start had read another one than the old file }
  AfSettingsFileState(LoadedPath, LoadedHash);
  if SameText(LoadedHash, AfSettingsHash(Text)) then AfRememberSettingsFile(Path, AfSettingsHash(NewText), Bad + Unknown);
  { a line in the log for each change, one line for the admins in the game }
  Summary := '';
  Count := 0;
  for k := 0 to High(Ch) do
  begin
    Idx := Ch[k].Idx;
    LogEvent(Format('website: %s set %s: %s%s', [Who, AF_SETTINGS_ALLOWED[Idx].Key,
      AfSetText(Idx, AfSetGet(Fresh, Idx)), Why]));
    if Summary <> '' then Summary := Summary + ', ';
    Summary := Summary + AF_SETTINGS_ALLOWED[Idx].Key + ' ' + AfSetText(Idx, AfSetGet(Fresh, Idx));
    Inc(Count);
  end;
  if Also <> '' then
  begin
    LogEvent('website: with the change of ' + Who + ' these values settings.ini had since the start are in use as ' +
      'well: ' + Also);
    Summary := Summary + '; from the file as well: ' + Also;
  end;
  LogEvent('website: the old settings.ini is kept as ' + CopyPath);
  Notice(0, Settings.ColInfo, Copy('AntiFake: ' + Who + ' changed settings.ini on the website: ' + Summary, 1, 200));
  WebFullRow := True;
  Result := Format('done: %d setting(s) changed and in use (the old file: %s)', [Count, ExtractFileName(CopyPath)]);
  if Warning <> '' then Result := Result + '; warning: ' + Warning;
end;

{ ---------------- the requests ---------------- }

{ 'settings': lines of this server's settings.ini, against the hash of the file the website read }
function WebSettingsRequest(const Q: TWebRequest; out Changes: string): string;
var
  Path, LoadedHash: string;
  Text: AnsiString;
begin
  Changes := '';
  if not Settings.WebSettings then
  begin
    Result := 'refused: changes from the website are off on this game server ([Website] WebSettings = 0)';
    Exit;
  end;
  AfSettingsFileState(Path, LoadedHash);
  if Path = '' then
  begin
    Result := 'failed: this game server started without settings.ini; there is no file to change';
    Exit;
  end;
  if not AfReadFileBytes(Path, Text, AF_SETTINGS_MAX_BYTES) then
  begin
    Result := 'failed: settings.ini cannot be read on the game server';
    Exit;
  end;
  if not SameText(Trim(Q.Hash), AfSettingsHash(Text)) then
  begin
    { the website gets the file as it is now with the next state }
    WebFullRow := True;
    Result := 'refused: settings.ini was changed on the game server after the website read it; load the page again ' +
      'and repeat the change';
    Exit;
  end;
  Result := WebChangeSettings(Path, Text, Q.Payload, False, WebWho(Q.Admin, 64), '', Changes);
end;

{ 'shared': values every server of the database takes ("Section.Key=value"), or "forget=Section.Key"
  that takes one out of the list (the files stay as they are). One server checks them and writes
  them to af_web_shared under a new number; every server puts them into its settings.ini at its
  next exchange (WebSharedApply). }
function WebSharedRequest(C: TMyConnection; const Q: TWebRequest; out Changes: string): string;
var
  L: TStringList;
  k, j, Idx, Eq: Integer;
  Line, Values, Name, Who, Warning, Old: string;
  Forget: array of Integer;
  Ch: TAfChanges;
  Why: string;
  Gen, G2: Int64;
  R: TMyResult;
  Check: TAntiFakeSettings;
begin
  Changes := '';
  if not Settings.WebSettings then
  begin
    Result := 'refused: changes from the website are off on this game server ([Website] WebSettings = 0)';
    Exit;
  end;
  Who := WebWho(Q.Admin, 64);
  Values := '';
  Forget := nil;
  L := TStringList.Create;
  try
    L.Text := Q.Payload;
    for k := 0 to L.Count - 1 do
    begin
      Line := Trim(L[k]);
      if Line = '' then Continue;
      Eq := Pos('=', Line);
      if (Eq > 0) and SameText(Trim(Copy(Line, 1, Eq - 1)), 'forget') then
      begin
        Name := Trim(Copy(Line, Eq + 1, MaxInt));
        Idx := AfSetIndex(Name);
        if (Idx < 0) or not AF_SETTINGS_ALLOWED[Idx].Shared then
        begin
          Result := 'refused: "' + AfShownName(Name) + '" is not a value shared by every server';
          Exit;
        end;
        SetLength(Forget, Length(Forget) + 1);
        Forget[High(Forget)] := Idx;
      end
      else
        Values := Values + Line + #10;
    end;
  finally L.Free; end;
  Ch := nil;
  if Values <> '' then
    if not AfParseChanges(Values, True, Settings.WebRetentionFloor, Ch, Why) then
    begin
      Result := 'refused: ' + Why;
      Exit;
    end;
  if (Length(Ch) = 0) and (Length(Forget) = 0) then
  begin
    Result := 'refused: the request names no shared value';
    Exit;
  end;
  for k := 0 to High(Forget) do
    for j := 0 to High(Ch) do
      if Ch[j].Idx = Forget[k] then
      begin
        Result := 'refused: ' + AfSetName(Forget[k]) + ' is set and forgotten in one request';
        Exit;
      end;
  { what the values lead to, with this server's other values }
  Check := Settings;
  for k := 0 to High(Ch) do AfSetPut(Check, Ch[k].Idx, Ch[k].Value);
  Warning := AfCrossWarnings(Check);
  { a number newer than every one given before, also after the list was emptied, and never the
    same for two servers that take a request each at the same time (af_db_meta web_shared_gen,
    one statement: LAST_INSERT_ID gives back what this connection set) }
  Gen := 0;
  R := C.Query('SELECT COALESCE(MAX(gen), 0) FROM af_web_shared');
  try
    if R.RowCount > 0 then Gen := R.Int(0, 0);
  finally R.Free; end;
  R := C.Query('SELECT COALESCE(MAX(shared_gen), 0) FROM af_web_servers');
  try
    if R.RowCount > 0 then G2 := R.Int(0, 0) else G2 := 0;
  finally R.Free; end;
  C.Exec('INSERT IGNORE INTO af_db_meta (name, value) VALUES (''web_shared_gen'', 0)');
  C.Exec('UPDATE af_db_meta SET value = LAST_INSERT_ID(GREATEST(value, ' + MyInt(Max(Gen, G2)) + ') + 1) ' +
    'WHERE name = ''web_shared_gen''');
  R := C.Query('SELECT LAST_INSERT_ID()');
  try
    if R.RowCount > 0 then Gen := R.Int(0, 0) else Gen := Max(Gen, G2) + 1;
  finally R.Free; end;
  C.Exec('START TRANSACTION');
  try
    for k := 0 to High(Ch) do
    begin
      Old := '';
      for j := 0 to High(WebDesired) do
        if WebDesired[j].Idx = Ch[k].Idx then Old := AfSetText(Ch[k].Idx, WebDesired[j].Value);
      C.Exec('INSERT INTO af_web_shared (name, value, admin, changed_at, gen) VALUES (' + MyStr(AfSetName(Ch[k].Idx)) + ', ' +
        MyStr(AfSetText(Ch[k].Idx, Ch[k].Value)) + ', ' + MyStr(Who) + ', NOW(), ' + MyInt(Gen) + ') ' +
        'ON DUPLICATE KEY UPDATE value = VALUES(value), admin = VALUES(admin), changed_at = VALUES(changed_at), gen = VALUES(gen)');
      if Changes <> '' then Changes := Changes + ', ';
      Changes := Changes + AfJsonStr(AfSetName(Ch[k].Idx)) + ': {"old": ' + AfJsonStr(Old) + ', "new": ' +
        AfJsonStr(AfSetText(Ch[k].Idx, Ch[k].Value)) + '}';
    end;
    for k := 0 to High(Forget) do
    begin
      C.Exec('DELETE FROM af_web_shared WHERE name = ' + MyStr(AfSetName(Forget[k])));
      if Changes <> '' then Changes := Changes + ', ';
      Changes := Changes + AfJsonStr(AfSetName(Forget[k])) + ': {"forget": true}';
    end;
    C.Exec('COMMIT');
  except
    try C.Exec('ROLLBACK'); except end;
    raise;
  end;
  Changes := '{' + Changes + '}';
  for k := 0 to High(Ch) do
    LogEvent(Format('website: %s set the value of every server %s = %s (number %d)', [Who, AF_SETTINGS_ALLOWED[Ch[k].Idx].Key,
      AfSetText(Ch[k].Idx, Ch[k].Value), Gen]));
  for k := 0 to High(Forget) do
    LogEvent(Format('website: %s forgot the value of every server %s; the files stay as they are', [Who,
      AF_SETTINGS_ALLOWED[Forget[k]].Key]));
  Result := Format('done: %d shared value(s) set and %d forgotten (number %d); every server puts them into its ' +
    'settings.ini at its next exchange', [Length(Ch), Length(Forget), Gen]);
  if Warning <> '' then Result := Result + '; warning: ' + Warning;
end;

{ The shared values into this server's settings.ini, the same way as a request: at every exchange
  (and before the first cleanup) when they or the file changed since the last look. A key a file
  says otherwise is set again (a hand-made change of it does not stay), and the server publishes
  the number of the values its file has. With WebSettings = 0 nothing is written; the limits in
  effect keep the shared values all the same. }
procedure WebSharedApply;
var
  Path, LoadedHash, Stamp, Payload, Changes, Res, Note: string;
  Text: AnsiString;
  F: TAntiFakeSettings;
  Bad, Unknown, k, Idx, Want, Floor: Integer;
  Admins: string;
begin
  try
    if not Settings.WebSettings then
    begin
      EnterCriticalSection(WebCS);
      try
        if Length(WebDesired) > 0 then
          WebApplyNote := 'the values a website set for every server are not put into settings.ini here ' +
            '([Website] WebSettings = 0); the cleanup keeps them all the same'
        else
          WebApplyNote := '';
      finally LeaveCriticalSection(WebCS); end;
      Exit;
    end;
    AfSettingsFileState(Path, LoadedHash);
    if Path = '' then Exit;
    Stamp := WebFileStampOf(Path);
    if (Stamp = WebApplyStamp) and (WebDesiredKey = WebApplyKnownKey) then Exit;
    if (WebApplyRetryAt <> 0) and (GetTickCount64 < WebApplyRetryAt) and (WebDesiredKey = WebApplyKnownKey) then Exit;
    if not AfReadFileBytes(Path, Text, AF_SETTINGS_MAX_BYTES) then
    begin
      WebError('settings.ini cannot be read for the shared values');
      WebApplyRetryAt := GetTickCount64 + AFW_APPLY_RETRY_MS;
      WebApplyKnownKey := WebDesiredKey;
      Exit;
    end;
    LoadSettingsText(Text, F, Bad, Unknown);
    Payload := '';
    Admins := '';
    Note := '';
    Floor := Settings.WebRetentionFloor;
    for k := 0 to High(WebDesired) do
    begin
      Idx := WebDesired[k].Idx;
      Want := WebDesired[k].Value;
      { this server takes no value under its own floor (a value under it never came from here) }
      if (Want < AF_SETTINGS_ALLOWED[Idx].Lo) or (Want > AF_SETTINGS_ALLOWED[Idx].Hi) or
         ((AF_SETTINGS_ALLOWED[Idx].Floor = AF_FLOOR_DAYS) and (Want > 0) and (Want < Floor)) or
         ((AF_SETTINGS_ALLOWED[Idx].Floor = AF_FLOOR_COUNT) and (Want > 0) and (Want < AF_FLOOR_COUNT_MIN)) then
      begin
        Note := Format('the shared value %s = %d is under the floor or outside the range of this server; its file ' +
          'keeps %s', [AF_SETTINGS_ALLOWED[Idx].Key, Want, AfSetText(Idx, AfSetGet(F, Idx))]);
        Continue;
      end;
      { a line that is not valid is written also when the value is the one used in its place }
      if (AfSetGet(F, Idx) <> Want) or RetIsBad(F, AF_SETTINGS_ALLOWED[Idx].Key) then
      begin
        Payload := Payload + AfSetName(Idx) + '=' + AfSetText(Idx, Want) + #10;
        if Pos(WebWho(WebDesired[k].Admin, 64), Admins) = 0 then
        begin
          if Admins <> '' then Admins := Admins + ', ';
          Admins := Admins + WebWho(WebDesired[k].Admin, 64);
        end;
      end;
    end;
    if Payload <> '' then
    begin
      Res := WebChangeSettings(Path, Text, Payload, True, 'website', ' (the value of every server, set by ' + Admins + ')',
        Changes);
      if Copy(Res, 1, 5) <> 'done:' then
      begin
        WebError('the shared values could not be put into settings.ini: ' + Res);
        WebApplyRetryAt := GetTickCount64 + AFW_APPLY_RETRY_MS;
        WebApplyKnownKey := WebDesiredKey;
        Exit;
      end;
      Stamp := WebFileStampOf(Path);
    end;
    WebApplyStamp := Stamp;
    WebApplyKnownKey := WebDesiredKey;
    WebApplyRetryAt := 0;
    if Note = '' then
    begin
      if WebSharedGen <> WebDesiredGen then WebFullRow := True;
      WebSharedGen := WebDesiredGen;
    end;
    EnterCriticalSection(WebCS);
    try
      WebApplyNote := Note;
    finally LeaveCriticalSection(WebCS); end;
  except
    on E: Exception do
    begin
      WebError('the shared values could not be put into settings.ini: ' + E.Message);
      WebApplyRetryAt := GetTickCount64 + AFW_APPLY_RETRY_MS;
      WebApplyKnownKey := WebDesiredKey;
    end;
  end;
end;

{ "a=<id>;b=<id>;verdict=same|family|ignore|clear", the numbers of the database }
function WebParseVerdict(const Payload: string; out A, B, V: Integer; out Word3: string): Boolean;
var
  L: TStringList;
  k, Eq: Integer;
  Key, Val: string;
begin
  Result := False;
  A := 0;
  B := 0;
  V := -1;
  Word3 := '';
  L := TStringList.Create;
  try
    L.StrictDelimiter := True;
    L.Delimiter := ';';
    L.DelimitedText := Trim(Payload);
    for k := 0 to L.Count - 1 do
    begin
      Eq := Pos('=', L[k]);
      if Eq < 2 then Continue;
      Key := LowerCase(Trim(Copy(L[k], 1, Eq - 1)));
      Val := LowerCase(Trim(Copy(L[k], Eq + 1, MaxInt)));
      if Key = 'a' then A := StrToIntDef(Val, 0)
      else if Key = 'b' then B := StrToIntDef(Val, 0)
      else if Key = 'verdict' then
      begin
        Word3 := Val;
        if Val = 'same' then V := VERDICT_SAME
        else if Val = 'family' then V := VERDICT_FAMILY
        else if Val = 'ignore' then V := VERDICT_IGNORE
        else if Val = 'clear' then V := VERDICT_NONE;
      end;
    end;
  finally L.Free; end;
  Result := (A > 0) and (B > 0) and (A <> B) and (V >= 0);
end;

{ both accounts of a decision are here (with the numbers of the database) }
function WebVerdictAccounts(A, B: Integer; out La, Lb: Integer): Boolean;
begin
  LockProfiles;
  try
    La := SharedLocalOf(A);
    Lb := SharedLocalOf(B);
    Result := (La >= 0) and (Lb >= 0) and (La < ProfileCount) and (Lb < ProfileCount);
  finally UnlockProfiles; end;
end;

{ 'verdict': the decision goes in as one of /multiset would, and is answered by the exchange that
  sends it to af_db_verdicts (WebAnswerVerdicts); '' = no answer yet }
function WebVerdictRequest(const Q: TWebRequest): string;
var
  A, B, V, La, Lb, n: Integer;
  Word3, Who, Text: string;
  Ok: Boolean;
begin
  if not WebParseVerdict(Q.Payload, A, B, V, Word3) then
  begin
    Result := 'refused: the request is not "a=<number>;b=<number>;verdict=same|family|ignore|clear" with two accounts';
    Exit;
  end;
  if not WebVerdictAccounts(A, B, La, Lb) then
  begin
    Result := 'failed: one of the accounts is not known on this game server';
    Exit;
  end;
  Who := WebWho(Q.Admin, 31);
  LockProfiles;
  try
    Ok := StoreVerdict(La, Lb, V, Who);
  finally UnlockProfiles; end;
  if not Ok then
  begin
    Result := 'failed: the decision could not be written down (too many decisions?)';
    Exit;
  end;
  LogEvent(Format('%s: /multiset %d %d %s (from the website, request %d)', [Who, A - 1, B - 1, Word3, Q.Id]));
  if V = VERDICT_NONE then
    Text := Format('done: the decision about #%d and #%d was cleared', [A - 1, B - 1])
  else
    Text := Format('done: #%d and #%d marked as %s', [A - 1, B - 1, Word3]);
  n := Length(WebPending);
  SetLength(WebPending, n + 1);
  WebPending[n].Id := Q.Id;
  WebPending[n].Push := SharedPushNo;
  WebPending[n].Text := Text;
  Result := '';
end;

{ 'retire': "server=<id>", a server that is gone (not seen for AFW_RETIRE_DAYS days, nothing it
  wrote in that time); it no longer holds the cutting back. One that starts again counts again. }
function WebRetireRequest(C: TMyConnection; const Q: TWebRequest): string;
var
  R: TMyResult;
  Eq, Id: Integer;
  Val: string;
  Seen, Wrote: Boolean;
begin
  Eq := Pos('=', Q.Payload);
  Val := '';
  if (Eq > 0) and SameText(Trim(Copy(Q.Payload, 1, Eq - 1)), 'server') then Val := Trim(Copy(Q.Payload, Eq + 1, MaxInt));
  if not TryStrToInt(Val, Id) or (Id < 1) then
  begin
    Result := 'refused: the request is not "server=<number>"';
    Exit;
  end;
  if Id = Settings.MysqlServerId then
  begin
    Result := 'refused: a server does not retire itself (it is running)';
    Exit;
  end;
  if SharedMeta(C, 'joined_' + IntToStr(Id), False) < 0 then
  begin
    Result := 'refused: server ' + IntToStr(Id) + ' never joined this database';
    Exit;
  end;
  Seen := False;
  try
    R := C.Query('SELECT COUNT(*) FROM af_web_servers WHERE server_id = ' + MyInt(Id) + ' AND seen_at > NOW() - INTERVAL ' +
      IntToStr(AFW_RETIRE_DAYS) + ' DAY');
    try
      Seen := (R.RowCount > 0) and (R.Int(0, 0) > 0);
    finally R.Free; end;
  except
    on E: Exception do
      if not WebIsMissingTable(E) then raise;
  end;
  if Seen then
  begin
    Result := Format('refused: server %d was seen in the last %d days; only a server that is gone can be retired',
      [Id, AFW_RETIRE_DAYS]);
    Exit;
  end;
  { a server of an older version publishes nothing: what it wrote says whether it runs }
  R := C.Query('SELECT COUNT(*) FROM af_db_profiles WHERE updated_by = ' + MyInt(Id) + ' AND updated_at > ' +
    MyDate(Now - AFW_RETIRE_DAYS));
  try
    Wrote := (R.RowCount > 0) and (R.Int(0, 0) > 0);
  finally R.Free; end;
  if Wrote then
  begin
    Result := Format('refused: server %d wrote accounts in the last %d days; only a server that is gone can be retired',
      [Id, AFW_RETIRE_DAYS]);
    Exit;
  end;
  C.Exec('INSERT INTO af_db_meta (name, value) VALUES (' + MyStr('retired_' + IntToStr(Id)) + ', 1) ' +
    'ON DUPLICATE KEY UPDATE value = 1');
  LogEvent(Format('website: %s retired server %d from the shared database', [WebWho(Q.Admin, 64), Id]));
  Result := Format('done: server %d is retired: it no longer holds back the cleanup of the others (it counts again ' +
    'when it starts)', [Id]);
end;

procedure WebAnswer(C: TMyConnection; Id: Int64; const Res, Changes: string);
var
  Ch: string;
begin
  if Changes = '' then Ch := 'NULL' else Ch := MyStr(Changes);
  C.Exec('UPDATE af_web_requests SET applied_at = NOW(), result = ' + MyStrMax(Res, 255) + ', changes = ' + Ch +
    ' WHERE id = ' + MyInt(Id) + ' AND taken_by = ' + WebSid);
  WebNoteRequest('#' + IntToStr(Id) + ' ' + Res);
end;

{ an answer the database did not take waits for the next exchange (WebRetryAnswers) }
procedure WebKeepAnswer(Id: Int64; const Res, Changes: string);
var
  n, k: Integer;
begin
  n := Length(WebUnanswered);
  if n >= AFW_UNANSWERED_MAX then
  begin
    { the oldest gives way; after the next start it is answered "unknown" }
    for k := 0 to n - 2 do WebUnanswered[k] := WebUnanswered[k + 1];
    Dec(n);
  end
  else
    SetLength(WebUnanswered, n + 1);
  WebUnanswered[n].Id := Id;
  WebUnanswered[n].Res := Res;
  WebUnanswered[n].Changes := Changes;
end;

{ the answers the database did not take before, again; AtStop: the first that fails ends it (the
  stop of the game server never waits for more than one lock) }
procedure WebRetryAnswers(C: TMyConnection; AtStop: Boolean);
var
  k, n: Integer;
  Failed: Boolean;
begin
  n := 0;
  Failed := False;
  for k := 0 to High(WebUnanswered) do
  begin
    if not Failed then
      try
        WebAnswer(C, WebUnanswered[k].Id, WebUnanswered[k].Res, WebUnanswered[k].Changes);
        Continue;
      except
        on E: Exception do
        begin
          WebFailed('request ' + IntToStr(WebUnanswered[k].Id) + ' could not be answered', E);
          if AtStop then Failed := True;
        end;
      end;
    if n <> k then WebUnanswered[n] := WebUnanswered[k];
    Inc(n);
  end;
  SetLength(WebUnanswered, n);
end;

{ the decisions taken before the last push that went through are in af_db_verdicts now (an
  exchange that fails ends before this): they are answered. AtStop as above. }
procedure WebAnswerVerdicts(C: TMyConnection; AtStop: Boolean);
var
  k, n: Integer;
  Failed: Boolean;
begin
  n := 0;
  Failed := False;
  for k := 0 to High(WebPending) do
  begin
    if not Failed and (WebPending[k].Push < SharedPushNo) then
      try
        WebAnswer(C, WebPending[k].Id, WebPending[k].Text, '');
        Continue;
      except
        on E: Exception do
        begin
          WebFailed('a decision could not be answered', E);
          if AtStop then Failed := True;
        end;
      end;
    if n <> k then WebPending[n] := WebPending[k];
    Inc(n);
  end;
  SetLength(WebPending, n);
end;

{ AF220-06: the last exchanges of a stop have no round of the website, so a decision this server
  took and has just sent was answered "unknown" at its next start, and an answer kept for later
  was lost: both are written now, on the connection of that exchange, after its push went
  through. }
procedure WebLastAnswers(C: TMyConnection);
begin
  try
    if not WebPrepared or ((Length(WebPending) = 0) and (Length(WebUnanswered) = 0)) then Exit;
    C.Exec('SET SESSION innodb_lock_wait_timeout = ' + IntToStr(AFW_LOCK_WAIT));
    WebAnswerVerdicts(C, True);
    WebRetryAnswers(C, True);
  except
    on E: Exception do WebError('the last answers could not be written: ' + E.Message);
  end;
end;

{ The open requests for this server and for any server: the ones older than an hour expire,
  then up to AFW_OPEN_MAX are taken, done and answered. }
procedure WebRequests(C: TMyConnection);
var
  R: TMyResult;
  Q: array of TWebRequest;
  k, A, B, V, La, Lb: Integer;
  Mine, Take, Settle: Boolean;
  Res, Changes, Word3: string;
begin
  try
    C.Exec('UPDATE af_web_requests SET applied_at = NOW(), taken_by = ' + WebSid + ', result = ' +
      MyStr('refused: expired: no game server took it within an hour') +
      ' WHERE applied_at IS NULL AND result IS NULL AND server_id IN (0, ' + WebSid + ') AND ' +
      'created_at < NOW() - INTERVAL 1 HOUR LIMIT ' + IntToStr(AFW_EXPIRE_MAX));
    { AF220-02: one for another server that has not been seen for an hour - stopped, retired, of
      an older version, or a number no server has - waited for ever }
    C.Exec('UPDATE af_web_requests r SET r.applied_at = NOW(), r.taken_by = ' + WebSid + ', r.result = CONCAT(' +
      MyStr('refused: expired: game server ') + ', r.server_id, ' + MyStr(' does not answer') + ') WHERE ' +
      'r.applied_at IS NULL AND r.result IS NULL AND r.server_id NOT IN (0, ' + WebSid + ') AND ' +
      'r.created_at < NOW() - INTERVAL 1 HOUR AND NOT EXISTS (SELECT 1 FROM af_web_servers s WHERE ' +
      's.server_id = r.server_id AND s.seen_at > NOW() - INTERVAL 1 HOUR) LIMIT ' + IntToStr(AFW_EXPIRE_MAX));
  except
    on E: Exception do WebFailed('old requests could not be closed', E);
  end;
  Q := nil;
  try
    R := C.Query('SELECT id, server_id, kind, admin, file_hash, LENGTH(payload), LEFT(payload, ' +
      IntToStr(AFW_PAYLOAD_MAX + 1) + ') FROM af_web_requests WHERE applied_at IS NULL AND result IS NULL AND ' +
      'server_id IN (0, ' + WebSid + ')' + WebDeferredSql + ' ORDER BY id LIMIT ' + IntToStr(AFW_OPEN_MAX));
    try
      SetLength(Q, R.RowCount);
      for k := 0 to R.RowCount - 1 do
      begin
        Q[k].Id := R.Int(k, 0);
        Q[k].ServerId := R.Int(k, 1);
        Q[k].Kind := LowerCase(Trim(R.Str(k, 2)));
        Q[k].Admin := R.Str(k, 3);
        Q[k].Hash := R.Str(k, 4);
        if R.IsNull(k, 5) then Q[k].PayloadLen := 0 else Q[k].PayloadLen := R.Int(k, 5);
        Q[k].Payload := R.Str(k, 6);
      end;
    finally R.Free; end;
  except
    on E: Exception do
    begin
      WebFailed('the requests could not be read', E);
      Exit;
    end;
  end;
  for k := 0 to High(Q) do
  begin
    try
      Mine := Q[k].ServerId = Settings.MysqlServerId;
      Take := True;
      Res := '';
      Changes := '';
      Settle := False;
      { which ones this server takes at all: one for any server is left to a server that may
        do it, and one of a kind a newer version knows to a server of that version }
      if (Q[k].Kind <> 'settings') and (Q[k].Kind <> 'shared') and (Q[k].Kind <> 'verdict') and
         (Q[k].Kind <> 'retire') then
        Take := Mine
      else if (Q[k].Kind = 'shared') or (Q[k].Kind = 'retire') then
        Take := Mine or Settings.WebSettings
      else if Q[k].Kind = 'verdict' then
      begin
        Take := Mine or Settings.WebVerdicts;
        { a decision about accounts this server does not know yet waits for the next exchange }
        if Take and Settings.WebVerdicts and WebParseVerdict(Q[k].Payload, A, B, V, Word3) and
           not WebVerdictAccounts(A, B, La, Lb) then
          Take := False;
      end;
      if not Take then
      begin
        WebDefer(Q[k].Id);
        Continue;
      end;
      C.Exec('UPDATE af_web_requests SET result = ''running'', taken_by = ' + WebSid + ' WHERE id = ' + MyInt(Q[k].Id) +
        ' AND applied_at IS NULL AND result IS NULL');
      { another server took it first }
      if C.AffectedRows <> 1 then Continue;
      Inc(WebTaken);
      if Q[k].PayloadLen > AFW_PAYLOAD_MAX then
        Res := 'refused: the request is longer than ' + IntToStr(AFW_PAYLOAD_MAX div 1024) + ' KB'
      else if Q[k].Kind = 'settings' then
      begin
        if not Mine then
          Res := 'refused: a change of settings.ini names its game server'
        else if not WebCountHour(WebSettingsTimes, AFW_SETTINGS_PER_HOUR) then
          Res := 'refused: too many changes: ' + IntToStr(AFW_SETTINGS_PER_HOUR) + ' an hour at most'
        else
          Res := WebSettingsRequest(Q[k], Changes);
      end
      else if Q[k].Kind = 'shared' then
      begin
        if not WebCountHour(WebSettingsTimes, AFW_SETTINGS_PER_HOUR) then
          Res := 'refused: too many changes: ' + IntToStr(AFW_SETTINGS_PER_HOUR) + ' an hour at most'
        else
          Res := WebSharedRequest(C, Q[k], Changes);
      end
      else if Q[k].Kind = 'verdict' then
      begin
        if not Settings.WebVerdicts then
          Res := 'refused: decisions from the website are off on this game server ([Website] WebVerdicts = 0)'
        else if not WebCountHour(WebVerdictTimes, AFW_VERDICTS_PER_HOUR) then
          Res := 'refused: too many decisions: ' + IntToStr(AFW_VERDICTS_PER_HOUR) + ' an hour at most'
        else
          Res := WebVerdictRequest(Q[k]);
      end
      else if Q[k].Kind = 'retire' then
      begin
        if not Settings.WebSettings then
          Res := 'refused: changes from the website are off on this game server ([Website] WebSettings = 0)'
        else if not WebCountHour(WebSettingsTimes, AFW_SETTINGS_PER_HOUR) then
          Res := 'refused: too many changes: ' + IntToStr(AFW_SETTINGS_PER_HOUR) + ' an hour at most'
        else
          Res := WebRetireRequest(C, Q[k]);
      end
      else
        Res := 'refused: "' + AfShownName(Q[k].Kind) + '" is not a request this version knows';
      Settle := True;
    except
      on E: Exception do
      begin
        Res := 'failed: ' + Copy(E.Message, 1, 200);
        Settle := True;
        WebError('request ' + IntToStr(Q[k].Id) + ': ' + E.Message);
      end;
    end;
    if Settle and (Res <> '') then
      try
        WebAnswer(C, Q[k].Id, Res, Changes);
      except
        on E: Exception do
        begin
          WebFailed('request ' + IntToStr(Q[k].Id) + ' could not be answered (again at the next exchange)', E);
          WebKeepAnswer(Q[k].Id, Res, Changes);
        end;
      end;
  end;
end;

{ ---------------- the state ---------------- }

function WebStatusJson: string;
var
  Hold, k, FileWarnings: Integer;
  Err, Last, Apply: string;
begin
  EnterCriticalSection(WebCS);
  try
    Err := WebLastError;
    Last := WebLastRequest;
    Apply := WebApplyNote;
    FileWarnings := SettingsFileWarnings;
  finally LeaveCriticalSection(WebCS); end;
  Hold := RetentionHold;
  Result := '{"accounts": ' + IntToStr(ProfileCount) + ', "exchanges": ' + IntToStr(SharedRounds) +
    ', "settings_read_warnings": ' + IntToStr(FileWarnings) +
    ', "retention": {"in_effect": ' + AfJsonStr(RetEffectiveText) + ', "hold": ' + AfJsonStr(RetHoldText) +
    ', "hold_server": ' + IntToStr(RetHoldServer) + ', "held": ' + BoolToStr(Hold <> HOLD_NONE, 'true', 'false');
  for k := 0 to High(RET_KEYS) do
    Result := Result + ', ' + AfJsonStr(RET_KEYS[k]) + ': ' + IntToStr(RetEffective(k));
  Result := Result + '}, "shared": {"gen": ' + IntToStr(WebSharedGen) + ', "wanted": ' + IntToStr(WebDesiredGen) +
    ', "note": ' + AfJsonStr(Apply) + '}, "requests": {"taken": ' + IntToStr(WebTaken) + ', "last": ' + AfJsonStr(Last) +
    '}, "geo_deleted": ' + IntToStr(WebGeoDeleted) + ', "last_error": ' + AfJsonStr(Err) + '}';
end;

{ settings.ini as JSON, read again when the file, the one in use or the number of changes moved }
function WebSettingsJsonNow(out Stamp: string): string;
var
  Path, LoadedHash, Key: string;
  Text: AnsiString;
begin
  Result := '';
  AfSettingsFileState(Path, LoadedHash);
  Stamp := WebFileStampOf(Path);
  if Path = '' then Exit;
  { the [Website] values in use are in it too (AF220-07) }
  Key := Stamp + '|' + LoadedHash + '|' + IntToStr(SettingsGen) + '|' + IntToStr(Ord(Settings.WebState)) +
    IntToStr(Ord(Settings.WebSettings)) + IntToStr(Ord(Settings.WebVerdicts)) + '|' + IntToStr(Settings.WebRetentionFloor);
  if (Key = WebJsonKey) and (WebJsonCache <> '') then
  begin
    Result := WebJsonCache;
    Exit;
  end;
  if not AfReadFileBytes(Path, Text, AF_SETTINGS_MAX_BYTES) then Exit;
  WebJsonCache := AfSettingsJson(Text, LoadedHash);
  WebJsonKey := Key;
  Result := WebJsonCache;
end;

{ af_web_servers: the whole row at the start, after a change of the settings and when the file
  changed; otherwise every AFW_BEAT_MS only seen_at and the status. WebState = 0 publishes only
  what the other servers need (version, limits, numbers, when it was seen). }
procedure WebBeat(C: TMyConnection);
var
  Stamp, Json, Name, Status, SqlName, SqlSettings, SqlStatus, Started, Ret: string;
  Port: Integer;
begin
  try
    if not WebPrepared then Exit;
    Json := '';
    Stamp := '';
    if Settings.WebState then Json := WebSettingsJsonNow(Stamp);
    if Stamp <> WebFileStamp then
    begin
      WebFileStamp := Stamp;
      WebFullRow := True;
    end;
    { the limits in use changed (settings read again): the others have to know at once }
    Ret := RetValuesText(RetOwnValues(Settings));
    if Ret <> WebPublishedRetention then WebFullRow := True;
    if not WebFullRow and (WebBeatAt <> 0) and (GetTickCount64 - WebBeatAt < AFW_BEAT_MS) then Exit;
    EnterCriticalSection(WebCS);
    try
      Name := WebName;
      Port := WebPort;
    finally LeaveCriticalSection(WebCS); end;
    if Settings.WebState then
    begin
      Status := WebStatusJson;
      SqlStatus := MyStr(Status);
    end
    else
      SqlStatus := 'NULL';
    if WebFullRow or not WebStartedSent then
    begin
      if Settings.WebState and (Name <> '') then SqlName := MyStrMax(DbText(Name), 64) else SqlName := 'NULL';
      if not Settings.WebState then Port := 0;
      if Json <> '' then SqlSettings := MyStr(Json) else SqlSettings := 'NULL';
      if WebStartedSent then Started := 'started_at' else Started := 'VALUES(started_at)';
      C.Exec('INSERT INTO af_web_servers (server_id, version, name, port, codepage, data_format, started_at, seen_at, ' +
        'retention, shared_gen, settings_gen, settings, status) VALUES (' + WebSid + ', ' + MyStr(AF_VERSION) + ', ' +
        SqlName + ', ' + MyInt(Port) + ', ' + MyInt(Settings.MysqlCodepage) + ', ' + MyInt(AF_DATA_FORMAT) +
        ', NOW(), NOW(), ' + MyStr(Ret) + ', ' + MyInt(WebSharedGen) + ', ' +
        MyInt(SettingsGen) + ', ' + SqlSettings + ', ' + SqlStatus + ') ON DUPLICATE KEY UPDATE version = VALUES(version), ' +
        'name = VALUES(name), port = VALUES(port), codepage = VALUES(codepage), data_format = VALUES(data_format), ' +
        'started_at = ' + Started + ', seen_at = VALUES(seen_at), retention = VALUES(retention), ' +
        'shared_gen = VALUES(shared_gen), settings_gen = VALUES(settings_gen), settings = VALUES(settings), ' +
        'status = VALUES(status)');
      WebStartedSent := True;
      WebFullRow := False;
      WebPublishedRetention := Ret;
    end
    else
    begin
      C.Exec('UPDATE af_web_servers SET seen_at = NOW(), status = ' + SqlStatus + ' WHERE server_id = ' + WebSid);
      { the row is gone (somebody emptied the table): the whole of it again next time }
      if C.AffectedRows = 0 then WebFullRow := True;
    end;
    WebBeatAt := GetTickCount64;
    EnterCriticalSection(WebCS);
    try
      WebLastBeatAt := Now;
    finally LeaveCriticalSection(WebCS); end;
  except
    on E: Exception do WebFailed('the state of this server could not be written', E);
  end;
end;

{ AF-08: the addresses whose place the cleanup forgot go out of af_db_geo too, AFW_GEO_BATCH at a
  time - unless another server looked one up since (its time is newer than the limit). AF-23: a
  batch holds addresses of one limit (the one of their run), and the limit is checked against
  the rules of now: kept longer now, the earlier limit of now; held, nothing goes yet. }
procedure WebForgetGeo(C: TMyConnection);
var
  Batch: TStringList;
  Limit: Double;
  k, Keep: Integer;
  Minutes: PtrInt;
  List: string;
begin
  if (GeoForgotten = nil) or (GeoForgotten.Count = 0) then Exit;
  Keep := RetEffective(RET_GEO_DAYS);
  if (RetentionHold <> HOLD_NONE) or (Keep <= 0) then Exit;
  Batch := TStringList.Create;
  try
    EnterCriticalSection(GeoCritSec);
    try
      Minutes := PtrInt(GeoForgotten.Objects[GeoForgotten.Count - 1]);
      while (GeoForgotten.Count > 0) and (Batch.Count < AFW_GEO_BATCH) and
            (PtrInt(GeoForgotten.Objects[GeoForgotten.Count - 1]) = Minutes) do
      begin
        Batch.AddObject(GeoForgotten[GeoForgotten.Count - 1], GeoForgotten.Objects[GeoForgotten.Count - 1]);
        GeoForgotten.Delete(GeoForgotten.Count - 1);
      end;
    finally LeaveCriticalSection(GeoCritSec); end;
    if Batch.Count = 0 then Exit;
    Limit := Minutes / 1440.0;
    if Now - Keep < Limit then Limit := Now - Keep;
    List := '';
    for k := 0 to Batch.Count - 1 do
    begin
      if List <> '' then List := List + ', ';
      List := List + MyStrMax(Batch[k], 46);
    end;
    try
      C.Exec('DELETE FROM af_db_geo WHERE looked_up < ' + MyFloat(Limit) + ' AND address IN (' + List + ')');
      Inc(WebGeoDeleted, C.AffectedRows);
    except
      on E: Exception do
      begin
        WebError('forgotten places could not be taken out of af_db_geo: ' + E.Message);
        { they wait for the next exchange }
        EnterCriticalSection(GeoCritSec);
        try
          for k := 0 to Batch.Count - 1 do
            if GeoForgotten.Count < GEO_FORGOTTEN_MAX then GeoForgotten.AddObject(Batch[k], Batch.Objects[k]);
        finally LeaveCriticalSection(GeoCritSec); end;
      end;
    end;
  finally Batch.Free; end;
end;

{ ---------------- after every exchange ---------------- }

procedure WebRound(C: TMyConnection);
var
  Peers: Boolean;
begin
  try
    Inc(WebRoundNo);
    try
      C.Exec('SET SESSION innodb_lock_wait_timeout = ' + IntToStr(AFW_LOCK_WAIT));
    except
      on E: Exception do WebError('the lock wait could not be set: ' + E.Message);
    end;
    if not WebPrepared and (GetTickCount64 - WebPrepareAt > AFW_PREPARE_RETRY_MS) then WebPrepare(C)
    else if WebUnretirePending then WebUnretire(C);
    if WebPrepared and not WebSwept then WebSweep(C);
    if WebPrepared and WebSwept then WebTidyAnswers(C);
    Peers := WebReadPeers(C);
    if Peers then WebSharedApply;
    WebBeat(C);
    if WebPrepared then
    begin
      WebAnswerVerdicts(C, False);
      WebRetryAnswers(C, False);
      WebRequests(C);
    end;
    WebForgetGeo(C);
    { a request changed what a website shows: at once, not in AFW_BEAT_MS }
    if WebFullRow then WebBeat(C);
    { the first whole exchange of this run: the cleanup may run from now on (Run_Maintenance) }
    if Peers and not RetFirstRound then RetFirstRound := True;
  except
    on E: Exception do WebError(E.Message);
  end;
end;

{ ---------------- /storage ---------------- }

{ the lines /storage adds with Engine = mysql: "M|Label|text" - M a plain line, W a warning, D a
  line of data (the colours are af_text.inc's) }
procedure WebStorageLines(L: TStrings);
var
  Err, Last, Apply, Hold: string;
  ErrAt, BeatAt: TDateTime;
  S: string;
begin
  EnterCriticalSection(WebCS);
  try
    Err := WebLastError;
    ErrAt := WebLastErrorAt;
    Last := WebLastRequest;
    BeatAt := WebLastBeatAt;
    Apply := WebApplyNote;
  finally LeaveCriticalSection(WebCS); end;
  if Settings.WebState then S := 'state published' else S := 'only the limits published (WebState = 0)';
  if BeatAt > 0 then S := S + ', the last time at ' + FormatDateTime('hh:nn:ss', BeatAt)
  else S := S + ', nothing written yet';
  S := S + '; changes ' + BoolToStr(Settings.WebSettings, 'on', 'off') + ', decisions ' +
    BoolToStr(Settings.WebVerdicts, 'on', 'off') + '; ' + IntToStr(WebTaken) + ' request(s) taken';
  L.Add('M|Website|' + S);
  if Last <> '' then L.Add('D|Website|the last request: ' + Last);
  if Apply <> '' then L.Add('W|Website|' + Apply);
  if Err <> '' then L.Add('W|Website|the last problem (' + FormatDateTime('hh:nn:ss', ErrAt) + '): ' + Err);
  Hold := RetHoldText;
  if Hold <> '' then L.Add('W|Retention|' + Hold)
  else L.Add('D|Retention|in effect: ' + RetEffectiveText);
end;

{ ---------------- the calls of the script and of the tests ---------------- }

{ the name and the port of the game server, for the website (the script, at its start) }
procedure Set_Server_Info(Name: PChar; Port: Integer); cdecl;
var
  S: string;
  k: Integer;
begin
  try
    if Name <> nil then S := Copy(string(Name), 1, 64) else S := '';
    for k := 1 to Length(S) do
      if Ord(S[k]) < 32 then S[k] := '?';
    EnterCriticalSection(WebCS);
    try
      WebName := S;
      WebPort := Port;
    finally LeaveCriticalSection(WebCS); end;
    WebFullRow := True;
  except
    ExportFailed('Set_Server_Info');
  end;
end;

{ one more after every change of the settings put in use without a new start (the script reads
  again the values it keeps itself) }
function Get_Settings_Gen(): Integer; cdecl;
begin
  Result := SettingsGen;
end;

{ settings.ini as a website gets it (af_web_servers.settings) }
function Get_Settings_Json(): PChar; cdecl;
var
  Path, Hash: string;
  Text: AnsiString;
begin
  try
    AfSettingsFileState(Path, Hash);
    if (Path <> '') and AfReadFileBytes(Path, Text, AF_SETTINGS_MAX_BYTES) then
      TempStringResult := AfSettingsJson(Text, Hash)
    else
      TempStringResult := '';
  except
    ExportFailed('Get_Settings_Json');
    TempStringResult := '';
  end;
  Result := PChar(TempStringResult);
end;

{ What a request would make of a text of settings.ini, nothing written (for the tests and for
  tools): "done: ..." and the changes (JSON), a warning and the new text, one per line from the
  second on; or the line of the refusal. Shared: the values of every server (class W). }
function Settings_Edit_Preview(Text, Changes: PChar; Shared: Boolean): PChar; cdecl;
var
  NewText, Ch, Warning, Res: string;
begin
  try
    Res := AfEditText(AnsiString(Text), AnsiString(Changes), Shared, Settings.WebRetentionFloor, NewText, Ch, Warning);
    if Copy(Res, 1, 5) = 'done:' then
      TempStringResult := Res + #10 + Ch + #10 + Warning + #10 + NewText
    else
      TempStringResult := Res;
  except
    ExportFailed('Settings_Edit_Preview');
    TempStringResult := '';
  end;
  Result := PChar(TempStringResult);
end;

{ The limits in effect from the limits of this server and the ones other servers published (as in
  af_web_servers.retention, separated by '|'; "none" for a server that published nothing):
  the published text, or "hold" when the cutting would be held. For the tests. }
function Retention_Preview(Own, Others: PChar): PChar; cdecl;
var
  L: TStringList;
  O, V, Agg: TRetValues;
  k, Key: Integer;
  Hold: Boolean;
begin
  try
    if not RetParse(string(Own), O) then
      TempStringResult := 'bad'
    else
    begin
      Agg := O;
      for Key := 0 to High(Agg) do
        if Key = RET_VISIT_COUNT then Agg[Key] := RetMoreKept(Key, O[Key], O[Key]);
      Hold := False;
      L := TStringList.Create;
      try
        L.StrictDelimiter := True;
        L.Delimiter := '|';
        L.DelimitedText := string(Others);
        for k := 0 to L.Count - 1 do
        begin
          if Trim(L[k]) = '' then Continue;
          if not RetParse(L[k], V) then
          begin
            Hold := True;
            Continue;
          end;
          for Key := 0 to High(Agg) do Agg[Key] := RetMoreKept(Key, Agg[Key], V[Key]);
        end;
      finally L.Free; end;
      if Hold then TempStringResult := 'hold' else TempStringResult := RetValuesText(Agg);
    end;
  except
    ExportFailed('Retention_Preview');
    TempStringResult := '';
  end;
  Result := PChar(TempStringResult);
end;
