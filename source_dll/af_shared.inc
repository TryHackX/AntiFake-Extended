{ ---------------------------------------------------------------------------------------
  AntiFake Extended - Engine = mysql: one database for every game server.

  The tables af_db_profiles, af_db_verdicts and af_db_geo hold the accounts, the decisions of
  the admins and the places of all servers together. Every server keeps the whole of it in
  memory - a join, a search and a list read memory, so nothing ever waits for the database -
  and a thread of its own exchanges the changes with the tables every SyncSeconds:
  - what changed here goes in as a three-way merge (SharedMerge3): the thread locks the row,
    reads what the other servers wrote, puts this server's changes since the last exchange on
    top and writes the result. Counters of several servers add up and nothing is overwritten,
    however many servers write at once. The writers take turns on one row of af_db_meta, which
    also numbers the changes (seq);
  - what the other servers wrote since the last exchange (a higher seq) comes back and goes into
    memory the same way.
  The script holds the numbers of the accounts while the server runs, so an account never moves
  while it runs: the database knows it under a number of its own, and every start gives each
  account the number of the database. A player new on two servers at once becomes one account
  the way a join finds one on a single server: through the Steam account, or without a Steam
  account the database knows, through the computer of an account without Steam. The file stays
  as a cache. Beside it (<file>.shared) is which account here is which in the database, and
  what has not reached the database yet: with that, a server that cannot reach the database
  works from the file and sends what it collected once the database answers; without it the
  run works from the file alone and sends nothing.
  --------------------------------------------------------------------------------------- }

