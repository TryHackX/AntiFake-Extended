{ ---------------------------------------------------------------------------------------
  AntiFake Extended - Engine = mysql: the start of the exchange, its end and its state (part of
  af_shared.inc).
  --------------------------------------------------------------------------------------- }

{ The first start of this server on the database: its accounts go in. An account the database
  has already - the same Steam account, or without one the same computer - gets this server's
  history added; every other account comes in with a number of its own - the first server keeps
  its numbers. }
function SharedJoin(C: TMyConnection; out Note: string): Boolean;
var
  R: TMyResult;
  BySteam, ByComputer: TStringList;
  i, j, k, q, At, Id, NextId, MaxId, Added, Joined, Count, Lo, Hi: Integer;
  Empty: Boolean;
  Map: array of LongInt;
  Snaps: array of AnsiString;
  PC, PB, PR: TProfileData;
  Seq, Version: Int64;
  SeqText, Sid, Steam, Hwid: string;
  Data: AnsiString;
  Rows: TMyBatch;
  VerdCopy: TVerdictArray;
  GeoCopy: TSharedGeo;
begin
  Result := False;
  Note := '';
  Added := 0;
  Joined := 0;
  Sid := MyInt(Settings.MysqlServerId);
  SharedUnpack(SharedEmptyData, PB);
  BySteam := TStringList.Create;
  ByComputer := TStringList.Create;
  try
    BySteam.CaseSensitive := True;
    BySteam.Sorted := True;
    BySteam.Duplicates := dupIgnore;
    ByComputer.CaseSensitive := True;
    ByComputer.Sorted := True;
    ByComputer.Duplicates := dupIgnore;
    C.Exec('START TRANSACTION');
    try
      Seq := SharedMeta(C, 'seq', True) + 1;
      SeqText := MyInt(Seq);
      if SharedMeta(C, 'joined_' + IntToStr(Settings.MysqlServerId), False) >= 0 then
      begin
        C.Exec('ROLLBACK');
        Exit(True);
      end;
      R := C.Query('SELECT id, steam, computer FROM af_db_profiles');
      try
        Empty := R.RowCount = 0;
        for i := 0 to R.RowCount - 1 do
          if not R.IsNull(i, 1) and (R.Str(i, 1) <> '') then
            BySteam.AddObject(R.Str(i, 1), TObject(PtrInt(R.Int(i, 0))))
          else if not R.IsNull(i, 2) and (R.Str(i, 2) <> '') then
            ByComputer.AddObject(R.Str(i, 2), TObject(PtrInt(R.Int(i, 0))));
      finally R.Free; end;
      NextId := SharedMeta(C, 'next_profile', True);
      if NextId < 1 then NextId := 1;
      MaxId := 0;
      LockProfiles;
      try
        Count := ProfileCount;
      finally UnlockProfiles; end;
      SetLength(Map, Count);
      SetLength(Snaps, AFS_COLLECT);
      Rows := TMyBatch.Create(C, AFS_ROW_HEAD, AFS_ROW_TAIL);
      try
        i := 0;
        while i < Count do
        begin
          { a few profiles at a time under the lock, the database without it }
          LockProfiles;
          try
            j := i;
            while (j < Count) and (j - i < AFS_COLLECT) do
            begin
              if (j < ProfileCount) and not ProfileIsEmpty(j) then Snaps[j - i] := SharedPackData(Profiles[j])
              else Snaps[j - i] := '';
              Inc(j);
            end;
          finally UnlockProfiles; end;
          for k := i to j - 1 do
          begin
            Map[k] := 0;
            if not SharedUnpack(Snaps[k - i], PC) then Continue;
            Steam := Copy(PC.Profile.ActiveSteam, 1, PC.Profile.ActiveSteamLen);
            Hwid := DbText(Copy(PC.Profile.ActiveHWID, 1, PC.Profile.ActiveHWIDLen));
            Id := 0;
            if Steam <> '' then
            begin
              q := BySteam.IndexOf(Steam);
              if q >= 0 then Id := Integer(PtrInt(BySteam.Objects[q]));
            end;
            { or the account of the same computer that has no Steam account, as a join finds it }
            At := -1;
            if (Id = 0) and (Hwid <> '') then
            begin
              At := ByComputer.IndexOf(Hwid);
              if At >= 0 then Id := Integer(PtrInt(ByComputer.Objects[At]));
            end;
            if Id > 0 then
            begin
              { the same player as an account already in the database: they become one }
              Rows.Flush;
              Version := 0;
              Data := '';
              R := C.Query('SELECT version, data FROM af_db_profiles WHERE id = ' + MyInt(Id) + ' FOR UPDATE');
              try
                if R.RowCount > 0 then
                begin
                  Version := R.Int(0, 0);
                  Data := R.Str(0, 1);
                end;
              finally R.Free; end;
              if SharedUnpack(Data, PR) then SharedMerge3(PC, PB, PR);
              C.Exec(AFS_ROW_HEAD + ' ' + SharedRow(Id, PC, SharedPackData(PC), Version + 1, Seq) + ' ' + AFS_ROW_TAIL);
              { the row has a Steam account now: the next account of this computer is somebody else }
              if (At >= 0) and (Steam <> '') then
              begin
                ByComputer.Delete(At);
                BySteam.AddObject(Steam, TObject(PtrInt(Id)));
              end;
              Inc(Joined);
            end
            else
            begin
              if Empty then Id := k + 1
              else
              begin
                Id := NextId;
                Inc(NextId);
              end;
              Rows.Add(SharedRow(Id, PC, Snaps[k - i], 1, Seq));
              if Steam <> '' then BySteam.AddObject(Steam, TObject(PtrInt(Id)))
              else if Hwid <> '' then ByComputer.AddObject(Hwid, TObject(PtrInt(Id)));
              Inc(Added);
            end;
            if Id > MaxId then MaxId := Id;
            Map[k] := Id;
          end;
          i := j;
        end;
        Rows.Flush;
      finally Rows.Free; end;
      if MaxId >= NextId then NextId := MaxId + 1;
      C.Exec('UPDATE af_db_meta SET value = ' + MyInt(NextId) + ' WHERE name = ''next_profile''');
      { the decisions of the admins and the places, the newer one staying }
      LockProfiles;
      try
        VerdCopy := Copy(Verdicts, 0, VerdictCount);
      finally UnlockProfiles; end;
      Rows := TMyBatch.Create(C, AFS_VERDICT_HEAD, AFS_VERDICT_TAIL);
      try
        for i := 0 to High(VerdCopy) do
        begin
          if (VerdCopy[i].A < 0) or (VerdCopy[i].B < 0) or (VerdCopy[i].A >= Length(Map)) or (VerdCopy[i].B >= Length(Map)) then
            Continue;
          Lo := Map[VerdCopy[i].A];
          Hi := Map[VerdCopy[i].B];
          if (Lo <= 0) or (Hi <= 0) or (Lo = Hi) then Continue;
          if Lo > Hi then
          begin
            q := Lo;
            Lo := Hi;
            Hi := q;
          end;
          Rows.Add(SharedVerdictRow(Lo, Hi, VerdCopy[i], SeqText, Sid));
        end;
        Rows.Flush;
      finally Rows.Free; end;
      EnterCriticalSection(GeoCritSec);
      try
        SetLength(GeoCopy, GeoCount);
        for i := 0 to GeoCount - 1 do GeoCopy[i] := GeoCache[i];
      finally LeaveCriticalSection(GeoCritSec); end;
      Rows := TMyBatch.Create(C, AFS_GEO_HEAD, AFS_GEO_TAIL);
      try
        for i := 0 to High(GeoCopy) do
          if string(GeoCopy[i].IP) <> '' then Rows.Add(SharedGeoRow(GeoCopy[i], SeqText, Sid));
        Rows.Flush;
      finally Rows.Free; end;
      C.Exec('INSERT INTO af_db_meta (name, value) VALUES (' + MyStr('joined_' + IntToStr(Settings.MysqlServerId)) + ', ' +
        MyInt(DateTimeToUnix(NowUtc)) + ') ON DUPLICATE KEY UPDATE value = VALUES(value)');
      C.Exec('UPDATE af_db_meta SET value = ' + SeqText + ' WHERE name = ''seq''');
      C.Exec('COMMIT');
      Note := Format('this server joined the database: %d accounts added, %d joined to an account of another ' +
        'server (the same Steam account, or without one the same computer)', [Added, Joined]);
      Result := True;
    except
      on Ex: Exception do
      begin
        try C.Exec('ROLLBACK'); except end;
        Note := 'joining failed: ' + Ex.Message;
      end;
    end;
  finally
    BySteam.Free;
    ByComputer.Free;
  end;
