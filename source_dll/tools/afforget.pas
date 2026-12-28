program afforget;

{ AntiFake Extended - "forget an account" (Engine = mysql).

  For a player who asks for their data to be removed: the row of the account in af_db_profiles
  becomes the empty account of the library (341 zero bytes: no name, no Steam account, no
  computer, no address, no visit), every decision of an admin about the account is taken back,
  and both get the next number of the database, so every game server takes the change at its
  next start. The number of the account is never given to anybody else. The places of the
  addresses (af_db_geo) stay: they name no person, and they go after GeoKeepDays.

    afforget --settings <settings.ini of a game server> --account <N> --dry-run
    afforget --settings <settings.ini of a game server> --account <N> --version <V> [--force]

  N is the number of the account in the database; the row of the database is N + 1. /statusa
  shows it as "(database #N)" when the game server knows the account under another number, and
  "(not in the database yet)" before the account was sent; after a start of every server the two
  numbers are the same. --dry-run shows the account (its Steam account, its last game, the version
  of its row) and changes nothing; the change itself needs that version (--version V) and is
  refused when the row changed since. Stop every game server
  first, the ordinary way (they send their last changes then): a server that still holds a change
  of the account sends the account again at its next exchange, and the tool has to run once more.
  The tool refuses while it sees a server that may still run: one seen in af_web_servers or one
  that changed accounts in the last 10 minutes (by the clock of the database), and one that joined
  the database but publishes nothing (AntiFake before 2.2.0: whether it runs cannot be seen).
  Once every server is stopped, wait the 10 minutes or repeat with --force. The decisions are
  taken back at the time of the database, as the SQL of the README does.
  The connection is the one of the [MySQL] section of that settings.ini; the password is never
  printed. Exit code: 0 done (or nothing to do), 1 refused or failed, 2 wrong arguments.

  Built from the library folder (source_dll) with FPC 3.2.2, on Windows:
    mkdir build\tools
    fpc -Mobjfpc -Sh -O2 -Fu. -Fi. -FUbuild/tools -FEbuild/tools tools/afforget.pas
  and on Linux i386 (glibc 2.34 and newer have no __libc_csu_init/fini, which the start code of
  FPC 3.2.2 names), with the compiler and the units build.sh takes (FPC and FPCUNITS, e.g.
  /usr/local/bin/ppc386 and /usr/local/lib/fpc/3.2.2/units/i386-linux):
    mkdir -p build/tools
    "$FPC" -Pi386 -Tlinux -Mobjfpc -Sh -O2 -Fu. -Fi. "-Fu$FPCUNITS/*" -FUbuild/tools -FEbuild/tools
        -k--defsym=__libc_csu_init=0 -k--defsym=__libc_csu_fini=0 tools/afforget.pas }

{$mode objfpc}{$H+}

uses
  {$IFDEF UNIX}cthreads, BaseUnix, Unix,{$ENDIF}
  SysUtils, Classes, Math, DateUtils, mysqlwire;

{$I af_types.inc}
{$I af_settings.inc}

{ the workers of the library are declared with its records; the tool runs none of them }
procedure TSearchThread.Execute; begin end;
constructor TSearchThread.Create(const ATask: TSearchTask); begin inherited Create(True); end;
procedure TLoadThread.Execute; begin end;
constructor TLoadThread.Create(const APath: string; TryMysql: Boolean); begin inherited Create(True); end;
procedure TSaveThread.Execute; begin end;
constructor TSaveThread.Create(const APath: string; AAsker, ASession: Integer); begin inherited Create(True); end;
procedure TGeoThread.Execute; begin end;
constructor TGeoThread.Create(const TargetIP: string); begin inherited Create(True); end;
procedure TSteamThread.Execute; begin end;
constructor TSteamThread.Create(const AIds: string); begin inherited Create(True); end;

const
  { SharedEmptyData of af_shared.inc: the number in front, an empty head, four empty lists, no
    visit and no Steam entry }
  EMPTY_BYTES = 341;

  { a server seen, or one that changed accounts, this many minutes ago may still run }
  QUIET_MINUTES = 10;

var
  SettingsPath: string = '';
  Account: Int64 = -1;
  Version: Int64 = -1;
  DryRun: Boolean = False;
  Force: Boolean = False;

procedure Say(const S: string);
begin
  WriteLn(S);
end;

procedure Usage;
begin
  Say('Usage: afforget --settings <settings.ini> --account <N> --dry-run');
  Say('       afforget --settings <settings.ini> --account <N> --version <V> [--force]');
  Say('  N is the number of the account in the database ("database #N" of /statusa, or #N after a start of');
  Say('  every server). --dry-run shows the account and the version V of its row; the change needs V and is');
  Say('  refused when the row changed since. Stop every game server first; --force when every one is stopped');
  Say('  but the tool cannot see it (a server before 2.2.0, or stopped minutes ago).');