const
  AFS_PROFILE_COLS: array[0..11] of AnsiString = (
    'id INT NOT NULL', 'name VARCHAR(64) NOT NULL DEFAULT ''''', 'steam VARCHAR(32) NULL', 'computer VARCHAR(32) NULL',
    'address VARCHAR(46) NULL', 'last_played DATETIME NULL', 'time_played BIGINT NOT NULL DEFAULT 0',
    'data MEDIUMBLOB NULL', 'version BIGINT NOT NULL DEFAULT 0', 'seq BIGINT NOT NULL DEFAULT 0',
    'updated_by INT NOT NULL DEFAULT 0', 'updated_at DATETIME NULL');
  AFS_PROFILE_KEYS = 'PRIMARY KEY (id), KEY idx_seq (seq), KEY idx_steam (steam), KEY idx_computer (computer), ' +
    'KEY idx_name (name)';
  AFS_VERDICT_COLS: array[0..6] of AnsiString = (
    'a INT NOT NULL', 'b INT NOT NULL', 'verdict TINYINT NOT NULL DEFAULT 0', 'decided DOUBLE NOT NULL DEFAULT 0',
    'decided_by VARCHAR(32) NULL', 'seq BIGINT NOT NULL DEFAULT 0', 'updated_by INT NOT NULL DEFAULT 0');
  AFS_VERDICT_KEYS = 'PRIMARY KEY (a, b), KEY idx_seq (seq)';
  AFS_GEO_COLS: array[0..4] of AnsiString = (
    'address VARCHAR(46) NOT NULL', 'data BLOB NULL', 'looked_up DOUBLE NOT NULL DEFAULT 0',
    'seq BIGINT NOT NULL DEFAULT 0', 'updated_by INT NOT NULL DEFAULT 0');
  AFS_GEO_KEYS = 'PRIMARY KEY (address), KEY idx_seq (seq)';
  AFS_META_COLS: array[0..1] of AnsiString = ('name VARCHAR(40) NOT NULL', 'value BIGINT NOT NULL DEFAULT 0');
  AFS_META_KEYS = 'PRIMARY KEY (name)';

  AFS_ROW_HEAD = 'INSERT INTO af_db_profiles (id, name, steam, computer, address, last_played, time_played, data, version, seq, ' +
    'updated_by, updated_at) VALUES';
  AFS_ROW_TAIL = 'ON DUPLICATE KEY UPDATE name = VALUES(name), steam = VALUES(steam), computer = VALUES(computer), ' +
    'address = VALUES(address), last_played = VALUES(last_played), time_played = VALUES(time_played), data = VALUES(data), ' +
    'version = VALUES(version), seq = VALUES(seq), updated_by = VALUES(updated_by), updated_at = VALUES(updated_at)';
  { a decision and a place: the newer one stays, whoever writes last }
  AFS_VERDICT_HEAD = 'INSERT INTO af_db_verdicts (a, b, verdict, decided, decided_by, seq, updated_by) VALUES';
  AFS_VERDICT_TAIL = 'ON DUPLICATE KEY UPDATE verdict = IF(VALUES(decided) >= decided, VALUES(verdict), verdict), ' +
    'decided_by = IF(VALUES(decided) >= decided, VALUES(decided_by), decided_by), ' +
    'seq = IF(VALUES(decided) >= decided, VALUES(seq), seq), ' +
    'updated_by = IF(VALUES(decided) >= decided, VALUES(updated_by), updated_by), ' +
    'decided = GREATEST(decided, VALUES(decided))';
  AFS_GEO_HEAD = 'INSERT INTO af_db_geo (address, data, looked_up, seq, updated_by) VALUES';
  AFS_GEO_TAIL = 'ON DUPLICATE KEY UPDATE data = IF(VALUES(looked_up) >= looked_up, VALUES(data), data), ' +
    'seq = IF(VALUES(looked_up) >= looked_up, VALUES(seq), seq), ' +
    'updated_by = IF(VALUES(looked_up) >= looked_up, VALUES(updated_by), updated_by), ' +
    'looked_up = GREATEST(looked_up, VALUES(looked_up))';

  AFS_COLLECT = 64;     { profiles packed per hold of the lock }
  { Profiles pushed by one exchange; the rest stay marked and go with the next ones. The lock on
    'seq' is held from the first profile to the COMMIT, and the other servers wait for it at most 30
    seconds: hundreds of profiles at once (a database that was gone for an hour, a cleanup that
    changed many) may take longer than that over a remote link, and every other server's exchange
    would fail meanwhile. }
  AFS_PUSH = 200;
  AFS_APPLY = 16;       { profiles put into memory per hold of the lock }
  AFS_PAGE = 500;       { rows of the other servers per question }
  SHARED_MAGIC = $48534641;   { "AFSH": the numbers beside the file }
  SHARED_FORMAT = 1;
  { "UNDO": the last part of that file, the decisions taken back. 2.3.0 stops reading before it, so
    the format stays 1 }
  SHARED_UNDO_MAGIC = $4F444E55;

type
  TSharedItem = record
    Local, Global: Integer;
    Snap, Base: AnsiString;
    Steam, Hwid: string;
  end;
  TSharedItems = array of TSharedItem;

  TSharedAnswer = record
    Local, Global: Integer;
    Snap, Data: AnsiString;
    Version: Int64;
  end;
  TSharedAnswers = array of TSharedAnswer;

  TSharedRow = record
    Global: Integer;
    Data: AnsiString;
    Version: Int64;
  end;
  TSharedRows = array of TSharedRow;

  TSharedGeo = array of TGeoEntry;

  TSharedThread = class(TThread)
  protected
    procedure Execute; override;
  end;

var
  SharedCS: TRTLCriticalSection;
  { held through the whole of SharedWriteDisk, so one image of the numbers is collected and written
    before the next one is: two writers (the exchange and the full write) would each read the marks
    of the file, collect and write, and the older image could land last. It is always taken before
    ProfilesCritSec and SharedCS, never while either is held. }
  SharedDiskCS: TRTLCriticalSection;
  SharedThread: TSharedThread = nil;
  SharedWake: PRTLEvent = nil;
  SharedStopping: Boolean = False;
  SharedLeft: Boolean = False;        { SharedStop has given up on the thread }
  SharedMissed: Integer = 0;          { changes without the state before them; ProfilesCritSec }
  { the last collection stopped at AFS_PUSH profiles and more are marked; the exchange thread
    (or the start, before it runs) alone }
  SharedPushMore: Boolean = False;
  { the rest belongs to SharedCS }
  SharedPullSeq: Int64 = 0;
  SharedOnline: Boolean = False;
  SharedEver: Boolean = False;
  SharedFailures: Integer = 0;
  SharedLastError: string = '';
  { set when the newest change of the database is older than what this run has read (a
    restored copy): the exchange stays paused until the next start, which reads it whole }
  SharedSeqBack: string = '';
  { the other reason of a pause: another running server has the number of this one }
  SharedTwin: Boolean = False;
  { this run has a number of its own in af_db_meta (run_<MysqlServerId>); SharedRunSaid: it is there. Both belong to the
    exchange thread, and to the start before it runs }
  SharedRunNo: Int64 = 0;
  SharedRunSaid: Boolean = False;
  SharedRounds: Int64 = 0;
  SharedWritten: Int64 = 0;
  SharedRead: Int64 = 0;
  SharedLastOk: TDateTime = 0;
  SharedPath: string = '';            { the database file; '' = this run works from the file alone }
  SharedIdsReady: Boolean = False;    { the file on disk has the numbers memory has }
  SharedPendingOnDisk: Boolean = False;
  SharedFileSize: Int64 = 0;
  SharedFileTime: Double = 0;
  SharedDiskAt: QWord = 0;
  { one more after every push that went into the database (the exchange thread alone): a
    decision a website asked for before it is in af_db_verdicts (af_web.inc) }
  SharedPushNo: Int64 = 0;

{ af_web.inc: the tables of a website, a new run, and what a website wants done after an
  exchange - each in its own try/except, so nothing of it ever stops the exchange }
procedure WebPrepare(C: TMyConnection); forward;
procedure WebStartRun; forward;
procedure WebRound(C: TMyConnection); forward;
procedure WebLastAnswers(C: TMyConnection); forward;

{ ---------------- the numbers: here and in the database ---------------- }

{ the caller holds ProfilesCritSec }
procedure SharedLink(Local, Global: Integer);
var
  n, k: Integer;
begin
  if (Local < 0) or (Global <= 0) then Exit;
  if Local >= Length(SharedGlobal) then SharedGrow(Local);
  SharedGlobal[Local] := Global;
  if Global >= Length(SharedLocal) then
  begin
    n := Length(SharedLocal);
    SetLength(SharedLocal, Global + 1024);
    for k := n to High(SharedLocal) do SharedLocal[k] := -1;
  end;
  SharedLocal[Global] := Local;
end;

function SharedLocalOf(Global: Integer): Integer;
begin
  if (Global > 0) and (Global < Length(SharedLocal)) then Result := SharedLocal[Global] else Result := -1;
end;

function SharedGlobalOf(Local: Integer): Integer;
begin
  if (Local >= 0) and (Local < Length(SharedGlobal)) then Result := SharedGlobal[Local] else Result := 0;
end;

{ nothing known about the database: a start from nothing; the caller holds ProfilesCritSec }
procedure SharedForget;
begin
  SharedGlobal := nil;
  SharedBase := nil;
  SharedVersion := nil;
  SharedFlight := nil;
  SharedDirtyArr := nil;
  SharedLocal := nil;
  SharedVerdictCount := 0;
  SharedUndone := nil;
  SharedGrow(ProfileCount);
end;

function SharedUnpack(const Data: AnsiString; var P: TProfileData): Boolean;
var
  Idx: Integer;
begin
  FillChar(P.Profile, SizeOf(P.Profile), 0);
  P.OtherNames := nil;
  P.OtherSteams := nil;
  P.OtherHWIDs := nil;
  P.OtherIPs := nil;
  P.Visits := nil;
  FillChar(P.Steam, SizeOf(P.Steam), 0);
  Result := (Data <> '') and UnpackProfile(Data, Idx, P);
end;

{ a profile with nothing in it: what the database has of an account it has never seen }
function SharedEmptyData: AnsiString;
var
  P: TProfileData;
begin
  SharedUnpack('', P);
  Result := SharedPackData(P);
end;

function SharedBin(const S: AnsiString): string;
const
  HexDigits: array[0..15] of Char = '0123456789ABCDEF';
var
  i: Integer;
begin
  SetLength(Result, Length(S) * 2 + 3);
  Result[1] := 'X';
  Result[2] := '''';
  for i := 1 to Length(S) do
  begin
    Result[i * 2 + 1] := HexDigits[Ord(S[i]) shr 4];
    Result[i * 2 + 2] := HexDigits[Ord(S[i]) and 15];
  end;
  Result[Length(Result)] := '''';
end;

function GeoBytes(const G: TGeoEntry): AnsiString;
begin
  SetLength(Result, SizeOf(TGeoEntry));
  Move(G, Result[1], SizeOf(TGeoEntry));
end;

{$I af_shared_merge.inc}
{$I af_shared_disk.inc}

{ ---------------- the database ---------------- }

{ What is read until the COMMIT is the database of one moment: an account and a decision about it
  come together. That takes this mode, and the database may have another one by default. }
procedure SharedOneView(C: TMyConnection);
begin
  C.Exec('SET TRANSACTION ISOLATION LEVEL REPEATABLE READ');
  C.Exec('START TRANSACTION WITH CONSISTENT SNAPSHOT');
end;

function SharedMeta(C: TMyConnection; const Name: string; Lock: Boolean): Int64;
var
  R: TMyResult;
  Q: string;
begin
  Q := 'SELECT value FROM af_db_meta WHERE name = ' + MyStr(Name);
  if Lock then Q := Q + ' FOR UPDATE';
  R := C.Query(Q);
  try
    if R.RowCount > 0 then Result := R.Int(0, 0) else Result := -1;
  finally R.Free; end;
end;

{ The number of a new account stays above every row there is or a server knows of: a number given twice would give a new
  player the account of somebody else. Inside a transaction that has locked seq, as every write does: in another order this
  and a server that sends right now could wait for each other. }
procedure SharedNextAbove(C: TMyConnection; Top: Int64);
begin
  if Top > 0 then
    C.Exec('UPDATE af_db_meta SET value = GREATEST(value, ' + MyInt(Top + 1) + ') WHERE name = ''next_profile''');
