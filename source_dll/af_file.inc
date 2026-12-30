{ ---------------------------------------------------------------------------------------
  AntiFake Extended - the database file: the thread that reads it back and the one that writes it.
  --------------------------------------------------------------------------------------- }

constructor TLoadThread.Create(const APath: string; TryMysql: Boolean);
begin inherited Create(True); FreeOnTerminate := False; FFilePath := APath; FTryMysql := TryMysql; end;

{ true only when the file really still holds the whole record }
function GrabBytes(FS: TStream; var Buf; Size: Integer): Boolean;
begin
  Result := (Size >= 0) and (FS.Size - FS.Position >= Size) and (FS.Read(Buf, Size) = Size);
end;

procedure TLoadThread.Execute;
var
  FS: TFileStream;
  Magic, Version: Cardinal;
  i, j, Count, GeoN, VCount, KeptN: Integer;
  TailOk: Boolean;
  CutSection: string;
  VerdictN: Integer;
  FreshVerdicts, Kept: TVerdictArray;
  Fresh: TProfileArray;
  FreshGeo: array of TGeoEntry;
  Opened, Ok: Boolean;
  Aside: string;

  procedure AddNote(const Text: string);
  begin
    if LoadNote <> '' then LoadNote := LoadNote + '; ';
    LoadNote := LoadNote + Text;
  end;

  { A copy being made or a virus scan may hold the file for a moment. False, with the reason in the
    note, when it stays out of reach. }
  function OpenFile: Boolean;
  const
    TRIES = 10;
    WAIT_MS = 200;
  var
    n, q: Integer;
    Why: string;
  begin
    Result := False;
    Why := '';
    for n := 1 to TRIES do
    begin
      if Terminated then Exit;
      try
        FS := TFileStream.Create(FFilePath, fmOpenRead or fmShareDenyWrite);
        Exit(True);
      except
        on E: Exception do Why := E.Message;
      end;
      if n < TRIES then Sleep(WAIT_MS);
    end;
    { 'Unable to open file "<path>": <what the system says>' }
    q := Pos('": ', Why);
    if q > 0 then Why := Copy(Why, q + 3, Length(Why));
    while (Why <> '') and (Why[Length(Why)] in ['.', ' ', #13, #10]) do SetLength(Why, Length(Why) - 1);
    AddNote('the file could not be opened (' + Why + ')');
  end;

  { the file could not be read: it goes aside under a name of its own, never deleted, and so
    does its journal - the next full write would start that one again from nothing }
  procedure PutAside;
  begin
    Aside := FFilePath + '.unreadable-' + FormatDateTime('yyyymmdd-hhnnss', Now);
    if RenameFile(FFilePath, Aside) then
    begin
      AddNote('the file could not be read and was put aside as ' + ExtractFileName(Aside));
      if FileExists(JournalNameFor(FFilePath)) then RenameFile(JournalNameFor(FFilePath), Aside + '.jrn');
    end
    else
      AddNote('the file could not be read');
  end;

  { no database: the file stays untouched and nothing is saved over it until an admin looks at it }
  procedure GiveUp;
  begin
    LoadFailed := True;
    LoadError := True;
    LoadComplete := True;
    LoadInProgress := False;
  end;

  { Engine = mysql: the shared database takes the place of the file (af_shared.inc). True when
    the accounts carry the numbers of the database now: the file is written from them at once,
    and the journal starts with that file - the one on disk still belongs to the old file. }
  function SharedWanted: Boolean;
  begin
    Result := (Settings.MysqlEngine = ENGINE_MYSQL) and (Trim(Settings.MysqlHost) <> '') and not Terminated;
  end;

  function SharedAtLoad(AllowOffline: Boolean): Boolean;
  var
    Note: string;
  begin
    Result := SharedStart(FFilePath, AllowOffline, Note);
    if Note <> '' then AddNote('shared database: ' + Note);
    if Result then
    begin
      EnterCriticalSection(JournalCS);
      try
        JournalPath := '';
      finally LeaveCriticalSection(JournalCS); end;
      SaveAfterLoad := True;
    end;
  end;

  function ReadList(var Arr: TBinaryOtherDataArray; N: Integer): Boolean;
  var k: Integer;
  begin
    Result := False;
    SetLength(Arr, N);
    for k := 0 to N - 1 do
      if not GrabBytes(FS, Arr[k], SizeOf(TBinaryOtherData)) then Exit;
    Result := True;
  end;

begin
  GuardWorkerThread;
  { what an earlier load said, or asked for, is not about this one }
  LoadNote := '';
  SaveAfterLoad := False;
  JournalReplayed := 0;
  { the script prints the note after the load, and keeps it in the log }
  MoveNote := MoveOldDatabase(FFilePath);
  SetLoadedPath(FFilePath);
  try
    { Engine = mirror: the copy in the tables is read when it is newer than the file. The file
      is then written from it at once, so the two agree again; the one that was there is kept
      as .bak by the write. The write is started by the game thread (Save_After_Load), which
      owns every full write: two threads starting one could free the same thread twice. }
    if FTryMysql then
      if TryMysqlLoad(FFilePath, False) then
      begin
        SaveAfterLoad := True;
        LoadComplete := True; LoadInProgress := False;
        Exit;
      end;
    if not FileExists(FFilePath) then begin
      LockProfiles;
      try
        ProfileCount := 0;
        SetLength(Profiles, 100);
        RebuildProfileIndexes;
      finally UnlockProfiles; end;
      if SharedWanted then
        SharedAtLoad(True)
      { A new database: the file is written at once (Save_After_Load), so the journal - which
        belongs to a file on disk - keeps what changes from the first minute, and a server killed
        before the first full write loses seconds, not the quarter of an hour until it. Not with
        Engine = mirror: its copy in MySQL, unread now, would lose to a newer file at the next
        start. }
      else if not FTryMysql then
        SaveAfterLoad := True;
      LoadComplete := True; LoadInProgress := False; Exit;
    end;
    GeoN := 0;
    VerdictN := 0;
    FreshVerdicts := nil;
    Kept := nil;
    Fresh := nil;
    FreshGeo := nil;
    FS := nil;
    Version := 0;
    Opened := OpenFile;
    try
      { everything is read into Fresh first: a truncated or foreign file never replaces
        the profiles the server is working with }
      Ok := Opened and GrabBytes(FS, Magic, SizeOf(Magic)) and (Magic = BINARY_MAGIC);
      if Ok then
        Ok := GrabBytes(FS, Version, SizeOf(Version)) and (Version >= 1) and (Version <= BINARY_VERSION);
      if Ok then
        Ok := GrabBytes(FS, Count, SizeOf(Count)) and (Count >= 0) and
              (Int64(Count) * SizeOf(TBinaryProfile) <= FS.Size - FS.Position);
      if Ok then begin
        SetLength(Fresh, Count);
        for i := 0 to Count - 1 do begin
          if Terminated then begin Ok := False; Break; end;
          if not GrabBytes(FS, Fresh[i].Profile, SizeOf(TBinaryProfile)) then begin Ok := False; Break; end;
          if not ReadList(Fresh[i].OtherNames, Fresh[i].Profile.OtherNamesCount) then begin Ok := False; Break; end;
          if not ReadList(Fresh[i].OtherSteams, Fresh[i].Profile.OtherSteamsCount) then begin Ok := False; Break; end;
          if not ReadList(Fresh[i].OtherHWIDs, Fresh[i].Profile.OtherHWIDsCount) then begin Ok := False; Break; end;
          if not ReadList(Fresh[i].OtherIPs, Fresh[i].Profile.OtherIPsCount) then begin Ok := False; Break; end;
          if (i mod 500 = 0) then Sleep(1);
        end;
      end;
      { the locations are extra data: a damaged tail only costs the geo cache }
      if Ok and (Version >= 3) then
        if GrabBytes(FS, Count, SizeOf(Count)) and (Count >= 0) and
           (Int64(Count) * SizeOf(TGeoEntry) <= FS.Size - FS.Position) then begin
          SetLength(FreshGeo, Count);
          GeoN := Count;
          for i := 0 to Count - 1 do
            if not GrabBytes(FS, FreshGeo[i], SizeOf(TGeoEntry)) then begin GeoN := i; Break; end;
        end;
      { after the locations the file holds a list of sections, each behind its own magic
        word: a file written before them simply has none, and an unknown word ends the
        reading. A damaged section ends it as well: the sections carry no length, so the ones
        after it cannot be found and are lost with it. }
      { a section whose magic word was read but whose content is cut short or does not fit is an
        incomplete reading (CutSection names it): like a file that cannot be read, the file stays as
        it is and nothing is saved over it (that would make the loss of the rest final) }
      { (nothing of it when the file could not be opened: Ok is False then) }
      TailOk := Ok;
      CutSection := '';
      while TailOk and (FS.Size - FS.Position >= SizeOf(Cardinal)) do
      begin
        if not GrabBytes(FS, Magic, SizeOf(Magic)) then Break;
        if Magic = VISITS_MAGIC then
        begin
          CutSection := 'visits';
          if not (GrabBytes(FS, Count, SizeOf(Count)) and (Count >= 0) and
                  (Count <= Length(Fresh))) then begin TailOk := False; Break; end;
          for i := 0 to Count - 1 do
          begin
            if not GrabBytes(FS, VCount, SizeOf(VCount)) then begin TailOk := False; Break; end;
            { an account with more visits than it may keep (VisitKeepCount = 0 wrote them all in
              2.0) is read whole and keeps the newest: refusing it would end the reading of the
              visits of every account after it, and of the Steam and the decisions sections }
            if (VCount < 0) or (VCount > MAX_VISITS_READ) or
               (Int64(VCount) * SizeOf(TVisitEntry) > FS.Size - FS.Position) then
            begin TailOk := False; Break; end;
            SetLength(Fresh[i].Visits, VCount);
            for j := 0 to VCount - 1 do
              if not GrabBytes(FS, Fresh[i].Visits[j], SizeOf(TVisitEntry)) then
              begin
                SetLength(Fresh[i].Visits, j);
                TailOk := False;
                Break;
              end;
            if not TailOk then Break;
            KeepNewestVisits(Fresh[i].Visits, MAX_VISITS_HARD);
          end;
        end
        else if Magic = STEAM_MAGIC then
        begin
          CutSection := 'Steam';
          if not (GrabBytes(FS, Count, SizeOf(Count)) and (Count >= 0) and
                  (Count <= Length(Fresh)) and
                  (Int64(Count) * SizeOf(TSteamInfo) <= FS.Size - FS.Position)) then begin TailOk := False; Break; end;
          for i := 0 to Count - 1 do
            if not GrabBytes(FS, Fresh[i].Steam, SizeOf(TSteamInfo)) then
            begin TailOk := False; Break; end;
        end
        else if Magic = VERDICT_MAGIC then
        begin
          CutSection := 'decisions';
          if not (GrabBytes(FS, Count, SizeOf(Count)) and (Count >= 0) and
                  (Count <= MAX_VERDICTS) and
                  (Int64(Count) * SizeOf(TPairVerdict) <= FS.Size - FS.Position)) then begin TailOk := False; Break; end;
          SetLength(FreshVerdicts, Count);
          VerdictN := Count;
          for i := 0 to Count - 1 do
            if not GrabBytes(FS, FreshVerdicts[i], SizeOf(TPairVerdict)) then
            begin VerdictN := i; TailOk := False; Break; end;
        end
        else
        begin
          { an unknown word ends the reading (a section of a newer version) }
          CutSection := '';
          Break;
        end;
        if TailOk then CutSection := '';
      end;
      if Ok and not TailOk and (CutSection <> '') then
      begin
        Ok := False;
        AddNote('the ' + CutSection + ' section of the file is cut short (incomplete reading)');
      end;
    finally FS.Free; end;

    if not Ok then begin
      { the file cannot be read. With Engine = mysql the shared database holds everything the
        file did: the file is put aside under a name of its own (never deleted) and written anew
        from the database. }
      if SharedWanted then
      begin
        LockProfiles;
        try
          ProfileCount := 0;
          Profiles := nil;
          SetLength(Profiles, 100);
          VerdictCount := 0;
          RebuildVerdictIndex;
          RebuildProfileIndexes;
        finally UnlockProfiles; end;
        if SharedAtLoad(False) then
        begin
          PutAside;
          LoadComplete := True; LoadInProgress := False;
          Exit;
        end;
      end;
      { With Engine = mirror the copy in MySQL may still hold it all: then the file is put aside
        under a name of its own (never deleted) and written anew. Not for a file that is only out
        of reach: it is good, and newer than the copy. }
      if Opened and FTryMysql and not Terminated then
        if TryMysqlLoad(FFilePath, True) then
        begin
          PutAside;
          SaveAfterLoad := True;
          LoadComplete := True; LoadInProgress := False;
          Exit;
        end;
      if Opened then
        AddNote('take the last good copy (' + ExtractFileName(FFilePath) + '.bak, or one of /storage backups)');
      GiveUp;
      Exit;
    end;

    { and on top of it whatever happened after the last full write - the decisions of the
      admins as well: the journal holds all of them. Also when the journal is off now: the stop
      before it was turned off wrote nothing else. }
    i := Length(Fresh);
    JournalReplayed := JournalReplay(FFilePath, Fresh, i, FreshVerdicts, VerdictN);
    if i > Length(Fresh) then SetLength(Fresh, i);

    { Everything is put right before a lock is taken: a date that is no date (a damaged file) is
      taken as "never" - comparing one raises an exception on the game thread, at a join - and the
      oldest entry of a kind is marked as the first one: older versions marked every entry. }
    Count := Length(Fresh);
    for i := 0 to Count - 1 do
    begin
      SaneProfile(Fresh[i]);
      MarkProfileFirstUsed(Fresh[i]);
    end;
    { a decision about an account that is gone means nothing any more }
    SetLength(Kept, VerdictN + 100);
    KeptN := 0;
    for i := 0 to VerdictN - 1 do
      if (FreshVerdicts[i].A >= 0) and (FreshVerdicts[i].A < Count) and
         (FreshVerdicts[i].B >= 0) and (FreshVerdicts[i].B < Count) and
         (FreshVerdicts[i].A <> FreshVerdicts[i].B) then
      begin
        Kept[KeptN] := FreshVerdicts[i];
        SaneDate(Kept[KeptN].Decided);
        Inc(KeptN);
      end;
    FreshVerdicts := nil;
    { the room for new players is made here too: the lists change hands in one step under the lock.
      Copied there profile by profile, every join would wait, and a list that cannot be had after
      the old one is thrown away (the memory of a 32-bit server) would leave the server without
      any. }
    SetLength(Fresh, Count + 100);
    for i := 0 to GeoN - 1 do
    begin
      SaneDate(FreshGeo[i].LastUpdated);
      { entries written before 20.09.2026 hold raw UTF-8; the same conversion repairs them,
        and text that is already converted is left alone }
      SetKeptString(FreshGeo[i].Continent, string(FreshGeo[i].Continent));
      SetKeptString(FreshGeo[i].Country, string(FreshGeo[i].Country));
      SetKeptString(FreshGeo[i].Region, string(FreshGeo[i].Region));
      SetKeptString(FreshGeo[i].City, string(FreshGeo[i].City));
      SetKeptString(FreshGeo[i].ISP, string(FreshGeo[i].ISP));
      SetKeptString(FreshGeo[i].ReverseDNS, string(FreshGeo[i].ReverseDNS));
      SetKeptString(FreshGeo[i].Timezone, string(FreshGeo[i].Timezone));
    end;
    SetLength(FreshGeo, GeoN + 100);

    LockProfiles;
    try
      Profiles := Fresh;
      ProfileCount := Count;
      Dirty := nil;
      SetLength(Dirty, Length(Profiles));
      DirtyCount := 0;
      Verdicts := Kept;
      VerdictCount := KeptN;
      RebuildVerdictIndex;
      RebuildProfileIndexes;
    finally UnlockProfiles; end;
    Fresh := nil;
    Kept := nil;

    EnterCriticalSection(GeoCritSec);
    try
      GeoCache := FreshGeo;
      GeoCount := GeoN;
      RebuildGeoIndex;
    finally LeaveCriticalSection(GeoCritSec); end;
    FreshGeo := nil;

    if SharedWanted then
      if SharedAtLoad(True) then
      begin
        LoadComplete := True; LoadInProgress := False;
        Exit;
      end;

    { From here on every change is written to the journal as it happens. A journal that was put on
      top of the file is not started again here: until the file holds what it gave, it is the only
      copy of that on disk - started again empty, a second stop before the next full write (a
      restart, a /recompile, an empty server that never writes) would lose those changes. The file
      is written at once instead (Save_After_Load), and that write starts the journal again. }
    if JournalReplayed > 0 then
      SaveAfterLoad := True
    else if Settings.JournalSeconds > 0 then
      JournalStart(FFilePath);
    LoadComplete := True; LoadInProgress := False;
  except
    on E: Exception do
    begin
      AddNote('the reading failed: ' + E.Message);
      LogEvent('the reading of the database failed: ' + E.Message);
      GiveUp;
    end;
  end;
end;

{ how a full write ended: the admin who asked hears it, and the console hears a failure }
procedure SaveDone(const Path: string; Asker, Session: Integer; Started: QWord; Failed: Boolean);
var
  SR: TSearchRec;
  Size: Int64;
begin
  if Failed then
  begin
    if Asker > 0 then
      NoticeFor(Asker, Session, Settings.ColError, 'The database could not be written - the file that was there is kept.');
    if Asker <> CONSOLE_SLOT then
      Notice(CONSOLE_SLOT, Settings.ColError, 'The database could not be written - the file that was there is kept.');
    Exit;
  end;
  if Asker <= 0 then Exit;
  Size := 0;
  if FindFirst(Path, faAnyFile, SR) = 0 then
  begin
    Size := SR.Size;
    FindClose(SR);
  end;
  NoticeFor(Asker, Session, Settings.ColGood, Format('The database is written: %d accounts, %d KB, in %.1f s.',
    [ProfileCount, Size div 1024, (GetTickCount64 - Started) / 1000]));
end;

constructor TSaveThread.Create(const APath: string; AAsker, ASession: Integer);
begin
  inherited Create(True);
  FreeOnTerminate := False;
  FFilePath := APath;
  FAsker := AAsker;
  FSession := ASession;
  FStarted := GetTickCount64;
end;

{ Profiles that went into the journal while this write ran may be missing from the file, and
  the journal that held them was just started again: they go into the new one, and so do the
  decisions of the admins. The flag goes down under the same lock, so the journal never misses
  the moment. }
procedure SaveFinished(Failed: Boolean);
var
  i: Integer;
begin
  LockProfiles;
  try
    for i := 0 to SaveFlushedCount - 1 do JournalMark(SaveFlushed[i]);
    SaveFlushedCount := 0;
    if SaveVerdictsFlushed then VerdictsDirty := True;
    SaveVerdictsFlushed := False;
    SaveError := Failed;
    SaveComplete := True;
    SaveInProgress := False;
  finally UnlockProfiles; end;
end;

procedure TSaveThread.Execute;
const
  CHUNK_BYTES = 1024 * 1024;
var FS: TFileStream; Magic, Version: Cardinal; i, j, Count, VCount, GeoN: Integer; TempPath, BakPath: string; Ok: Boolean;
  Failed: Boolean;
  GeoCopy: array of TGeoEntry;
  Chunk: TMemoryStream;

  { what was packed goes to the file in large blocks, outside every lock: a join waits for the
    copy of one profile into memory, never for the disk }
  procedure Spill(All: Boolean);
  begin
    if (Chunk.Position > 0) and (All or (Chunk.Position >= CHUNK_BYTES)) then
    begin
      FS.WriteBuffer(Chunk.Memory^, Chunk.Position);
      Chunk.Position := 0;
    end;
  end;

begin
  GuardWorkerThread;
  Failed := False;
  GeoCopy := nil;
  Chunk := TMemoryStream.Create;
  try
    TempPath := FFilePath + '.tmp';
    if ExtractFilePath(FFilePath) <> '' then ForceDirectories(ExtractFilePath(FFilePath));
    FS := TFileStream.Create(TempPath, fmCreate);
    try
      Magic := BINARY_MAGIC; Version := BINARY_VERSION;
      FS.WriteBuffer(Magic, SizeOf(Magic));
      FS.WriteBuffer(Version, SizeOf(Version));

      LockProfiles;
      Count := ProfileCount;
      UnlockProfiles;

      FS.WriteBuffer(Count, SizeOf(Count));

      for i := 0 to Count - 1 do begin
        if Terminated then Break;
        LockProfiles;
        try
          { the header of a profile says how many entries follow, so it is taken from the lists }
          CountOthers(Profiles[i], Profiles[i].Profile);
          Chunk.WriteBuffer(Profiles[i].Profile, SizeOf(TBinaryProfile));
          for j := 0 to Length(Profiles[i].OtherNames) - 1 do Chunk.WriteBuffer(Profiles[i].OtherNames[j], SizeOf(TBinaryOtherData));
          for j := 0 to Length(Profiles[i].OtherSteams) - 1 do Chunk.WriteBuffer(Profiles[i].OtherSteams[j], SizeOf(TBinaryOtherData));
          for j := 0 to Length(Profiles[i].OtherHWIDs) - 1 do Chunk.WriteBuffer(Profiles[i].OtherHWIDs[j], SizeOf(TBinaryOtherData));
          for j := 0 to Length(Profiles[i].OtherIPs) - 1 do Chunk.WriteBuffer(Profiles[i].OtherIPs[j], SizeOf(TBinaryOtherData));
        finally UnlockProfiles; end;
        Spill(False);
      end;
      Spill(True);

      { the number and the entries are taken under the same lock: with a lookup that ends in between
        the file would hold one entry more than its number says, and the reading would stop there.
        They are copied, and written after the lock: a join waits for no disk. }
      EnterCriticalSection(GeoCritSec);
      try
        GeoN := GeoCount;
        SetLength(GeoCopy, GeoN);
        for i := 0 to GeoN - 1 do GeoCopy[i] := GeoCache[i];
      finally
        LeaveCriticalSection(GeoCritSec);
      end;
      FS.WriteBuffer(GeoN, SizeOf(GeoN));
      for i := 0 to GeoN - 1 do
      begin
        Chunk.WriteBuffer(GeoCopy[i], SizeOf(TGeoEntry));
        Spill(False);
      end;
      Spill(True);
      GeoCopy := nil;

      { the visits, in their own section }
      Magic := VISITS_MAGIC;
      FS.WriteBuffer(Magic, SizeOf(Magic));
      FS.WriteBuffer(Count, SizeOf(Count));
      for i := 0 to Count - 1 do
      begin
        LockProfiles;
        try
          VCount := Length(Profiles[i].Visits);
          Chunk.WriteBuffer(VCount, SizeOf(VCount));
          for j := 0 to VCount - 1 do
            Chunk.WriteBuffer(Profiles[i].Visits[j], SizeOf(TVisitEntry));
        finally UnlockProfiles; end;
        Spill(False);
      end;
      Spill(True);

      { and what Steam says about the accounts, in a section of its own }
      Magic := STEAM_MAGIC;
      FS.WriteBuffer(Magic, SizeOf(Magic));
      FS.WriteBuffer(Count, SizeOf(Count));
      for i := 0 to Count - 1 do
      begin
        LockProfiles;
        try
          Chunk.WriteBuffer(Profiles[i].Steam, SizeOf(TSteamInfo));
        finally UnlockProfiles; end;
        Spill(False);
      end;
      Spill(True);

      { and what the admins decided about pairs of accounts }
      Magic := VERDICT_MAGIC;
      FS.WriteBuffer(Magic, SizeOf(Magic));
      LockProfiles;
      try
        VCount := VerdictCount;
        Chunk.WriteBuffer(VCount, SizeOf(VCount));
        for i := 0 to VCount - 1 do Chunk.WriteBuffer(Verdicts[i], SizeOf(TPairVerdict));
      finally UnlockProfiles; end;
      Spill(True);
      { on the disk before it takes the place of the file: a power cut right after the rename would
        leave the new name on blocks that were never written }
      if not Terminated and not SyncFileHandle(FS.Handle) then
      begin
        { a file the system could not put on the disk does not take the place of the old one: the
          old file and the journal stay, and the save is a failed one }
        LogEvent('the new database could not be put on the disk (the system refused to flush it): ' +
          TempPath + ' - the old file stays');
        raise EInOutError.Create('flush failed');
      end;
    finally FS.Free; end;
    { a write that was stopped half way is no database: it stays in the .tmp and says so }
    if Terminated then Failed := True
    else begin
      { The new file takes the place of the old one in one step, and the old one stays as .bak. With
        a rename to .bak first and one into its place after that, a server killed in between would
        start with no database at all, and its next write would throw the .bak away. }
      BakPath := FFilePath + '.bak';
      if FileExists(FFilePath) then
        if not KeepAsBak(FFilePath, BakPath) then
          LogEvent('the .bak of the database could not be made: ' + BakPath);
      Ok := ReplaceFileAtomic(TempPath, FFilePath);
      if not Ok then
        { nothing was replaced: the old file is where it was, and the failure is reported }
        Failed := True
      else begin
        { first: a server killed before this takes the shared database as it is at its next start,
          without what waited here }
        SharedAfterSave(FFilePath);
        { everything up to here is in the file now, so the journal starts again empty and
          a copy of the finished file is put aside }
        if Settings.JournalSeconds > 0 then JournalStart(FFilePath);
        { a database without accounts (the first write of a new one) is worth no copy, and its
          copy would hold off the first real one for BackupHours }
        if Count > 0 then KeepBackup(FFilePath);
      end;
    end;
  except
    on E: Exception do
    begin
      Failed := True;
      LogEvent('the full write of the database failed: ' + E.Message);
    end;
  end;
  Chunk.Free;
  SaveFinished(Failed);
  SaveDone(FFilePath, FAsker, FSession, FStarted, Failed);
end;