end;

{ everything of the database, read in one consistent view: the account with number k in the
  database is account k - 1 here }
function SharedReadAll(C: TMyConnection; out Note: string): Boolean;
var
  R: TMyResult;
  Cur: TMyCursor;
  Fresh, NewList: TProfileArray;
  Versions: array of Int64;
  Ids: array of LongInt;
  n, i, Id, MaxId, VN, GN, Lo, Hi: Integer;
  Seq: Int64;
  V: TVerdictArray;
  GeoList: TSharedGeo;
  Data: AnsiString;
begin
  Result := False;
  Note := '';
  n := 0;
  MaxId := 0;
  VN := 0;
  GN := 0;
  Fresh := nil;
  NewList := nil;
  Versions := nil;
  Ids := nil;
  V := nil;
  GeoList := nil;
  SharedOneView(C);
  try
    Seq := SharedMeta(C, 'seq', False);
    Cur := C.Open('SELECT id, version, data FROM af_db_profiles WHERE data IS NOT NULL');
    try
      while Cur.Next do
      begin
        Id := Cur.Int(0);
        if (Id <= 0) or (Id > MAX_PROFILES_HARD) then Continue;
        if n >= Length(Fresh) then
        begin
          SetLength(Fresh, n * 2 + 1024);
          SetLength(Versions, n * 2 + 1024);
          SetLength(Ids, n * 2 + 1024);
        end;
        Data := Cur.Str(2);
        if not SharedUnpack(Data, Fresh[n]) then Continue;
        Ids[n] := Id;
        Versions[n] := Cur.Int(1);
        if Id > MaxId then MaxId := Id;
        Inc(n);
      end;
    finally Cur.Free; end;
    R := C.Query('SELECT a, b, verdict, decided, decided_by FROM af_db_verdicts WHERE verdict > 0');
    try
      SetLength(V, R.RowCount);
      for i := 0 to R.RowCount - 1 do
      begin
        FillChar(V[VN], SizeOf(TPairVerdict), 0);
        V[VN].A := R.Int(i, 0);
        V[VN].B := R.Int(i, 1);
        V[VN].Verdict := R.Int(i, 2);
        V[VN].Decided := R.Float(i, 3);
        SaneDate(V[VN].Decided);
        SetGeoString(V[VN].By, R.Str(i, 4));
        Inc(VN);
      end;
    finally R.Free; end;
    Cur := C.Open('SELECT data FROM af_db_geo');
    try
      while Cur.Next do
      begin
        Data := Cur.Str(0);
        if Length(Data) <> SizeOf(TGeoEntry) then Continue;
        if GN >= Length(GeoList) then SetLength(GeoList, GN * 2 + 256);
        Move(Data[1], GeoList[GN], SizeOf(TGeoEntry));
        Inc(GN);
      end;
    finally Cur.Free; end;
    C.Exec('COMMIT');
  except
    on Ex: Exception do
    begin
      try C.Exec('ROLLBACK'); except end;
      Note := 'reading failed: ' + Ex.Message;
      Exit;
    end;
  end;
  { The accounts are put in their places before the lock is taken, and memory gets the new list in
    one step. With the old one thrown away first, a new one that cannot be had (the memory of a
    32-bit server) would leave the server without any. A number that no row has is an empty account
    here. }
  try
    SetLength(NewList, MaxId + 100);
  except
    on Ex: Exception do
    begin
      Note := Format('reading failed: no room for %d accounts (%s)', [MaxId, Ex.Message]);
      Exit;
    end;
  end;
  for i := 0 to n - 1 do
  begin
    NewList[Ids[i] - 1] := Fresh[i];
    MarkProfileFirstUsed(NewList[Ids[i] - 1]);
  end;
  Fresh := nil;
  LockProfiles;
  try
    Profiles := NewList;
    NewList := nil;
    ProfileCount := MaxId;
    SharedForget;
    for i := 0 to n - 1 do
    begin
      SharedLink(Ids[i] - 1, Ids[i]);
      SharedVersion[Ids[i] - 1] := Versions[i];
    end;
    Dirty := nil;
    SetLength(Dirty, Length(Profiles));
    DirtyCount := 0;
    SetLength(Verdicts, VN + 100);
    VerdictCount := 0;
    for i := 0 to VN - 1 do
    begin
      Lo := V[i].A - 1;
      Hi := V[i].B - 1;
      if (Lo < 0) or (Hi < 0) or (Lo >= ProfileCount) or (Hi >= ProfileCount) or (Lo = Hi) then Continue;
      if VerdictCount >= MAX_VERDICTS then Break;
      Verdicts[VerdictCount] := V[i];
      Verdicts[VerdictCount].A := Min(Lo, Hi);
      Verdicts[VerdictCount].B := Max(Lo, Hi);
      Inc(VerdictCount);
    end;
    RebuildVerdictIndex;
    RebuildProfileIndexes;
  finally UnlockProfiles; end;
  EnterCriticalSection(GeoCritSec);
  try
    for i := 0 to GN - 1 do SharedTakeGeoLocked(GeoList[i], True);
    RebuildGeoIndex;
  finally LeaveCriticalSection(GeoCritSec); end;
  EnterCriticalSection(SharedCS);
  try
    SharedPullSeq := Seq;
    { the file on disk has the numbers it had until it is written again }
    SharedIdsReady := False;
  finally LeaveCriticalSection(SharedCS); end;
  Note := Format('%d accounts and %d decisions of the admins read', [n, VerdictCount]);
  Result := True;