end;

procedure SharedPrepare(C: TMyConnection);
var
  R: TMyResult;
  Top: Int64;
begin
  MyPrepareTable(C, 'af_db_profiles', AFS_PROFILE_COLS, AFS_PROFILE_KEYS);
  MyPrepareTable(C, 'af_db_verdicts', AFS_VERDICT_COLS, AFS_VERDICT_KEYS);
  MyPrepareTable(C, 'af_db_geo', AFS_GEO_COLS, AFS_GEO_KEYS);
  MyPrepareTable(C, 'af_db_meta', AFS_META_COLS, AFS_META_KEYS);
  C.Exec('INSERT IGNORE INTO af_db_meta (name, value) VALUES (''seq'', 0), (''next_profile'', 1)');
  Top := 0;
  R := C.Query('SELECT COALESCE(MAX(id), 0) FROM af_db_profiles');
  try
    if R.RowCount > 0 then Top := R.Int(0, 0);
  finally R.Free; end;
  if Top >= SharedMeta(C, 'next_profile', False) then
  begin
    C.Exec('START TRANSACTION');
    try
      SharedMeta(C, 'seq', True);
      SharedNextAbove(C, Top);
      C.Exec('COMMIT');
    except
      try C.Exec('ROLLBACK'); except end;
      raise;
    end;
  end;
  { the layout of the accounts in af_db_profiles.data, for a website (a server before 2.2.0 never
    reads this row) }
  try
    C.Exec('INSERT IGNORE INTO af_db_meta (name, value) VALUES (''format'', ' + IntToStr(AF_DATA_FORMAT) + ')');
  except
  end;
  { the tables of a website, and a server a website retired that starts again counts again }
  WebPrepare(C);
end;

{ one profile row: the columns a website reads, and the whole profile }
function SharedRow(Global: Integer; const P: TProfileData; const Data: AnsiString; Version, Seq: Int64): string;
var
  Steam: string;
begin
  Steam := Copy(P.Profile.ActiveSteam, 1, P.Profile.ActiveSteamLen);
  Result := '(' + MyInt(Global) + ', ' + MyStrMax(DbText(Copy(P.Profile.ActiveName, 1, P.Profile.ActiveNameLen)), 64) + ', ';
  if Steam <> '' then Result := Result + MyStrMax(Steam, 32) else Result := Result + 'NULL';
  Result := Result + ', ' + MyStrMax(DbText(Copy(P.Profile.ActiveHWID, 1, P.Profile.ActiveHWIDLen)), 32) + ', ' +
    MyStrMax(Copy(P.Profile.ActiveIP, 1, P.Profile.ActiveIPLen), 46) + ', ' + MyDate(P.Profile.LastPlayedTime) + ', ' +
    MyInt(P.Profile.TimePlayed) + ', ' + SharedBin(Data) + ', ' + MyInt(Version) + ', ' + MyInt(Seq) + ', ' +
    MyInt(Settings.MysqlServerId) + ', ' + MyDate(Now) + ')';
end;

function SharedVerdictRow(Lo, Hi: Integer; const V: TPairVerdict; const SeqText, Sid: string): string;
begin
  Result := '(' + MyInt(Lo) + ', ' + MyInt(Hi) + ', ' + MyInt(V.Verdict) + ', ' + MyFloat(V.Decided) + ', ' +
    MyStrMax(DbGeo(string(V.By)), 32) + ', ' + SeqText + ', ' + Sid + ')';
end;

function SharedGeoRow(const G: TGeoEntry; const SeqText, Sid: string): string;
begin
  Result := '(' + MyStrMax(string(G.IP), 46) + ', ' + SharedBin(GeoBytes(G)) + ', ' + MyFloat(G.LastUpdated) + ', ' +
    SeqText + ', ' + Sid + ')';
end;

{ ---------------- into memory ---------------- }

{ A place located by another server; the newer one stays. The caller holds GeoCritSec. Many at once
  (Bulk: every address once, as the database has them) are only put in place, and the caller builds
  the index again after the last one: one sorted insertion each would make reading a big database
  take seconds with the lock held. }
procedure SharedTakeGeoLocked(const G: TGeoEntry; Bulk: Boolean);
var
  k: Integer;
  IP: string;
  E: TGeoEntry;
begin
  IP := string(G.IP);
  if IP = '' then Exit;
  E := G;
  SaneDate(E.LastUpdated);
  k := FindGeoIndex(IP);
  if k < 0 then
  begin
    k := GeoCount;
    Inc(GeoCount);
    if GeoCount > Length(GeoCache) then SetLength(GeoCache, GeoCount * 2 + 50);
    if not Bulk then IndexAdd(GeoIndex, IP, k);
  end
  else if GeoCache[k].LastUpdated > E.LastUpdated then Exit;
  GeoCache[k] := E;
end;