end;

function ParseArgs: Boolean;
var
  k: Integer;
  A: string;
begin
  Result := False;
  k := 1;
  while k <= ParamCount do
  begin
    A := ParamStr(k);
    if (A = '--settings') and (k < ParamCount) then
    begin
      SettingsPath := ParamStr(k + 1);
      Inc(k, 2);
    end
    else if (A = '--account') and (k < ParamCount) then
    begin
      Account := StrToInt64Def(ParamStr(k + 1), -1);
      Inc(k, 2);
    end
    else if (A = '--version') and (k < ParamCount) then
    begin
      Version := StrToInt64Def(ParamStr(k + 1), -1);
      if Version < 0 then Exit;
      Inc(k, 2);
    end
    else if A = '--dry-run' then
    begin
      DryRun := True;
      Inc(k);
    end
    else if A = '--force' then
    begin
      Force := True;
      Inc(k);
    end
    else
      Exit;
  end;
  { the change itself only with the version a preview showed }
  Result := (SettingsPath <> '') and (Account >= 0) and (Account < MAX_PROFILES_HARD) and (DryRun or (Version >= 0));
end;

function ReadBytes(const Path: string; out Text: AnsiString): Boolean;
var
  F: TFileStream;
begin
  Result := False;
  Text := '';
  try
    F := TFileStream.Create(Path, fmOpenRead or fmShareDenyNone);
    try
      if F.Size > 4 * 1024 * 1024 then Exit;
      SetLength(Text, F.Size);
      if F.Size > 0 then F.ReadBuffer(Text[1], F.Size);
      Result := True;
    finally F.Free; end;
  except
    Result := False;
  end;
end;

{ what an account of the database holds, in numbers (nothing of it is printed but the counts) }
function Describe(const Data: AnsiString; out Empty: Boolean): string;
var
  Head: TBinaryProfile;
  P, k, n, Visits: Integer;
  Counts: array[0..3] of Integer;