end;

{ at a start from the file: what this server has that the database may lack - accounts it never
  sent, and the decisions of the admins, those taken back too (the newer decision stays, so one
  sent twice changes nothing) }
procedure SharedQueueLocal;
var
  i: Integer;
  Empty: AnsiString;
begin
  Empty := SharedEmptyData;
  LockProfiles;
  try
    SharedGrow(ProfileCount);
    for i := 0 to ProfileCount - 1 do
      if (SharedGlobal[i] = 0) and not ProfileIsEmpty(i) then
      begin
        if SharedBase[i] = '' then SharedBase[i] := Empty;
        SharedDirtyArr[i] := 1;
      end;
    SharedVerdictCount := 0;
    if Length(SharedVerdictChanges) < VerdictCount + Length(SharedUndone) then
      SetLength(SharedVerdictChanges, VerdictCount + Length(SharedUndone) + 16);
    for i := 0 to VerdictCount - 1 do
    begin
      SharedVerdictChanges[SharedVerdictCount] := Verdicts[i];
      Inc(SharedVerdictCount);
    end;
    for i := 0 to High(SharedUndone) do
    begin
      SharedVerdictChanges[SharedVerdictCount] := SharedUndone[i];
      Inc(SharedVerdictCount);
    end;
    SharedUndone := nil;
  finally UnlockProfiles; end;