{ a decision of an admin of another server, with the numbers of this one; the newer one stays.
  The caller holds ProfilesCritSec. }
procedure SharedTakeVerdict(const V: TPairVerdict);
var
  A, B, q, k: Integer;
  D: Double;
begin
  A := SharedLocalOf(V.A);
  B := SharedLocalOf(V.B);
  if (A < 0) or (B < 0) or (A = B) or (A >= ProfileCount) or (B >= ProfileCount) then Exit;
  D := V.Decided;
  SaneDate(D);
  q := IndexFirst(VerdictIndex, PairKey(A, B));
  if q >= 0 then
  begin
    k := Integer(PtrInt(VerdictIndex.Objects[q]));
    if (k >= 0) and (k < VerdictCount) and (Verdicts[k].Decided > D) then Exit;
  end;
  { a decision taken here that has not gone out yet is newer than what comes in: one taken back
    here has no entry above to say so, and an older one of another server came back with it }
  for k := 0 to SharedVerdictCount - 1 do
    if (SharedVerdictChanges[k].A = Min(A, B)) and (SharedVerdictChanges[k].B = Max(A, B)) and
       (SharedVerdictChanges[k].Decided >= D) then Exit;
  SharedQuiet := True;
  try
    StoreVerdict(A, B, V.Verdict, '');
  finally SharedQuiet := False; end;
  q := IndexFirst(VerdictIndex, PairKey(A, B));
  if q >= 0 then
  begin
    k := Integer(PtrInt(VerdictIndex.Objects[q]));
    if (k >= 0) and (k < VerdictCount) then
    begin
      Verdicts[k].Decided := D;
      Verdicts[k].By := V.By;
    end;
  end;
end;