begin
  Empty := False;
  if Length(Data) < 4 + SizeOf(TBinaryProfile) + 4 * 4 + 4 + SizeOf(TSteamInfo) then
  begin
    Result := Format('a record of %d bytes that is not an account', [Length(Data)]);
    Exit;
  end;
  Empty := Data = StringOfChar(#0, EMPTY_BYTES);
  Move(Data[5], Head, SizeOf(Head));
  P := 5 + SizeOf(Head);
  for k := 0 to 3 do
  begin
    if P + 3 > Length(Data) then Break;
    Move(Data[P], n, 4);
    if (n < 0) or (n > 100000) then
    begin
      Result := 'a record whose lists cannot be read';
      Exit;
    end;
    Counts[k] := n;
    Inc(P, 4 + n * SizeOf(TBinaryOtherData));
  end;
  Visits := 0;
  if P + 3 <= Length(Data) then Move(Data[P], Visits, 4);
  Result := Format('%d names, %d Steam accounts, %d computers, %d addresses, %d visits, %d s played',
    [Counts[0], Counts[1], Counts[2], Counts[3], Visits, Head.TimePlayed]);
end;

{ what says that a game server may still run, one line each - a server of 2.2.0 seen lately in
  af_web_servers, a server that changed accounts lately (af_db_profiles, by the clock of the
  database against the times the servers write: a server whose clock is behind the database's is not
  seen here), and a server that joined the database and publishes nothing (one before 2.2.0: the
  database cannot tell whether it runs); a retired one is gone }
procedure RunningServers(C: TMyConnection; L: TStrings);
var
  R: TMyResult;
  Published, Retired: TStringList;
  Joined: array of Integer;
  k, Id: Integer;
  Name: string;
  Secs: Int64;
begin
  Published := TStringList.Create;
  Retired := TStringList.Create;
  try
    try
      R := C.Query('SELECT server_id, TIMESTAMPDIFF(SECOND, seen_at, NOW()) FROM af_web_servers ORDER BY server_id');
      try
        for k := 0 to R.RowCount - 1 do
        begin
          Published.Add(IntToStr(R.Int(k, 0)));
          if R.IsNull(k, 1) then Continue;
          Secs := R.Int(k, 1);
          if Secs < QUIET_MINUTES * 60 then
            L.Add(Format('game server %d was seen %d s ago', [R.Int(k, 0), Max(Secs, 0)]));
        end;
      finally R.Free; end;
    except
      { no table of a website: a database of servers before 2.2.0 only }
    end;
    Joined := nil;
    R := C.Query('SELECT name, value FROM af_db_meta WHERE name LIKE ''joined%'' OR name LIKE ''retired%''');
    try
      for k := 0 to R.RowCount - 1 do
      begin
        Name := R.Str(k, 0);
        if (Copy(Name, 1, 7) = 'joined_') and TryStrToInt(Copy(Name, 8, MaxInt), Id) then
        begin
          SetLength(Joined, Length(Joined) + 1);
          Joined[High(Joined)] := Id;
        end
        else if (Copy(Name, 1, 8) = 'retired_') and TryStrToInt(Copy(Name, 9, MaxInt), Id) and (R.Int(k, 1) <> 0) then
          Retired.Add(IntToStr(Id));
      end;
    finally R.Free; end;
    for k := 0 to High(Joined) do
      if (Published.IndexOf(IntToStr(Joined[k])) < 0) and (Retired.IndexOf(IntToStr(Joined[k])) < 0) then
        L.Add(Format('game server %d joined the database and publishes nothing (AntiFake before 2.2.0, or not ' +
          'started with it since): whether it runs cannot be seen', [Joined[k]]));
    R := C.Query('SELECT updated_by, TIMESTAMPDIFF(SECOND, MAX(updated_at), NOW()) FROM af_db_profiles WHERE ' +
      'updated_by <> 0 AND updated_at > NOW() - INTERVAL ' + IntToStr(QUIET_MINUTES) + ' MINUTE GROUP BY updated_by ' +
      'ORDER BY updated_by');
    try
      for k := 0 to R.RowCount - 1 do
        L.Add(Format('game server %d changed accounts %d s ago (by the clock of the database)', [R.Int(k, 0),
          Max(R.Int(k, 1), 0)]));
    finally R.Free; end;
  finally
    Published.Free;
    Retired.Free;
  end;
end;

{ The tables of Engine = mirror that hold something. They are named and never emptied here: another
  server may still use them. }
function MirrorTables(C: TMyConnection): string;
const
  TABLES: array[0..5] of string = ('af_profiles', 'af_other', 'af_visits', 'af_steam', 'af_links', 'af_geo');
var
  R: TMyResult;
  k: Integer;
begin
  Result := '';
  for k := 0 to High(TABLES) do
    try
      R := C.Query('SELECT 1 FROM ' + TABLES[k] + ' LIMIT 1');
      try
        if R.RowCount = 0 then Continue;
      finally R.Free; end;
      if Result <> '' then Result := Result + ', ';
      Result := Result + TABLES[k];
    except
      { no such table }
    end;
end;

function Forget: Integer;
var
  Text: AnsiString;
  S: TAntiFakeSettings;
  Bad, Unknown: Integer;
  C: TMyConnection;
  R: TMyResult;
  Id, Seq, NewSeq, Verdicts, RowVersion: Int64;
  Empty: Boolean;
  What, Name, SteamId, LastGame: string;
  k: Integer;
  Warnings: TStringList;
  Old: string;
begin
  Result := 1;
  if not ParseArgs then
  begin
    Usage;
    Exit(2);
  end;
  if not ReadBytes(SettingsPath, Text) then
  begin
    Say('settings.ini cannot be read: ' + SettingsPath);
    Exit(1);
  end;
  LoadSettingsText(Text, S, Bad, Unknown);
  if S.Setup <> '' then
  begin
    Say(S.Setup + ': ' + SettingsPath);
    Exit(1);
  end;
  if (S.MysqlEngine <> ENGINE_MYSQL) or (Trim(S.MysqlHost) = '') then
  begin
    Say('This settings.ini has no shared database (Engine = mysql with MysqlHost): ' + SettingsPath);
    Say('With Engine = local or mirror the game server removes the account itself: /af_forget #N, in the game or in ' +
      'its console.');
    Exit(1);
  end;
  Id := Account + 1;
  Warnings := TStringList.Create;
  C := TMyConnection.Create;
  try
    try
      C.Host := S.MysqlHost;
      C.Port := S.MysqlPort;
      C.Database := S.MysqlDatabase;
      C.User := S.MysqlUser;
      C.Password := S.MysqlPassword;
      C.ServerPublicKey := S.MysqlServerKey;
      C.KeySetting := 'MysqlServerKey';
      C.IOTimeoutMs := 30000;
      C.Connect;
      C.Exec('SET SESSION innodb_lock_wait_timeout = 30');

      { game servers that may still run: they should be stopped }
      RunningServers(C, Warnings);
      for k := 0 to Warnings.Count - 1 do
        Say('Warning: ' + Warnings[k] + '.');

      { besides the name (names repeat): the Steam account, the last game and the version of the row,
        which the change has to name }
      R := C.Query('SELECT name, data, steam, last_played, version FROM af_db_profiles WHERE id = ' + MyInt(Id));
      try
        if R.RowCount = 0 then
        begin
          Say(Format('There is no account #%d in the database (row %d).', [Account, Id]));
          Exit(1);
        end;
        Name := R.Str(0, 0);
        What := Describe(R.Str(0, 1), Empty);
        if R.IsNull(0, 2) or (R.Str(0, 2) = '') then SteamId := 'none' else SteamId := R.Str(0, 2);
        if R.IsNull(0, 3) then LastGame := 'never' else LastGame := R.Str(0, 3);
        RowVersion := R.Int(0, 4);
      finally R.Free; end;
      R := C.Query('SELECT COUNT(*) FROM af_db_verdicts WHERE (a = ' + MyInt(Id) + ' OR b = ' + MyInt(Id) +
        ') AND verdict <> 0');
      try
        Verdicts := R.Int(0, 0);
      finally R.Free; end;
      if Empty and (Name = '') and (Verdicts = 0) then
      begin
        Say(Format('Account #%d is empty already and no decision names it: nothing to do.', [Account]));
        Exit(0);
      end;
      Say(Format('Account #%d (row %d, version %d), "%s": %s; Steam account %s; last game %s; %d decision(s) of ' +
        'admins name it.', [Account, Id, RowVersion, Name, What, SteamId, LastGame, Verdicts]));
      if DryRun then
      begin
        Say(Format('--dry-run: nothing was changed. When this is the player, forget the account with --account %d ' +
          '--version %d: it becomes empty on every game server at its next start (refused if the row changes ' +
          'before).', [Account, RowVersion]));
        Exit(0);
      end;
      if Version <> RowVersion then
      begin
        Say(Format('Refused: the row of the account changed since the preview (version %d, not %d). Run --dry-run ' +
          'again and check the account.', [RowVersion, Version]));
        Exit(1);
      end;
      if Warnings.Count > 0 then
      begin
        if not Force then
        begin
          Say(Format('Refused: a game server may still run, and one that runs may send the account again. Stop ' +
            'every game server; once every one is stopped, wait until %d minutes have passed or repeat with --force.',
            [QUIET_MINUTES]));
          Exit(1);
        end;
        Say('--force: every game server is stopped, as the one who runs the tool says.');
      end;

      C.Exec('START TRANSACTION');
      try
        { the writers of the database take turns on this row; the change gets the next number }
        R := C.Query('SELECT value FROM af_db_meta WHERE name = ''seq'' FOR UPDATE');
        try
          if R.RowCount = 0 then raise Exception.Create('the database has no row seq in af_db_meta');
          Seq := R.Int(0, 0);
        finally R.Free; end;
        NewSeq := Seq + 1;
        { no Steam account is NULL, as the game servers write it }
        C.Exec('UPDATE af_db_profiles SET data = UNHEX(REPEAT(''00'', ' + IntToStr(EMPTY_BYTES) + ')), name = '''', ' +
          'steam = NULL, computer = '''', address = '''', last_played = NULL, time_played = 0, version = version + 1, ' +
          'seq = ' + MyInt(NewSeq) + ', updated_by = 0, updated_at = NOW() WHERE id = ' + MyInt(Id) +
          ' AND version = ' + MyInt(Version));
        if C.AffectedRows <> 1 then
          raise Exception.Create('the row of the account changed since the preview (another version): nothing was ' +
            'changed; run --dry-run again');
        { Taken back as a decision newer than every copy: a game server that starts with its file
          sends every decision it holds again, and of two with the same time the one sent last
          stays - a decision kept at its old time came back at the next start. The time is the
          database's, as in the SQL of the README: the clock of the computer the tool runs on may
          be ahead, and a decision from the future would beat every later one about the pair. }
        C.Exec('UPDATE af_db_verdicts SET verdict = 0, decided = GREATEST(decided + 1e0 / 86400, ' +
          'TIMESTAMPDIFF(SECOND, ''1899-12-30'', NOW()) / 86400e0), decided_by = ''forget'', seq = ' + MyInt(NewSeq) +
          ', updated_by = 0 WHERE a = ' + MyInt(Id) + ' OR b = ' + MyInt(Id));
        C.Exec('UPDATE af_db_meta SET value = ' + MyInt(NewSeq) + ' WHERE name = ''seq''');
        C.Exec('COMMIT');
      except
        try C.Exec('ROLLBACK'); except end;
        raise;
      end;
      Say(Format('Account #%d is forgotten (change %d of the database): every game server takes it at its next ' +
        'start.', [Account, NewSeq]));
      Old := MirrorTables(C);
      if Old <> '' then
        Say('The tables of an earlier Engine = mirror hold accounts too: ' + Old + '. Empty the rows of every server ' +
          'that does not use it any more.');
      Say('Copies, logs and files put aside still hold it: README.md, Forgetting an account, step 7.');
      Result := 0;
    except
      on E: Exception do
      begin
        Say('Failed: ' + E.Message);
        Exit(1);
      end;
    end;
  finally
    C.Free;
    Warnings.Free;
  end;
end;

begin
  Halt(Forget);
end.