end;

{ At a start from the file: rows this server knows by their number that the database has not - it came back from a copy older
  than those accounts. They go in again whole, under the same numbers, from this file. What such an account was sent with is
  its state of now, so another server that has it too adds nothing twice. The numbers stay theirs before anything is sent. }
function SharedPutBack(C: TMyConnection): Integer;
var
  R: TMyResult;
  There: array of Byte;
  i, G, Top: Integer;
begin
  Result := 0;
  Top := 0;
  There := nil;
  LockProfiles;
  try
    for i := 0 to Min(ProfileCount, Length(SharedGlobal)) - 1 do Top := Max(Top, SharedGlobal[i]);
  finally UnlockProfiles; end;
  if Top <= 0 then Exit;
  SetLength(There, Top + 1);
  FillChar(There[0], Length(There), 0);
  C.Exec('START TRANSACTION');
  try
    SharedMeta(C, 'seq', True);
    SharedNextAbove(C, Top);
    R := C.Query('SELECT id FROM af_db_profiles WHERE id BETWEEN 1 AND ' + MyInt(Top));
    try
      for i := 0 to R.RowCount - 1 do There[R.Int(i, 0)] := 1;
    finally R.Free; end;
    C.Exec('COMMIT');
  except
    try C.Exec('ROLLBACK'); except end;
    raise;
  end;
  LockProfiles;
  try
    for i := 0 to Min(ProfileCount, Length(SharedGlobal)) - 1 do
    begin
      G := SharedGlobal[i];
      if (G <= 0) or (G > Top) or (There[G] <> 0) or ProfileIsEmpty(i) then Continue;
      if SharedDirtyArr[i] = 0 then
      begin
        SharedBase[i] := SharedPackData(Profiles[i]);
        SharedDirtyArr[i] := 1;
      end;
      Inc(Result);
    end;
  finally UnlockProfiles; end;
