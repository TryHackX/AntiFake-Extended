{ ---------------------------------------------------------------------------------------
  AntiFake Extended - /af_forget: one account out of everything this server can reach.

  For a player who asks for their data to be removed. The first call shows the account and gives
  a code made from what it holds; the call with that code removes it. The copies come first:
  whatever stops the removal half way, the account is still there to be removed again. Then it is
  emptied in memory as the cleanup empties one (with Engine = mysql the exchange takes that to the
  shared database and to every other server), and two full writes follow: the first leaves it out
  of the file and starts the journal afresh, the second puts that file in the place of the .bak.
  --------------------------------------------------------------------------------------- }

const
  { a copy that is written again without an account; none of the list (ListBackupFiles) }
  FORGET_TMP = 'antifake-forget.tmp';
  { Engine = mysql: who played this short ago may be on another server right now }
  FORGET_QUIET_MINUTES = 10;

type
  { who is looked for in a copy: there the account may have another number, and its number may
    have been somebody else's }
  TForgetWho = record
    Index: Integer;
    Registered: Double;
    Steams, Hwids: TBinaryOtherDataArray;
  end;

  TForgetThread = class(TThread)
  private
    FSlot, FSession, FIndex: Integer;
    FCode, FBy: string;
    FWho: TForgetWho;
    FPlaces: TStringList;        { the addresses only this account had }
    FDone, FLeft: TStringList;   { the copies gone through, and the ones that could not be }
    FCopies: Integer;            { the copies written again without the account }
    procedure Tell(Color: Integer; const Text: string);
    procedure OutOfCopy(const Path, Tmp: string);
    procedure OutOfCopies;
    function OutOfMemory: Boolean;
    procedure Report(Written: Boolean);
  protected
    procedure Execute; override;
  public
    constructor Create(ASlot, AIndex: Integer; const ACode, ABy: string);
    destructor Destroy; override;
  end;

{ the account of a copy - its number there, its head and its four lists one after the other - is
  the one that is removed: a Steam account in common; the same moment of registering, with a
  computer in common or under the same number; or a computer in common and no Steam account on
  either side, which a join takes for one account (AccountOfComputer) }
function IsForgotten(const Who: TForgetWho; Number: Integer; const Head: TBinaryProfile;
  const List: TBinaryOtherDataArray): Boolean;

  function Common(First, Count: Integer; const Mine: TBinaryOtherDataArray): Boolean;
  var
    k: Integer;
    Key: string;
  begin
    for k := First to First + Count - 1 do
    begin
      Key := GetOtherDataString(List[k]);
      if (Key <> '') and (FindOther(Mine, Key) >= 0) then Exit(True);
    end;
    Result := False;
  end;

var
  Computer, NoSteam: Boolean;
begin
  Result := False;
  if Length(List) = 0 then Exit;
  if Common(Head.OtherNamesCount, Head.OtherSteamsCount, Who.Steams) then Exit(True);
  Computer := Common(Head.OtherNamesCount + Head.OtherSteamsCount, Head.OtherHWIDsCount, Who.Hwids);
  NoSteam := (Head.OtherSteamsCount = 0) or (Length(Who.Steams) = 0);
  if Abs(Head.RegisterTime - Who.Registered) < 2 / 86400 then
    Result := (Computer and (Who.Registered > 0)) or ((Number = Who.Index) and NoSteam);
  if Computer and (Head.OtherSteamsCount = 0) and (Length(Who.Steams) = 0) then Result := True;
end;

{ why account Index cannot be removed right now, '' when it can. The caller holds
  ProfilesCritSec. }
function ForgetBlocked(Index: Integer): string;
var
  s: Integer;
  Row: TOnlineRow;
begin
  Result := '';
  if LoadError then Exit('A copy of the database was put back: restart the server first.');
  if SharedEngine and not SharedOn then
    Exit('This run works without the shared database, which would bring the account back.');
  if (Index < 0) or (Index >= ProfileCount) or ProfileIsEmpty(Index) then
    Exit(Format('There is no account #%d.', [Index]));
  for s := 1 to MAX_SLOTS do
  begin
    Row := OnlineRow(s);
    if Row.Here and (Row.Profile = Index) then
      Exit(Format('Account #%d is playing here: ask again once the player has left.', [Index]));
  end;
  if SharedEngine and (Abs(Now - Profiles[Index].Profile.LastPlayedTime) < FORGET_QUIET_MINUTES / 1440) then
    Result := Format('Account #%d played in the last %d minutes, maybe on another server: ask again later.',
      [Index, FORGET_QUIET_MINUTES]);
end;

{ what the account holds right now, in four letters; the caller holds ProfilesCritSec }
function ForgetCode(Index: Integer): string;
var
  Data: AnsiString;
begin
  Data := SharedPackData(Profiles[Index]);
  Result := IntToHex(crc32(crc32(0, nil, 0), @Data[1], Length(Data)) and $FFFF, 4);
end;

{ what the log keeps of a typed /af_forget: the number and nothing else, for a name may be typed
  there by mistake }
function ForgetLogText(const Params: string): string;
var
  N: Integer;
begin
  N := AccountNumberOf(Copy(Params, 1, Pos(' ', Params + ' ') - 1));
  if N < 0 then Result := '' else Result := '#' + IntToStr(N);
end;

constructor TForgetThread.Create(ASlot, AIndex: Integer; const ACode, ABy: string);
begin
  inherited Create(True);
  FSlot := ASlot;
  FSession := SessionOf(ASlot);
  FIndex := AIndex;
  FCode := ACode;
  FBy := ABy;
  FPlaces := TStringList.Create;
  FPlaces.Sorted := True;
  FPlaces.Duplicates := dupIgnore;
  FDone := TStringList.Create;
  FLeft := TStringList.Create;
end;

destructor TForgetThread.Destroy;
begin
  FPlaces.Free;
  FDone.Free;
  FLeft.Free;
  inherited Destroy;
end;

procedure TForgetThread.Tell(Color: Integer; const Text: string);
begin
  NoticeFor(FSlot, FSession, Color, Text);
end;

{ One copy written again without the account; one that does not hold it stays as it is. Raises
  when it cannot be done, and the copy stays as it is then too. }
procedure TForgetThread.OutOfCopy(const Path, Tmp: string);
var
  Src, Dst: TFileStream;
  R: TReadBufStream;
  W: TWriteBufStream;
  Magic, Version: Cardinal;
  i, k, n, Count, Rows, GeoLeft, PairsLeft: Integer;
  GeoAt, PairsAt: Int64;
  Age: Int64;
  Gone: array of Boolean;
  Held: Boolean;
  Head: TBinaryProfile;
  List: TBinaryOtherDataArray;
  Visits: TVisitArray;
  Geo: TGeoEntry;
  Steam: TSteamInfo;
  Pair: TPairVerdict;
  IP: string;

  { a count of the file }
  function TakeCount(Most: Integer): Integer;
  begin
    R.ReadBuffer(Result, SizeOf(Result));
    if (Result < 0) or (Result > Most) then raise EReadError.Create('it is damaged');
  end;

  { a count that is known only now, written over the one that stood there }
  procedure Correct(At: Int64; Value: Integer);
  begin
    if At < 0 then Exit;
    Dst.Position := At;
    Dst.WriteBuffer(Value, SizeOf(Value));
  end;

begin
  Src := nil;
  Dst := nil;
  R := nil;
  W := nil;
  Held := False;
  GeoAt := -1;
  PairsAt := -1;
  GeoLeft := 0;
  PairsLeft := 0;
  Age := FileAge(Path);
  try
    try
      Src := TFileStream.Create(Path, fmOpenRead or fmShareDenyWrite);
      Dst := TFileStream.Create(Tmp, fmCreate);
      R := TReadBufStream.Create(Src, 65536);
      W := TWriteBufStream.Create(Dst, 65536);
      R.ReadBuffer(Magic, SizeOf(Magic));
      R.ReadBuffer(Version, SizeOf(Version));
      if (Magic <> BINARY_MAGIC) or (Version < 1) or (Version > BINARY_VERSION) then
        raise EReadError.Create('it is no copy of this version');
      Count := TakeCount(MAX_PROFILES_HARD);
      W.WriteBuffer(Magic, SizeOf(Magic));
      W.WriteBuffer(Version, SizeOf(Version));
      W.WriteBuffer(Count, SizeOf(Count));
      SetLength(Gone, Count);
      for i := 0 to Count - 1 do
      begin
        if ShuttingDown then raise EAbort.Create('the server is shutting down');
        R.ReadBuffer(Head, SizeOf(Head));
        n := Head.OtherNamesCount + Head.OtherSteamsCount + Head.OtherHWIDsCount + Head.OtherIPsCount;
        SetLength(List, n);
        if n > 0 then R.ReadBuffer(List[0], n * SizeOf(TBinaryOtherData));
        Gone[i] := IsForgotten(FWho, i, Head, List);
        if Gone[i] then
        begin
          Held := True;
          { the addresses it had in this copy; only what nobody else has now goes }
          LockProfiles;
          try
            for k := n - Head.OtherIPsCount to n - 1 do
            begin
              IP := GetOtherDataString(List[k]);
              if (IP <> '') and not AddressOfOthers(IP, FIndex) then FPlaces.Add(IP);
            end;
          finally UnlockProfiles; end;
          FillChar(Head, SizeOf(Head), 0);
          n := 0;
        end;
        W.WriteBuffer(Head, SizeOf(Head));
        if n > 0 then W.WriteBuffer(List[0], n * SizeOf(TBinaryOtherData));
      end;
      if not Held then Exit;
      if Version >= 3 then
      begin
        n := TakeCount(MaxInt);
        GeoAt := W.Position;
        W.WriteBuffer(n, SizeOf(n));
        for i := 0 to n - 1 do
        begin
          R.ReadBuffer(Geo, SizeOf(Geo));
          if FPlaces.IndexOf(string(Geo.IP)) >= 0 then Continue;
          W.WriteBuffer(Geo, SizeOf(Geo));
          Inc(GeoLeft);
        end;
      end;
      { the sections, each behind its own word }
      while R.Position < Src.Size do
      begin
        R.ReadBuffer(Magic, SizeOf(Magic));
        if (Magic <> VISITS_MAGIC) and (Magic <> STEAM_MAGIC) and (Magic <> VERDICT_MAGIC) then
          raise EReadError.Create('it has a part of a newer version');
        W.WriteBuffer(Magic, SizeOf(Magic));
        if Magic = VERDICT_MAGIC then Rows := TakeCount(MAX_VERDICTS) else Rows := TakeCount(Count);
        PairsAt := W.Position;
        W.WriteBuffer(Rows, SizeOf(Rows));
        PairsLeft := Rows;
        for i := 0 to Rows - 1 do
          if Magic = VISITS_MAGIC then
          begin
            n := TakeCount(MAX_VISITS_READ);
            SetLength(Visits, n);
            if n > 0 then R.ReadBuffer(Visits[0], n * SizeOf(TVisitEntry));
            if Gone[i] then n := 0;
            W.WriteBuffer(n, SizeOf(n));
            if n > 0 then W.WriteBuffer(Visits[0], n * SizeOf(TVisitEntry));
          end
          else if Magic = STEAM_MAGIC then
          begin
            R.ReadBuffer(Steam, SizeOf(Steam));
            if Gone[i] then FillChar(Steam, SizeOf(Steam), 0);
            W.WriteBuffer(Steam, SizeOf(Steam));
          end
          else
          begin
            R.ReadBuffer(Pair, SizeOf(Pair));
            if ((Pair.A >= 0) and (Pair.A < Count) and Gone[Pair.A]) or
               ((Pair.B >= 0) and (Pair.B < Count) and Gone[Pair.B]) then Dec(PairsLeft)
            else W.WriteBuffer(Pair, SizeOf(Pair));
          end;
        if Magic <> VERDICT_MAGIC then PairsAt := -1;
      end;
      FreeAndNil(W);
      Correct(GeoAt, GeoLeft);
      Correct(PairsAt, PairsLeft);
      if not SyncFileHandle(Dst.Handle) then raise EWriteError.Create('it could not be put on the disk');
    finally
      { after an error what is left of it may not fit on the disk either }
      try W.Free; except end;
      R.Free;
      Dst.Free;
      Src.Free;
    end;
    { it keeps its age: the next copy is due by it }
    FileSetDate(Tmp, Age);
    if not ReplaceFileAtomic(Tmp, Path) then raise EInOutError.Create('its file could not be replaced');
    Inc(FCopies);
  finally
    if FileExists(Tmp) then DeleteFile(Tmp);
  end;
end;

{ every copy of the list that has not been gone through yet }
procedure TForgetThread.OutOfCopies;
var
  Files: TStringList;
  Dir: string;
  k: Integer;
begin
  FLeft.Clear;
  Dir := BackupDirFor(CurrentDbPath) + PathDelim;
  Files := ListBackupFiles(CurrentDbPath);
  try
    for k := 0 to Files.Count - 1 do
      if FDone.IndexOf(Files[k]) < 0 then
        try
          OutOfCopy(Dir + Files[k], Dir + FORGET_TMP);
          FDone.Add(Files[k]);
        except
          on E: Exception do
          begin
            if ShuttingDown then Exit;
            FLeft.Add(Files[k]);
            LogEvent(Format('account #%d could not be taken out of the copy %s: %s', [FIndex, Files[k], E.Message]));
          end;
        end;
  finally Files.Free; end;
end;

{ the account itself; False, and who asked hears why, when it is not the one that was shown any
  more or the server stops }
function TForgetThread.OutOfMemory: Boolean;
var
  Why: string;
  Old: TProfileData;
  Before: AnsiString;
  k: Integer;
begin
  LockProfiles;
  try
    Why := ForgetBlocked(FIndex);
    if (Why = '') and (ForgetCode(FIndex) <> FCode) then
      Why := Format('Account #%d has changed since you saw it: look again.', [FIndex]);
    if LastWrite then Why := 'The server stops.';
    Result := Why = '';
    if Result then
    begin
      for k := VerdictCount - 1 downto 0 do
        if (Verdicts[k].A = FIndex) or (Verdicts[k].B = FIndex) then
          StoreVerdict(Verdicts[k].A, Verdicts[k].B, VERDICT_NONE, 'forget');
      Old := Profiles[FIndex];
      Before := SharedBefore(FIndex);
      ForgetProfile(FIndex);
      SharedKeep(FIndex, Before);
      MarkDirty(FIndex);
      OwnAddresses(Old, FIndex, FPlaces);
      ForgetPlaces(FPlaces, True);
    end;
  finally UnlockProfiles; end;
  if Result then
    LogEvent(Format('account #%d was removed (/af_forget, %s)', [FIndex, FBy]))
  else
  begin
    if FCopies > 0 then Why := Why + Format(' (%d copies are without it already.)', [FCopies]);
    Tell(Settings.ColWarn, Why);
    LogEvent(Format('account #%d was not removed: %s', [FIndex, Why]));
  end;
end;

{ A full write from now on, started by the game thread (Notice_Line). False when it failed. }
function WriteForForget: Boolean;
begin
  SaveWanted := True;
  { it goes down once the write runs }
  while (SaveWanted or SaveInProgress) and not ShuttingDown do Sleep(20);
  Result := not SaveError;
end;

{ files of the database that were set aside, by a restore or because they could not be read;
  nothing ever deletes them }
function FilesAside(const Db: string): string;
var
  Info: TSearchRec;
  n: Integer;
begin
  Result := '';
  n := 0;
  if FindFirst(Db + '.*', faAnyFile, Info) = 0 then
  begin
    repeat
      if (Pos('.replaced-', Info.Name) = 0) and (Pos('.unreadable-', Info.Name) = 0) then Continue;
      Inc(n);
      if n > 2 then Continue;
      if Result <> '' then Result := Result + ', ';
      Result := Result + Info.Name;
    until FindNext(Info) <> 0;
    FindClose(Info);
  end;
  if n > 2 then Result := Result + Format(' and %d more', [n - 2]);
end;

{ what is done, and what still holds the account and until when }
procedure TForgetThread.Report(Written: Boolean);
var
  Line, Copies: string;
  Waited: Integer;
  Waits: Boolean;
begin
  if Settings.BackupHours > 0 then
    Copies := Format('for up to %d day(s)', [Ceil(Settings.BackupHours * Settings.BackupKeep / 24)])
  else
    Copies := 'until you delete them';
  if not Written then
  begin
    Tell(Settings.ColError, Format('Account #%d is removed, but the file could not be written:', [FIndex]));
    Tell(Settings.ColError, 'it and its .bak hold the account until two full writes (/storage save) are done.');
  end
  else
  begin
    if FCopies > 0 then Line := Format(', the journal and %d copies.', [FCopies]) else Line := ' and the journal.';
    Tell(Settings.ColGood, Format('Account #%d is removed from the database, its .bak', [FIndex]) + Line);
  end;
  if FLeft.Count > 0 then
    Tell(Settings.ColWarn, Format('Not from %d copies (%s ...): they hold it %s.', [FLeft.Count, FLeft[0], Copies]));
  if SharedOn then
  begin
    { the exchange runs every SyncSeconds: a while longer tells whether the database answers }
    Waited := 0;
    repeat
      LockProfiles;
      try
        Waits := (SharedDirtyArr[FIndex] <> 0) or (SharedFlight[FIndex] <> 0);
      finally UnlockProfiles; end;
      if Waits then Sleep(100);
      Inc(Waited);
    until not Waits or ShuttingDown or (Waited > Settings.SyncSeconds * 10 + 200);
    if Waits then
      Tell(Settings.ColWarn, 'The shared database does not answer: it holds the account until it does.')
    else
    begin
      Tell(Settings.ColGood, 'It is out of the shared database; the other servers follow with their next exchange.');
      Tell(Settings.ColInfo, 'Their files follow with two full writes, their copies hold it ' + Copies + '.');
    end;
  end
  else if Settings.MysqlEngine = ENGINE_MIRROR then
    Tell(Settings.ColInfo, Format('The copy in MySQL is without it after its next write (at most %d min).',
      [Settings.MysqlMinutes]));
  Line := FilesAside(CurrentDbPath);
  if Line <> '' then
    Tell(Settings.ColWarn, 'Set aside, they hold it until you delete them: ' + Line + '.');
  if Settings.LogKeepDays > 0 then Line := Format('for %d day(s)', [Settings.LogKeepDays]) else Line := 'until you delete them';
  Tell(Settings.ColInfo, 'Logs are not touched: logs/antifake stays ' + Line + ' (README, Forgetting an account).');
end;

procedure TForgetThread.Execute;
var
  Written: Boolean;
begin
  GuardWorkerThread;
  try
    try
      LockProfiles;
      try
        FWho.Index := FIndex;
        FWho.Registered := Profiles[FIndex].Profile.RegisterTime;
        FWho.Steams := Copy(Profiles[FIndex].OtherSteams);
        FWho.Hwids := Copy(Profiles[FIndex].OtherHWIDs);
        OwnAddresses(Profiles[FIndex], FIndex, FPlaces);
      finally UnlockProfiles; end;
      OutOfCopies;
      if not OutOfMemory then Exit;
      Written := WriteForForget;
      { with the journal turned off an old one would stay beside the file }
      if Written and (Settings.JournalSeconds <= 0) then DeleteFile(JournalNameFor(CurrentDbPath));
      Written := Written and WriteForForget;
      { a full write that ran before all this may have made one more copy }
      OutOfCopies;
      if not ShuttingDown then Report(Written);
    except
      on E: Exception do
      begin
        LogEvent(Format('removing account #%d stopped: %s', [FIndex, E.Message]));
        Tell(Settings.ColError, Format('Removing account #%d stopped: %s', [FIndex, E.Message]));
      end;
    end;
  finally
    InterLockedExchange(ForgetBusy, 0);
  end;
end;

{ /af_forget #N: the account and its code; /af_forget #N <code>: it goes }
procedure ViewForget(Slot: Integer; const Params, Who: string);
var
  W: TStringList;
  Index, k, Pairs: Integer;
  Typed, Code, Why, Account: string;
  Lines: array[0..1] of string;
begin
  Index := -1;
  Typed := '';
  W := TStringList.Create;
  try
    SplitWords(Params, W);
    { a number and never a name: names repeat }
    if (W.Count = 1) or (W.Count = 2) then Index := AccountNumberOf(W[0]);
    if W.Count = 2 then Typed := UpperCase(W[1]);
  finally W.Free; end;
  if Index < 0 then
  begin
    SayUsage(Slot, 'af_forget');
    Exit;
  end;
  LockProfiles;
  try
    Why := ForgetBlocked(Index);
    if Why = '' then
    begin
      Code := ForgetCode(Index);
      Pairs := 0;
      for k := 0 to VerdictCount - 1 do
        if (Verdicts[k].A = Index) or (Verdicts[k].B = Index) then Inc(Pairs);
      Account := GetProfileActiveSteam(Index);
      if Account = '' then Account := 'none';
      with Profiles[Index] do
      begin
        Lines[0] := Format('#%d %s | Steam %s | first game %s | last game %s', [Index, GetProfileActiveName(Index), Account,
          DateText(Profile.RegisterTime), DateTimeText(Profile.LastPlayedTime)]);
        Lines[1] := Format('%d names, %d Steam accounts, %d computers, %d addresses, %d visits, %d decisions, %s played',
          [Length(OtherNames), Length(OtherSteams), Length(OtherHWIDs), Length(OtherIPs), Length(Visits), Pairs,
          SecondsText(Profile.TimePlayed)]);
      end;
    end;
  finally UnlockProfiles; end;
  if Why <> '' then
  begin
    Say(Slot, CLR_WARN, Why);
    Exit;
  end;
  if Typed <> Code then
  begin
    if Typed <> '' then
      Say(Slot, CLR_WARN, 'That is not the code of the account as it is now; nothing was removed.');
    for k := 0 to High(Lines) do Say(Slot, CLR_MAIN, Lines[k]);
    Say(Slot, CLR_WARN, 'To remove it for good, here and in the copies: ' + PrefixFor(Slot) + 'af_forget #' +
      IntToStr(Index) + ' ' + Code);
    Exit;
  end;
  if InterLockedExchange(ForgetBusy, 1) <> 0 then
  begin
    Say(Slot, CLR_WARN, 'An account is being removed right now; ask again when that is done.');
    Exit;
  end;
  try
    StartBackground(TForgetThread.Create(Slot, Index, Code, Who));
  except
    InterLockedExchange(ForgetBusy, 0);
    raise;
  end;
  Say(Slot, CLR_INFO, Format('Removing account #%d; you hear when it is done.', [Index]));
end;
