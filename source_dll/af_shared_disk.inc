{ ---------------------------------------------------------------------------------------
  AntiFake Extended - Engine = mysql: the sidecar, <file>.shared (part of af_shared.inc).
  --------------------------------------------------------------------------------------- }

function SharedDiskName: string;
begin
  Result := ChangeFileExt(SharedPath, '.shared');
end;

{ Which account here is which account of the database, and what changed here that the database
  has not got yet, with the state before it, and the decisions taken back (a decision that stands
  is in the file itself, one taken back is nowhere else). It belongs to the file on disk - its size
  and time are in it - and is only written while memory has the numbers of that file. The caller
  holds SharedDiskCS (SharedWriteDisk below). }
procedure SharedWriteDiskNow;
var
  Ids, PendIdx: array of LongInt;
  PendBase: array of AnsiString;
  Undone: TVerdictArray;
  n, m, k, u, Len: LongInt;
  FS: TFileStream;
  W: LongWord;
  Seq, Size: Int64;
  T: Double;
  Name: string;
begin
  EnterCriticalSection(SharedCS);
  try
    if (SharedPath = '') or not SharedIdsReady then Exit;
    Seq := SharedPullSeq;
    Size := SharedFileSize;
    T := SharedFileTime;
    Name := SharedDiskName;
  finally LeaveCriticalSection(SharedCS); end;
  PendIdx := nil;
  PendBase := nil;
  Undone := nil;
  m := 0;
  u := 0;
  LockProfiles;
  try
    n := ProfileCount;
    SetLength(Ids, n);
    for k := 0 to n - 1 do
    begin
      Ids[k] := SharedGlobalOf(k);
      if (k < Length(SharedBase)) and (SharedBase[k] <> '') and (SharedFlight[k] = 0) then
      begin
        if m >= Length(PendIdx) then
        begin
          SetLength(PendIdx, m * 2 + 16);
          SetLength(PendBase, m * 2 + 16);
        end;
        PendIdx[m] := k;
        PendBase[m] := SharedBase[k];
        Inc(m);
      end;
    end;
    SetLength(Undone, SharedVerdictCount);
    for k := 0 to SharedVerdictCount - 1 do
      if SharedVerdictChanges[k].Verdict = VERDICT_NONE then
      begin
        Undone[u] := SharedVerdictChanges[k];
        Inc(u);
      end;
  finally UnlockProfiles; end;
  EnterCriticalSection(SharedCS);
  try
    try
      FS := TFileStream.Create(Name + '.tmp', fmCreate);
      try
        W := SHARED_MAGIC;
        FS.WriteBuffer(W, SizeOf(W));
        W := SHARED_FORMAT;
        FS.WriteBuffer(W, SizeOf(W));
        FS.WriteBuffer(Size, SizeOf(Size));
        FS.WriteBuffer(T, SizeOf(T));
        FS.WriteBuffer(Seq, SizeOf(Seq));
        FS.WriteBuffer(n, SizeOf(n));
        if n > 0 then FS.WriteBuffer(Ids[0], n * SizeOf(LongInt));
        FS.WriteBuffer(m, SizeOf(m));
        for k := 0 to m - 1 do
        begin
          FS.WriteBuffer(PendIdx[k], SizeOf(LongInt));
          Len := Length(PendBase[k]);
          FS.WriteBuffer(Len, SizeOf(Len));
          if Len > 0 then FS.WriteBuffer(PendBase[k][1], Len);
        end;
        W := SHARED_UNDO_MAGIC;
        FS.WriteBuffer(W, SizeOf(W));
        FS.WriteBuffer(u, SizeOf(u));
        if u > 0 then FS.WriteBuffer(Undone[0], u * SizeOf(TPairVerdict));
        { on the disk before the rename: a power cut right after it would otherwise leave the new
          name on blocks that were never written, and the next start would refuse the file and take
          the database as it is, without what waited here (not on the disk: the old file stays) }
        if not SyncFileHandle(FS.Handle) then
          raise EInOutError.Create('cannot put ' + Name + '.tmp on the disk');
      finally FS.Free; end;
      { in one step: deleting the old one first would leave a moment without any, and a server
        killed then takes the database as it is at its next start, without what waited here }
      if ReplaceFileAtomic(Name + '.tmp', Name) then
      begin
        SharedPendingOnDisk := (m > 0) or (u > 0);
        SharedDiskAt := GetTickCount64;
      end;
    except
    end;
  finally LeaveCriticalSection(SharedCS); end;