end;

{ The accounts of the file make room for those of the database, and nothing says whether they are in it (this server joined
  once, but the numbers beside the file are gone - or the number was another server's): the file and its journal stay under a
  name of their own. '' when they could not be kept. }
function SharedKeepReplaced(const FilePath: string): string;
var
  Aside: string;
begin
  Result := '';
  if not FileExists(FilePath) then Exit;
  Aside := FilePath + '.replaced-' + FormatDateTime('yyyymmdd-hhnnss', Now);
  if not KeepAsBak(FilePath, Aside) then Exit;
  if FileExists(JournalNameFor(FilePath)) then CopyFileTo(JournalNameFor(FilePath), Aside + '.jrn');
  Result := ExtractFileName(Aside);
end;

{ Engine = mysql, on the thread that reads the database file, after the file (and its journal)
  is in memory. True when the accounts come from the shared database now - they carry its
  numbers, and the file is to be written from them. False when the database could not be
  reached: with the numbers beside the file the server works from the file and the exchange
  starts once the database answers (AllowOffline); without them this run works from the file
  alone, and the server joins the database at a start when it answers. }
function SharedStart(const FilePath: string; AllowOffline: Boolean; out Note: string): Boolean;
var
  C: TMyConnection;
  HasDisk, Queued, KeepOld: Boolean;
  Seq, Size: Int64;
  T, TL: Double;
  Part, Why: string;
  Had, i: Integer;
begin
  Result := False;
  Note := '';
  Queued := False;
  KeepOld := False;
  Had := 0;
  SharedStopping := False;
  { a new run: the other servers are read again before anything is cut (af_web.inc) }
  WebStartRun;
  EnterCriticalSection(SharedCS);
  try
    SharedPath := FilePath;
    SharedIdsReady := True;
    SharedPendingOnDisk := False;
    SharedOnline := False;
    SharedEver := False;
    SharedFailures := 0;
    SharedLastError := '';
    SharedSeqBack := '';
    SharedTwin := False;
    SharedRunNo := (DateTimeToUnix(NowUtc) shl 22) or Int64((LongWord(GetProcessID) xor LongWord(GetTickCount64)) and $3FFFFF);
    SharedRunSaid := False;
    SharedRounds := 0;
    SharedWritten := 0;
    SharedRead := 0;
    SharedDiskAt := GetTickCount64;
    if SnapshotStamp(FilePath, Size, T, TL) then
    begin
      SharedFileSize := Size;
      SharedFileTime := T;
    end
    else
    begin
      SharedFileSize := 0;
      SharedFileTime := 0;
    end;
  finally LeaveCriticalSection(SharedCS); end;
  LockProfiles;
  try
    for i := 0 to ProfileCount - 1 do
      if not ProfileIsEmpty(i) then Inc(Had);
    SharedForget;
    HasDisk := SharedReadDisk(Seq);
    SharedOn := True;
  finally UnlockProfiles; end;
  EnterCriticalSection(SharedCS);
  try
    SharedPullSeq := Seq;
    SharedPendingOnDisk := HasDisk;
  finally LeaveCriticalSection(SharedCS); end;
  C := nil;
  try
    try
      C := NewMysqlConnection;
      { A first server that brings many accounts holds the others' turn for a while, and the
        one that waits sees nothing from the database meanwhile: without the longer time limit
        it gave up after 30 seconds, whatever the database said it would wait. This is the
        thread that reads the database, never the game; the end of the server cuts it. }
      C.IOTimeoutMs := 610000;
      ConnectMysql(C);
      C.Exec('SET SESSION innodb_lock_wait_timeout = 600');
      SharedPrepare(C);
      SharedRunSay(C);
      if SharedMeta(C, 'joined_' + IntToStr(Settings.MysqlServerId), False) < 0 then
      begin
        { the first start of this server on this database; what lay beside the file belonged to
          another one }
        HasDisk := False;
        LockProfiles;
        try
          SharedForget;
        finally UnlockProfiles; end;
        if not SharedJoin(C, Part) then raise Exception.Create(Part);
        Note := Part;
      end
      else if HasDisk then
      begin
        { what changed here while the database could not be reached goes in before it is read }
        SharedQueueLocal;
        Queued := True;
        i := SharedPutBack(C);
        if i > 0 then Note := Format('%d accounts were not in the database any more (a restored copy?) and went back into it ' +
          'from this server', [i]);
        DropMysqlConnection(C);
        { all of it, AFS_PUSH profiles per exchange, before the database is read }
        repeat
          if not SharedRound(False, Why) then raise Exception.Create(Why);
        until not SharedPushMore;
        C := NewMysqlConnection;
        ConnectMysql(C);
      end
      else
      begin
        Note := 'nothing beside the file says which account here is which in the database, so the ' +
          'database is taken as it is';
        KeepOld := Had > 0;
      end;
      if not SharedReadAll(C, Part) then raise Exception.Create(Part);
      if Note <> '' then Note := Note + '; ';
      Note := Note + Part;
      { only now: a start that fails before this writes no new file and would leave one more copy }
      if KeepOld then
      begin
        Part := SharedKeepReplaced(FilePath);
        if Part <> '' then
          Note := Note + Format('; the file this server had (%d accounts) is kept as %s - if MysqlServerId = %d is the number ' +
            'of another server, give this one its own and put that file back', [Had, Part, Settings.MysqlServerId]);
      end;
      EnterCriticalSection(SharedCS);
      try
        SharedOnline := True;
        SharedEver := True;
        SharedLastOk := Now;
      finally LeaveCriticalSection(SharedCS); end;
      Result := True;
    except
      on Ex: Exception do
      begin
        EnterCriticalSection(SharedCS);
        try
          SharedLastError := Ex.Message;
          SharedFailures := 1;
        finally LeaveCriticalSection(SharedCS); end;
        if HasDisk and AllowOffline then
        begin
          if not Queued then SharedQueueLocal;
          Note := Ex.Message + ' - the server works from the file, and its changes go in once the database answers';
        end
        else
        begin
          LockProfiles;
          try
            SharedOn := False;
            SharedForget;
          finally UnlockProfiles; end;
          EnterCriticalSection(SharedCS);
          try
            SharedPath := '';
          finally LeaveCriticalSection(SharedCS); end;
          { nothing says which account here is which in the database, so what this run changes
            cannot go in later: a server that joined before takes the database as it is at its
            next start (only one that never joined brings its file then) }
          Note := Ex.Message + ' - this run works from the file alone, and what it changes does not go to the ' +
            'database';
        end;
      end;
    end;
  finally
    DropMysqlConnection(C);
  end;
  if SharedOn and not ShuttingDown then
  begin
    if SharedWake = nil then SharedWake := RTLEventCreate;
    SharedThread := TSharedThread.Create(False);
  end;
end;

{ The end: the last exchange (a few seconds at most), and the numbers beside the file. Cleanup
  calls it twice. A thread that hangs (a disk or a name server that does not answer) is left
  running: it may hold the locks of the file beside the database, so nothing here waits for them,
  and what it still uses stays. }
procedure SharedStop;
var
  Deadline: QWord;
begin
  if SharedThread <> nil then
  begin
    SharedStopping := True;
    if not SharedLeft then
    begin
      if SharedWake <> nil then RTLEventSetEvent(SharedWake);
      { ThreadGone: a thread Windows already ended at the exit of the process never says it has
        finished, and waiting for it would take the whole time for nothing }
      Deadline := GetTickCount64 + 5000;
      while not ThreadGone(SharedThread) and (GetTickCount64 < Deadline) do Sleep(10);
      { The database does not answer in time: its connections are cut, and cut again while the
        thread ends - one cut alone would leave the last exchange free to open a new connection and
        wait out its whole time limit (30 seconds) with the server stopping. }
      Deadline := GetTickCount64 + 5000;
      while not ThreadGone(SharedThread) and (GetTickCount64 < Deadline) do
      begin
        AbortMysqlConnections;
        Sleep(20);
      end;
    end;
    if not ThreadEnded(SharedThread, 0) then
    begin
      if not SharedLeft then
        LogEvent('the exchange with the shared database did not stop in time and was left running');
      SharedLeft := True;
      Exit;
    end;
    FreeAndNil(SharedThread);
  end;
  if SharedOn then
  begin
    SharedWriteDisk;
    LockProfiles;
    try
      SharedOn := False;
    finally UnlockProfiles; end;
  end;
  if SharedWake <> nil then
  begin
    RTLEventDestroy(SharedWake);
    SharedWake := nil;
  end;
end;

{ the exchange stands still until the next start; Twin: because of another server with the same number }
function SharedPaused(out Twin: Boolean): Boolean;
begin
  EnterCriticalSection(SharedCS);
  Result := SharedSeqBack <> '';
  Twin := SharedTwin;
  LeaveCriticalSection(SharedCS);
end;

function SharedStatus: string;
begin
  EnterCriticalSection(SharedCS);
  try
    if SharedPath = '' then
    begin
      if SharedLastError <> '' then
        Result := 'not joined (' + SharedLastError + '): this run works from the file alone, and what it changes ' +
          'does not go to the database'
      else
        Result := 'starting';
    end
    else if SharedSeqBack <> '' then
      Result := 'paused: ' + SharedSeqBack
    else if SharedOnline then
      Result := Format('exchanging every %d s: %d exchanges, %d accounts sent, %d received, the last one at %s',
        [Settings.SyncSeconds, SharedRounds, SharedWritten, SharedRead, FormatDateTime('hh:nn:ss', SharedLastOk)])
    else if SharedEver then
      Result := 'not answering (' + SharedLastError + '), the changes wait here and go in once it answers'
    else
      Result := 'not reached yet (' + SharedLastError + '), working from the file; the changes go in once it answers';
  finally LeaveCriticalSection(SharedCS); end;
  if SharedMissed > 0 then Result := Result + Format(' | %d changes without their state before', [SharedMissed]);
end;

function Get_Mysql_Status(): PChar; cdecl;
var
  Err: string;
begin
  if Settings.MysqlEngine = ENGINE_BIN then
    TempStringResult := 'off (Engine = local)'
  else if Settings.MysqlHost = '' then
    TempStringResult := 'off (no MysqlHost in settings.ini)'
  else if Settings.MysqlEngine = ENGINE_MYSQL then
    TempStringResult := Format('one database for every server, %s:%d/%s, this is server %d: ', [Settings.MysqlHost,
      Settings.MysqlPort, Settings.MysqlDatabase, Settings.MysqlServerId]) + SharedStatus
  else
  begin
    EnterCriticalSection(MirrorCS);
    try
      TempStringResult := Format('a copy for websites, read back at start when the file is missing or older, %s:%d/%s',
        [Settings.MysqlHost, Settings.MysqlPort, Settings.MysqlDatabase]);
      if MirrorServer <> '' then TempStringResult := TempStringResult + ' (' + MirrorServer + ')';
      if MirrorRuns > 0 then
        TempStringResult := TempStringResult + Format(', %d copies, the last one %s: %d rows in %.1f s',
          [MirrorRuns, FormatDateTime('yyyy-mm-dd hh:nn', MirrorLastRun), MirrorRows, MirrorMillis / 1000])
      else
        TempStringResult := TempStringResult + ', no copy written yet';
      if MirrorBusy then TempStringResult := TempStringResult + ', writing one now';
      Err := MirrorLastError;
    finally LeaveCriticalSection(MirrorCS); end;
    if Err <> '' then TempStringResult := TempStringResult + ' | last problem: ' + Err;
  end;
  Result := PChar(TempStringResult);
end;