{ An account of the database this server did not know: a new number here - or, when a player
  new here has the same Steam account (without Steam: the same computer) and has not reached the
  database yet, that player's account. The caller holds ProfilesCritSec. }
procedure SharedAdopt(Global: Integer; const Data: AnsiString; const PR: TProfileData; Version: Int64);
var
  Local, j, k: Integer;
  Steam, Hwid: string;
  PB, Old: TProfileData;
begin
  Local := -1;
  Steam := Copy(PR.Profile.ActiveSteam, 1, PR.Profile.ActiveSteamLen);
  if Steam <> '' then
  begin
    j := IndexFirst(SteamIndex, Steam);
    while (j >= 0) and (j < SteamIndex.Count) do
    begin
      if SteamIndex[j] <> Steam then Break;
      k := Integer(PtrInt(SteamIndex.Objects[j]));
      if (k >= 0) and (k < ProfileCount) and (SharedGlobalOf(k) = 0) and (SharedFlight[k] = 0) then
      begin
        Local := k;
        Break;
      end;
      Inc(j);
    end;
  end
  else
  begin
    { without Steam: the player of the same computer who has no Steam account either }
    Hwid := Copy(PR.Profile.ActiveHWID, 1, PR.Profile.ActiveHWIDLen);
    if Hwid <> '' then
    begin
      j := IndexFirst(HwidIndex, Hwid);
      while (j >= 0) and (j < HwidIndex.Count) do
      begin
        if HwidIndex[j] <> Hwid then Break;
        k := Integer(PtrInt(HwidIndex.Objects[j]));
        if (k >= 0) and (k < ProfileCount) and (SharedGlobalOf(k) = 0) and (SharedFlight[k] = 0) and
           (Length(Profiles[k].OtherSteams) = 0) then
        begin
          Local := k;
          Break;
        end;
        Inc(j);
      end;
    end;
  end;
  if Local >= 0 then
  begin
    SharedLink(Local, Global);
    Old := Profiles[Local];
    if not SharedUnpack(SharedBase[Local], PB) then SharedUnpack(SharedEmptyData, PB);
    SharedMerge3(Profiles[Local], PB, PR);
    SharedBase[Local] := Data;
    SharedVersion[Local] := Version;
    SharedDirtyArr[Local] := 1;
    SharedReindex(Local, Old);
    JournalMark(Local);
    Exit;
  end;
  Local := ProfileCount;
  Inc(ProfileCount);
  if ProfileCount > Length(Profiles) then SetLength(Profiles, ProfileCount + 100);
  SharedUnpack('', Old);
  Profiles[Local] := PR;
  MarkProfileFirstUsed(Profiles[Local]);
  SharedLink(Local, Global);
  SharedBase[Local] := '';
  SharedVersion[Local] := Version;
  SharedReindex(Local, Old);
  JournalMark(Local);
end;

{ what was sent is in the database: memory takes the database's state, with whatever changed here
  meanwhile on top. True when an account got its number. }
function SharedApplyAnswers(const Items: TSharedItems; const Answers: TSharedAnswers): Boolean;
var
  i, k, L: Integer;
  PS, PD, Old: TProfileData;
begin
  Result := False;
  i := 0;
  while i <= High(Answers) do
  begin
    LockProfiles;
    try
      k := 0;
      while (i <= High(Answers)) and (k < AFS_APPLY) do
      begin
        L := Answers[i].Local;
        if (L >= 0) and (L < ProfileCount) and SharedUnpack(Answers[i].Data, PD) then
        begin
          if SharedGlobalOf(L) <> Answers[i].Global then
          begin
            SharedLink(L, Answers[i].Global);
            Result := True;
          end;
          Old := Profiles[L];
          if SharedDirtyArr[L] = 0 then
          begin
            Profiles[L] := PD;
            MarkProfileFirstUsed(Profiles[L]);
            SharedBase[L] := '';
          end
          else
          begin
            if SharedUnpack(Answers[i].Snap, PS) then SharedMerge3(Profiles[L], PS, PD);
            SharedBase[L] := Answers[i].Data;
          end;
          SharedReindex(L, Old);
          SharedVersion[L] := Answers[i].Version;
          JournalMark(L);
        end;
        Inc(i);
        Inc(k);
      end;
    finally UnlockProfiles; end;
  end;
  LockProfiles;
  try
    for i := 0 to High(Items) do
      if (Items[i].Local >= 0) and (Items[i].Local < Length(SharedFlight)) then SharedFlight[Items[i].Local] := 0;
  finally UnlockProfiles; end;
end;

{ an account another server emptied (/af_forget): the places only it had go with it }
procedure SharedPlacesOf(const Old: TProfileData; Index: Integer);
var
  Addresses: TStringList;
begin
  Addresses := TStringList.Create;
  try
    OwnAddresses(Old, Index, Addresses);
    ForgetPlaces(Addresses, False);
  finally Addresses.Free; end;
end;

{ the rows the other servers wrote. True when an account came in that this server did not know. }
function SharedApplyRows(const Rows: TSharedRows): Boolean;
var
  i, k, n: Integer;
  PR, PB, Old: TProfileData;
begin
  Result := False;
  i := 0;
  while i <= High(Rows) do
  begin
    LockProfiles;
    try
      k := 0;
      while (i <= High(Rows)) and (k < AFS_APPLY) do
      begin
        if SharedUnpack(Rows[i].Data, PR) then
        begin
          n := SharedLocalOf(Rows[i].Global);
          if n < 0 then
          begin
            SharedAdopt(Rows[i].Global, Rows[i].Data, PR, Rows[i].Version);
            Result := True;
          end
          else if (n < ProfileCount) and (Rows[i].Version > SharedVersion[n]) then
          begin
            Old := Profiles[n];
            if SharedBase[n] = '' then
            begin
              Profiles[n] := PR;
              MarkProfileFirstUsed(Profiles[n]);
            end
            else
            begin
              { changed here too: those changes stay on top, and go in from the new base }
              if SharedUnpack(SharedBase[n], PB) then SharedMerge3(Profiles[n], PB, PR)
              else Profiles[n] := PR;
              SharedBase[n] := Rows[i].Data;
            end;
            SharedReindex(n, Old);
            SharedVersion[n] := Rows[i].Version;
            JournalMark(n);
            if ProfileIsEmpty(n) then SharedPlacesOf(Old, n);
          end;
        end;
        Inc(i);
        Inc(k);
      end;
    finally UnlockProfiles; end;
  end;
end;

{ ---------------- one exchange ---------------- }

{ what changed here since the last exchange, a few profiles per hold of the lock }
procedure SharedCollect(out Items: TSharedItems; out Verd: TVerdictArray; out Geo: TSharedGeo);
var
  i, n, Held, g: Integer;
  More: Boolean;
  Snap: AnsiString;
  Seen: TStringList;
begin
  Items := nil;
  Verd := nil;
  Geo := nil;
  SharedPushMore := False;
  n := 0;
  i := 0;
  repeat
    LockProfiles;
    try
      Held := 0;
      More := False;
      while i < ProfileCount do
      begin
        if (i < Length(SharedDirtyArr)) and (SharedDirtyArr[i] <> 0) then
        begin
          { enough for one exchange: this one and the rest keep their marks }
          if n >= AFS_PUSH then
          begin
            SharedPushMore := True;
            Break;
          end;
          if Held >= AFS_COLLECT then
          begin
            More := True;
            Break;
          end;
          Inc(Held);
          SharedDirtyArr[i] := 0;
          if (SharedGlobal[i] = 0) and ProfileIsEmpty(i) then
          begin
            { never reached the database and nothing is left of it }
            SharedBase[i] := '';
            Inc(i);
            Continue;
          end;
          Snap := SharedPackData(Profiles[i]);
          if n >= Length(Items) then SetLength(Items, n * 2 + 16);
          Items[n].Local := i;
          Items[n].Global := SharedGlobal[i];
          Items[n].Snap := Snap;
          if SharedBase[i] <> '' then
            Items[n].Base := SharedBase[i]
          else
          begin
            { changed without the state before it: the change cannot be told apart from what the
              database has, and the database's state wins }
            Items[n].Base := Snap;
            Inc(SharedMissed);
          end;
          Items[n].Steam := Copy(Profiles[i].Profile.ActiveSteam, 1, Profiles[i].Profile.ActiveSteamLen);
          Items[n].Hwid := Copy(Profiles[i].Profile.ActiveHWID, 1, Profiles[i].Profile.ActiveHWIDLen);
          SharedFlight[i] := 1;
          Inc(n);
        end;
        Inc(i);
      end;
      if not More then
      begin
        Verd := Copy(SharedVerdictChanges, 0, SharedVerdictCount);
        SharedVerdictCount := 0;
      end;
    finally UnlockProfiles; end;
  until not More;
  SetLength(Items, n);
  { every address once: while the database is gone the same ones come back after every failed
    exchange, and an address located again meanwhile would be there twice }
  Seen := TStringList.Create;
  try
    Seen.Sorted := True;
    Seen.CaseSensitive := True;
    Seen.UseLocale := False;
    EnterCriticalSection(GeoCritSec);
    try
      if (SharedGeoNew <> nil) and (SharedGeoNew.Count > 0) then
      begin
        SetLength(Geo, SharedGeoNew.Count);
        n := 0;
        for i := 0 to SharedGeoNew.Count - 1 do
        begin
          if Seen.IndexOf(SharedGeoNew[i]) >= 0 then Continue;
          Seen.Add(SharedGeoNew[i]);
          g := FindGeoIndex(SharedGeoNew[i]);
          if g >= 0 then
          begin
            Geo[n] := GeoCache[g];
            Inc(n);
          end;
        end;
        SetLength(Geo, n);
        SharedGeoNew.Clear;
      end;
    finally LeaveCriticalSection(GeoCritSec); end;
  finally Seen.Free; end;
end;

{ the exchange failed: everything waits for the next one }
procedure SharedRequeue(const Items: TSharedItems; const Verd: TVerdictArray; const Geo: TSharedGeo);
var
  k, L: Integer;
begin
  LockProfiles;
  try
    for k := 0 to High(Items) do
    begin
      L := Items[k].Local;
      if (L >= 0) and (L < Length(SharedFlight)) then
      begin
        SharedFlight[L] := 0;
        SharedDirtyArr[L] := 1;
      end;
    end;
    for k := 0 to High(Verd) do
    begin
      if SharedVerdictCount >= Length(SharedVerdictChanges) then
        SetLength(SharedVerdictChanges, SharedVerdictCount * 2 + 16);
      SharedVerdictChanges[SharedVerdictCount] := Verd[k];
      Inc(SharedVerdictCount);
    end;
  finally UnlockProfiles; end;
  EnterCriticalSection(GeoCritSec);
  try
    if SharedGeoNew <> nil then
      for k := 0 to High(Geo) do SharedGeoNew.Add(string(Geo[k].IP));
  finally LeaveCriticalSection(GeoCritSec); end;
end;

procedure SharedFailed(const Why: string);
var
  Tell: Boolean;
  Last: QWord;
begin
  EnterCriticalSection(SharedCS);
  try
    { a paused exchange (SharedSeqBack) has told the admins once already }
    Tell := (SharedOnline or (SharedFailures = 0)) and (SharedSeqBack = '');
    SharedOnline := False;
    Inc(SharedFailures);
    SharedLastError := Why;
    Last := SharedDiskAt;
  finally LeaveCriticalSection(SharedCS); end;
  if Tell then
  begin
    LogEvent('shared database: ' + Why + ' - the changes wait here and go in once it answers');
    Notice(CONSOLE_SLOT, Settings.ColWarn, 'Shared database: ' + Why + ' - the changes wait here and go in once it answers.');
  end;
  { what waits is kept beside the file every half a minute, so a server that is killed meanwhile
    still sends it after its next start }
  if GetTickCount64 - Last > 30000 then SharedWriteDisk;
end;

procedure SharedSucceeded(Written, Read: Integer);
var
  Back: Boolean;
begin
  EnterCriticalSection(SharedCS);
  try
    Back := not SharedOnline and (SharedFailures > 0);
    SharedOnline := True;
    SharedEver := True;
    SharedFailures := 0;
    SharedLastError := '';
    SharedLastOk := Now;
    Inc(SharedRounds);
    Inc(SharedWritten, Written);
    Inc(SharedRead, Read);
  finally LeaveCriticalSection(SharedCS); end;
  if Back then
  begin
    LogEvent('shared database: it answers again, the changes that waited are in');
    Notice(CONSOLE_SLOT, Settings.ColGood, 'Shared database: it answers again, the changes that waited are in.');
  end;
end;

{ The database has a newest change (DbSeq) older than what this run read already (Cursor): a copy of
  it was put back. What the other servers write now gets numbers this run counts as read, so the
  exchange pauses - nothing goes in or comes back, the changes of this server wait (beside the file
  as well) - until every server is started again: a start sends what waits and then reads the
  database whole. The admins in the game hear it through Admin_Warning. Raises, so the exchange
  stops where it is. }
procedure SharedPause(Text: string; Twin: Boolean);
var
  First: Boolean;
begin
  EnterCriticalSection(SharedCS);
  try
    First := SharedSeqBack = '';
    if First then
    begin
      SharedSeqBack := Text;
      SharedTwin := Twin;
    end
    else
      Text := SharedSeqBack;
  finally LeaveCriticalSection(SharedCS); end;
  if First then
  begin
    LogEvent('shared database: ' + Text);
    Notice(CONSOLE_SLOT, Settings.ColWarn, 'Shared database: ' + Text + '.');
  end;
  raise Exception.Create(Text);
end;

procedure SharedSeqWentBack(DbSeq, Cursor: Int64);
begin
  SharedPause(Format('the database went back (its newest change is number %d, this server has read up to %d - ' +
    'a restored copy?): the exchange is paused and the changes wait here; start every server again, ' +
    'which reads the database whole', [DbSeq, Cursor]), False);
end;

{ Two running servers with one MysqlServerId never see what the other one writes (a server passes over its own rows), and a
  website takes them for one. Every run writes a number of its own; a server that finds another one there stops exchanging. }
function SharedRunName: string;
begin
  Result := 'run_' + IntToStr(Settings.MysqlServerId);
end;

procedure SharedRunSay(C: TMyConnection);
begin
  C.Exec('INSERT INTO af_db_meta (name, value) VALUES (' + MyStr(SharedRunName) + ', ' + MyInt(SharedRunNo) +
    ') ON DUPLICATE KEY UPDATE value = VALUES(value)');
  SharedRunSaid := True;
end;

procedure SharedRunCheck(InDb: Int64);
begin
  if InDb < 0 then SharedRunSaid := False      { the row is gone: written again by the next exchange }
  else if SharedRunSaid and (InDb <> SharedRunNo) then
    SharedPause(Format('another running server uses MysqlServerId = %d too: the exchange is paused and the changes wait ' +
      'here; give every server its own number and start both again', [Settings.MysqlServerId]), True);
end;

{ One exchange: what changed here goes in, and - with Pull - what the other servers wrote since
  the last one comes back. False (with Why) when the database could not be reached; what was to
  go in waits for the next exchange then. }
function SharedRound(Pull: Boolean; out Why: string): Boolean;
var
  C: TMyConnection;
  Items: TSharedItems;
  Verd, SendV, Later, PulledV: TVerdictArray;
  Geo, PulledG: TSharedGeo;
  Answers: TSharedAnswers;
  Rows: TSharedRows;
  R: TMyResult;
  B: TMyBatch;
  PC, PB, PR: TProfileData;
  i, k, n, Target, Lo, Hi, LaterN, LastId, ReadCount: Integer;
  Seq, Version, Top, Since, LastSeq, Cursor, Run: Int64;
  Data: AnsiString;
  SeqText, Sid, Where: string;
  GeoGone: array of string;
  Pushed, Linked, Complete, First: Boolean;
begin
  Result := False;
  Why := '';
  EnterCriticalSection(SharedCS);
  try
    Why := SharedSeqBack;
    Cursor := SharedPullSeq;
  finally LeaveCriticalSection(SharedCS); end;
  { paused - what waits stays in the queue (and beside the file) }
  if Why <> '' then
  begin
    SharedFailed(Why);
    Exit;
  end;
  SharedCollect(Items, Verd, Geo);
  EnterCriticalSection(GeoCritSec);
  try
    SetLength(GeoGone, SharedGeoGone.Count);
    for i := 0 to High(GeoGone) do GeoGone[i] := SharedGeoGone[i];
  finally LeaveCriticalSection(GeoCritSec); end;
  Pushed := (Length(Items) > 0) or (Length(Verd) > 0) or (Length(Geo) > 0) or (Length(GeoGone) > 0);
  if not Pushed and not Pull then Exit(True);
  C := nil;
  Answers := nil;
  Later := nil;
  LaterN := 0;
  Linked := False;
  ReadCount := 0;
  Sid := MyInt(Settings.MysqlServerId);
  try
    C := NewMysqlConnection;
    C.IOTimeoutMs := 30000;
    ConnectMysql(C);
    if not SharedRunSaid then SharedRunSay(C);
    if Pushed then
    begin
      C.Exec('START TRANSACTION');
      try
        { the writers take turns here, and the number of this change is the next one }
        Seq := SharedMeta(C, 'seq', True) + 1;
        { not at the start, whose number of what was read comes from beside the file and which reads
          the database whole right after }
        if (Pull or SharedStopping) and (Seq - 1 < Cursor) then SharedSeqWentBack(Seq - 1, Cursor);
        SharedRunCheck(SharedMeta(C, SharedRunName, False));
        { an account that has a number keeps it, also when its row is gone (a restored copy): no new one gets it }
        Top := 0;
        for i := 0 to High(Items) do Top := Max(Top, Int64(Items[i].Global));
        SharedNextAbove(C, Top);
        SeqText := MyInt(Seq);
        SetLength(Answers, Length(Items));
        n := 0;
        for i := 0 to High(Items) do
        begin
          if not SharedUnpack(Items[i].Snap, PC) then Continue;
          Target := Items[i].Global;
          if (Target <= 0) and (Items[i].Steam <> '') then
          begin
            { new here: the database may know the Steam account already }
            R := C.Query('SELECT id FROM af_db_profiles WHERE steam = ' + MyStrMax(Items[i].Steam, 32) +
              ' ORDER BY id LIMIT 1 FOR UPDATE');
            try
              if R.RowCount > 0 then Target := R.Int(0, 0);
            finally R.Free; end;
          end;
          if (Target <= 0) and (Items[i].Hwid <> '') then
          begin
            { or the account of the same computer that has no Steam account, as a join finds it }
            R := C.Query('SELECT id FROM af_db_profiles WHERE steam IS NULL AND computer = ' +
              MyStrMax(DbText(Items[i].Hwid), 32) + ' ORDER BY id LIMIT 1 FOR UPDATE');
            try
              if R.RowCount > 0 then Target := R.Int(0, 0);
            finally R.Free; end;
          end;
          Version := 0;
          Data := '';
          if Target > 0 then
          begin
            R := C.Query('SELECT version, data FROM af_db_profiles WHERE id = ' + MyInt(Target) + ' FOR UPDATE');
            try
              if R.RowCount > 0 then
              begin
                Version := R.Int(0, 0);
                Data := R.Str(0, 1);
              end;
            finally R.Free; end;
          end
          else
          begin
            Target := SharedMeta(C, 'next_profile', True);
            if Target < 1 then Target := 1;
            C.Exec('UPDATE af_db_meta SET value = ' + MyInt(Target + 1) + ' WHERE name = ''next_profile''');
          end;
          if SharedUnpack(Data, PR) then
          begin
            if not SharedUnpack(Items[i].Base, PB) then SharedUnpack(SharedEmptyData, PB);
            SharedMerge3(PC, PB, PR);
          end;
          Data := SharedPackData(PC);
          C.Exec(AFS_ROW_HEAD + ' ' + SharedRow(Target, PC, Data, Version + 1, Seq) + ' ' + AFS_ROW_TAIL);
          Answers[n].Local := Items[i].Local;
          Answers[n].Global := Target;
          Answers[n].Snap := Items[i].Snap;
          Answers[n].Data := Data;
          Answers[n].Version := Version + 1;
          Inc(n);
        end;
        SetLength(Answers, n);
        { the decisions of the admins, with the numbers of the database. One about an account that
          has not reached the database yet waits for it. Verd keeps the numbers of this server: it
          goes back into the queue when the exchange fails after this. }
        SendV := Copy(Verd);
        LockProfiles;
        try
          for i := 0 to High(Verd) do
          begin
            Lo := SharedGlobalOf(Verd[i].A);
            Hi := SharedGlobalOf(Verd[i].B);
            for k := 0 to High(Answers) do
            begin
              if Answers[k].Local = Verd[i].A then Lo := Answers[k].Global;
              if Answers[k].Local = Verd[i].B then Hi := Answers[k].Global;
            end;
            if (Lo <= 0) or (Hi <= 0) then
            begin
              if ((Lo > 0) or not ProfileIsEmpty(Verd[i].A)) and ((Hi > 0) or not ProfileIsEmpty(Verd[i].B)) then
              begin
                if LaterN >= Length(Later) then SetLength(Later, LaterN * 2 + 8);
                Later[LaterN] := Verd[i];
                Inc(LaterN);
              end;
              SendV[i].A := 0;
              SendV[i].B := 0;
            end
            else
            begin
              SendV[i].A := Lo;
              SendV[i].B := Hi;
            end;
          end;
        finally UnlockProfiles; end;
        B := TMyBatch.Create(C, AFS_VERDICT_HEAD, AFS_VERDICT_TAIL);
        try
          for i := 0 to High(SendV) do
          begin
            Lo := Min(SendV[i].A, SendV[i].B);
            Hi := Max(SendV[i].A, SendV[i].B);
            if (Lo <= 0) or (Lo = Hi) then Continue;
            B.Add(SharedVerdictRow(Lo, Hi, SendV[i], SeqText, Sid));
          end;
          B.Flush;
        finally B.Free; end;
        { the places of addresses nobody has any more, and those this server located }
        for i := 0 to High(GeoGone) do C.Exec('DELETE FROM af_db_geo WHERE address = ' + MyStrMax(GeoGone[i], 46));
        B := TMyBatch.Create(C, AFS_GEO_HEAD, AFS_GEO_TAIL);
        try
          for i := 0 to High(Geo) do
            if string(Geo[i].IP) <> '' then B.Add(SharedGeoRow(Geo[i], SeqText, Sid));
          B.Flush;
        finally B.Free; end;
        C.Exec('UPDATE af_db_meta SET value = ' + SeqText + ' WHERE name = ''seq''');
        C.Exec('COMMIT');
      except
        try C.Exec('ROLLBACK'); except end;
        raise;
      end;
    end;
  except
    on Ex: Exception do
    begin
      Why := Ex.Message;
      DropMysqlConnection(C);
      SharedRequeue(Items, Verd, Geo);
      SharedFailed(Why);
      Exit;
    end;
  end;

  { in the database now: memory takes its state }
  if Pushed then Inc(SharedPushNo);
  EnterCriticalSection(GeoCritSec);
  try
    for i := 0 to High(GeoGone) do SharedGeoGone.Delete(0);
  finally LeaveCriticalSection(GeoCritSec); end;
  if SharedApplyAnswers(Items, Answers) then Linked := True;
  if LaterN > 0 then
  begin
    SetLength(Later, LaterN);
    SharedRequeue(nil, Later, nil);
  end;

  { what the other servers wrote since the last exchange }
  Complete := True;
  Top := 0;
  if Pull then
  begin
    PulledV := nil;
    PulledG := nil;
    try
      EnterCriticalSection(SharedCS);
      try
        Since := SharedPullSeq;
      finally LeaveCriticalSection(SharedCS); end;
      SharedOneView(C);
      Top := -1;
      Run := -1;
      R := C.Query('SELECT name, value FROM af_db_meta WHERE name IN (''seq'', ' + MyStr(SharedRunName) + ')');
      try
        for k := 0 to R.RowCount - 1 do
          if R.Str(k, 0) = 'seq' then Top := R.Int(k, 1) else Run := R.Int(k, 1);
      finally R.Free; end;
      if Top < Since then SharedSeqWentBack(Top, Since);
      SharedRunCheck(Run);
      if Top > Since then
      begin
        LastSeq := Since;
        LastId := 0;
        First := True;
        repeat
          if First then Where := 'seq > ' + MyInt(Since)
          else Where := '(seq > ' + MyInt(LastSeq) + ' OR (seq = ' + MyInt(LastSeq) + ' AND id > ' + MyInt(LastId) + '))';
          First := False;
          R := C.Query('SELECT id, version, seq, data FROM af_db_profiles WHERE ' + Where + ' AND seq <= ' + MyInt(Top) +
            ' AND updated_by <> ' + Sid + ' ORDER BY seq, id LIMIT ' + IntToStr(AFS_PAGE));
          try
            n := R.RowCount;
            SetLength(Rows, n);
            for k := 0 to n - 1 do
            begin
              Rows[k].Global := R.Int(k, 0);
              Rows[k].Version := R.Int(k, 1);
              LastSeq := R.Int(k, 2);
              LastId := Rows[k].Global;
              Rows[k].Data := R.Str(k, 3);
            end;
          finally R.Free; end;
          if SharedApplyRows(Rows) then Linked := True;
          Inc(ReadCount, n);
          Rows := nil;
          if (n = AFS_PAGE) and SharedStopping then Complete := False;
        until (n < AFS_PAGE) or not Complete;
        R := C.Query('SELECT a, b, verdict, decided, decided_by FROM af_db_verdicts WHERE seq > ' + MyInt(Since) +
          ' AND seq <= ' + MyInt(Top) + ' AND updated_by <> ' + Sid);
        try
          SetLength(PulledV, R.RowCount);
          for k := 0 to R.RowCount - 1 do
          begin
            FillChar(PulledV[k], SizeOf(TPairVerdict), 0);
            PulledV[k].A := R.Int(k, 0);
            PulledV[k].B := R.Int(k, 1);
            PulledV[k].Verdict := R.Int(k, 2);
            PulledV[k].Decided := R.Float(k, 3);
            SetGeoString(PulledV[k].By, R.Str(k, 4));
          end;
        finally R.Free; end;
        R := C.Query('SELECT data FROM af_db_geo WHERE seq > ' + MyInt(Since) + ' AND seq <= ' + MyInt(Top) +
          ' AND updated_by <> ' + Sid);
        try
          n := 0;
          SetLength(PulledG, R.RowCount);
          for k := 0 to R.RowCount - 1 do
          begin
            Data := R.Str(k, 0);
            if Length(Data) <> SizeOf(TGeoEntry) then Continue;
            Move(Data[1], PulledG[n], SizeOf(TGeoEntry));
            Inc(n);
          end;
          SetLength(PulledG, n);
        finally R.Free; end;
      end;
      C.Exec('COMMIT');
    except
      on Ex: Exception do
      begin
        { what went in is in; what comes back is asked for again next time }
        Why := Ex.Message;
        DropMysqlConnection(C);
        SharedFailed(Why);
        Exit;
      end;
    end;
    if Length(PulledV) > 0 then
    begin
      LockProfiles;
      try
        for k := 0 to High(PulledV) do SharedTakeVerdict(PulledV[k]);
      finally UnlockProfiles; end;
    end;
    if Length(PulledG) > 0 then
    begin
      EnterCriticalSection(GeoCritSec);
      try
        for k := 0 to High(PulledG) do SharedTakeGeoLocked(PulledG[k], Length(PulledG) > 64);
        if Length(PulledG) > 64 then RebuildGeoIndex;
      finally LeaveCriticalSection(GeoCritSec); end;
    end;
    { what a website wants, after the exchange and never in its way (af_web.inc) }
    if Complete and not SharedStopping then WebRound(C);
  end;
  { the exchanges of the stop have no round of the website: what this one sent of a website's
    requests is answered now (af_web.inc) }
  if Pushed and (SharedStopping or not Pull) then WebLastAnswers(C);
  DropMysqlConnection(C);

  EnterCriticalSection(SharedCS);
  try
    if Complete and (Top > SharedPullSeq) then SharedPullSeq := Top;
    Linked := Linked or SharedPendingOnDisk;
  finally LeaveCriticalSection(SharedCS); end;
  SharedSucceeded(Length(Answers), ReadCount);
  { a new number, or what waited beside the file is in: the neighbour of the file is told }
  if Linked then SharedWriteDisk;
  Result := True;
end;

procedure TSharedThread.Execute;
var
  Why: string;
  Wait, Fails, Rounds: Integer;
begin
  GuardWorkerThread;
  Fails := 0;
  while not SharedStopping do
  begin
    Wait := Max(1, Settings.SyncSeconds) * 1000;
    if Fails > 0 then Wait := Min(60000, Wait shl Min(Fails, 5));
    RTLEventWaitFor(SharedWake, Wait);
    if SharedStopping then Break;
    try
      if SharedRound(True, Why) then Fails := 0 else Inc(Fails);
    except
      Inc(Fails);
    end;
  end;
  { the last exchange: what changed here goes in, AFS_PUSH profiles at a time (what is left
    when the stop cuts it waits beside the file) }
  try
    Rounds := 0;
    while SharedRound(False, Why) and SharedPushMore and (Rounds < 1000) do Inc(Rounds);
  except
  end;
end;

{$I af_shared_start.inc}