end;

procedure SharedWriteDisk;
begin
  EnterCriticalSection(SharedDiskCS);
  try
    SharedWriteDiskNow;
  finally LeaveCriticalSection(SharedDiskCS); end;
end;

{ the caller holds ProfilesCritSec; False when there is none, or it belongs to another file }
function SharedReadDisk(out Seq: Int64): Boolean;

  function ReadIt: Boolean;
  var
    FS: TFileStream;
    W: LongWord;
    Size, CurSize: Int64;
    T, CurT, CurLocal: Double;
    n, m, k, G, Idx, Len: LongInt;
    B: AnsiString;
    V: TVerdictArray;
  begin
    Result := False;
    if not FileExists(SharedDiskName) then Exit;
    if not SnapshotStamp(SharedPath, CurSize, CurT, CurLocal) then Exit;
    FS := TFileStream.Create(SharedDiskName, fmOpenRead or fmShareDenyWrite);
    try
      if (FS.Read(W, SizeOf(W)) <> SizeOf(W)) or (W <> SHARED_MAGIC) then Exit;
      if (FS.Read(W, SizeOf(W)) <> SizeOf(W)) or (W <> SHARED_FORMAT) then Exit;
      if FS.Read(Size, SizeOf(Size)) <> SizeOf(Size) then Exit;
      if FS.Read(T, SizeOf(T)) <> SizeOf(T) then Exit;
      { written for another copy of the database file: it says nothing about this one }
      if (Size <> CurSize) or (Abs(T - CurT) > 3.0 / 86400.0) then Exit;
      if FS.Read(Seq, SizeOf(Seq)) <> SizeOf(Seq) then Exit;
      if (FS.Read(n, SizeOf(n)) <> SizeOf(n)) or (n < 0) or (n > MAX_PROFILES_HARD) then Exit;
      for k := 0 to n - 1 do
      begin
        if FS.Read(G, SizeOf(G)) <> SizeOf(G) then Exit;
        if (k < ProfileCount) and (G > 0) then SharedLink(k, G);
      end;
      if (FS.Read(m, SizeOf(m)) <> SizeOf(m)) or (m < 0) or (m > MAX_PROFILES_HARD) then Exit;
      for k := 0 to m - 1 do
      begin
        if (FS.Read(Idx, SizeOf(Idx)) <> SizeOf(Idx)) or (FS.Read(Len, SizeOf(Len)) <> SizeOf(Len)) then Exit;
        if (Len < 0) or (Len > 16 * 1024 * 1024) then Exit;
        SetLength(B, Len);
        if (Len > 0) and (FS.Read(B[1], Len) <> Len) then Exit;
        if (Idx >= 0) and (Idx < ProfileCount) then
        begin
          if Idx >= Length(SharedGlobal) then SharedGrow(Idx);
          SharedBase[Idx] := B;
          SharedDirtyArr[Idx] := 1;
        end;
      end;
      Result := True;
      { a file of 2.3.0 ends here }
      if (FS.Read(W, SizeOf(W)) <> SizeOf(W)) or (W <> SHARED_UNDO_MAGIC) then Exit;
      if (FS.Read(n, SizeOf(n)) <> SizeOf(n)) or (n <= 0) or (n > MAX_VERDICTS * 2) then Exit;
      SetLength(V, n);
      if FS.Read(V[0], n * SizeOf(TPairVerdict)) <> n * SizeOf(TPairVerdict) then Exit;
      SharedUndone := V;
    finally FS.Free; end;
  end;

begin
  Seq := 0;
  try
    Result := ReadIt;
  except
    Result := False;
  end;
  if not Result then
  begin
    Seq := 0;
    SharedForget;
  end;
end;

{ a full write ended: the numbers beside the file belong to the new one }
procedure SharedAfterSave(const FilePath: string);
var
  Size: Int64;
  T, TL: Double;
  Mine: Boolean;
begin
  EnterCriticalSection(SharedCS);
  try
    Mine := (SharedPath <> '') and (ExpandFileName(FilePath) = ExpandFileName(SharedPath));
  finally LeaveCriticalSection(SharedCS); end;
  if not Mine then Exit;
  if not SnapshotStamp(FilePath, Size, T, TL) then Exit;
  EnterCriticalSection(SharedCS);
  try
    SharedFileSize := Size;
    SharedFileTime := T;
    SharedIdsReady := True;
  finally LeaveCriticalSection(SharedCS); end;
  SharedWriteDisk;
end;
