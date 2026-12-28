program affixture;

{ AntiFake Extended 2.2.0 - the fixtures of the account format for a website (TEST-03).

  Written by the library's own code - its records and SharedPackData, SetOtherDataString,
  SetGeoString, MarkProfileFirstUsed, SanitizeString, CalculateSimilarity, LinkScoreOf,
  KeptToConsole and CodepageToUtf8 - so that a reader in another language (the PHP codec of
  ZitroStats) is checked against what the game servers really write. Everything in them is made
  up: no player of any server is in them.

    affixture <folder>

  writes into the folder (made when missing):
    profile-<case>.bin   af_db_profiles.data of one account, the layout of SharedPackData: a number
                         (0), the head (200 bytes), four lists (a count, then 109 bytes an entry), the
                         visits (a count, then 92 bytes a visit), what Steam said (117 bytes)
    profile-<case>.json  every field of it as the library reads it: texts as their bytes in hex and,
                         read in the code page the case names, as UTF-8; dates as the eight bytes of
                         the double and as a number
    geo-<case>.bin/json  af_db_geo.data of one place (a TGeoEntry, 515 bytes)
    sanitize.json        SanitizeString: what a name is compared as
    similarity.json      CalculateSimilarity: the whole table (longer name 1-64 x distance) and names
                         that are empty or become empty
    linkscore.json       LinkScoreOf: every combination of what two accounts share, with and without
                         names
    kepttoconsole.json   KeptToConsole with the code pages 1250 and 1252
    codepage.json        CodepageToUtf8 of every byte 128-255 in 1250, 1252, 65001 and any other
  The same program writes the same bytes on Windows and on Linux i386 (the gate TEST-13 compares).
  Built from the library folder (source_dll) with FPC 3.2.2:
    fpc -Mobjfpc -Sh -O2 -Fu. -Fi. -FUbuild/test -FEbuild/test tests/affixture.pas }

{$mode objfpc}{$H+}

uses
  {$IFDEF UNIX}cthreads, BaseUnix, Unix,{$ENDIF}
  SysUtils, Classes, Math, DateUtils, Process, dynlibs, fphttpclient, ssockets, fpjson, jsonparser, crc, mysqlwire;

{$I af_types.inc}
{$I af_settings.inc}
{$I af_util.inc}
{$I af_geo.inc}
{$I af_profiles.inc}
{$I af_match.inc}
{$I af_steam.inc}

{ what these parts of the library declare and the rest of it implements; nothing here runs it }
procedure TSearchThread.Execute; begin end;
constructor TSearchThread.Create(const ATask: TSearchTask); begin inherited Create(True); end;
procedure TLoadThread.Execute; begin end;
constructor TLoadThread.Create(const APath: string; TryMysql: Boolean); begin inherited Create(True); end;
procedure TSaveThread.Execute; begin end;
constructor TSaveThread.Create(const APath: string; AAsker, ASession: Integer); begin inherited Create(True); end;

const
  EOL = #13#10;

var
  OutDir: string;
  Written: TStringList;
  FS: TFormatSettings;

{ ---------------- writing ---------------- }

procedure WriteRaw(const Name: string; const Data: AnsiString);
var
  F: TFileStream;
begin
  F := TFileStream.Create(OutDir + Name, fmCreate);
  try
    if Data <> '' then F.WriteBuffer(Data[1], Length(Data));
  finally F.Free; end;
  Written.Add(Format('%s %d', [Name, Length(Data)]));
end;

function Hex(const S: AnsiString): string;
const
  D: array[0..15] of Char = '0123456789ABCDEF';
var
  k: Integer;
begin
  SetLength(Result, Length(S) * 2);
  for k := 1 to Length(S) do
  begin
    Result[k * 2 - 1] := D[Byte(S[k]) shr 4];
    Result[k * 2] := D[Byte(S[k]) and 15];
  end;
end;

function HexOf(const Buf; Size: Integer): string;
var
  S: AnsiString;
begin
  SetLength(S, Size);
  if Size > 0 then Move(Buf, S[1], Size);
  Result := Hex(S);
end;

{ a JSON string of UTF-8 text }
function J(const S: AnsiString): string;
var
  k: Integer;
  C: Char;
begin
  Result := '"';
  for k := 1 to Length(S) do
  begin
    C := S[k];
    case C of
      '"': Result := Result + '\"';
      '\': Result := Result + '\\';
    else
      if Ord(C) < 32 then Result := Result + '\u' + IntToHex(Ord(C), 4)
      else Result := Result + C;
    end;
  end;
  Result := Result + '"';
end;

{ a text of the library: its bytes, and what they are read in that code page }
function T(const S: AnsiString; CP: Integer): string;
begin
  Result := '{"hex": ' + J(Hex(S)) + ', "utf8": ' + J(CleanUtf8(CodepageToUtf8(S, CP))) + '}';
end;

{ the text of a fixed field up to its first zero (all of it when there is none) }
function Field(const Buf: array of Char): AnsiString;
var
  n: Integer;
begin
  n := 0;
  while (n < Length(Buf)) and (Buf[n] <> #0) do Inc(n);
  SetLength(Result, n);
  if n > 0 then Move(Buf[0], Result[1], n);
end;

{ a double: its eight bytes as they lie in the record, and its value }
function D(V: Double): string;
var
  Txt: string;
begin
  if IsNan(V) then Txt := 'NaN'
  else if IsInfinite(V) then
  begin
    if V > 0 then Txt := 'Infinity' else Txt := '-Infinity';
  end
  else Txt := FloatToStrF(V, ffGeneral, 17, 0, FS);
  Result := '{"bits": ' + J(HexOf(V, 8)) + ', "value": ' + J(Txt) + '}';
end;

procedure WriteJson(const Name, Body: string);
begin
  WriteRaw(Name, Body + EOL);
end;

{ ---------------- one account ---------------- }

function NewEntry(const S: AnsiString; Logins, Spec, Played: Int64; First, Last: Double): TBinaryOtherData;
begin
  FillChar(Result, SizeOf(Result), 0);
  SetOtherDataString(Result, S);
  Result.LoginCount := Logins;
  Result.TimeOnSpectator := Spec;
  Result.TimePlayed := Played;
  Result.FirstUsedDate := First;
  Result.LastUsedDate := Last;
end;

procedure Add(var Arr: TBinaryOtherDataArray; const E: TBinaryOtherData);
begin
  SetLength(Arr, Length(Arr) + 1);
  Arr[High(Arr)] := E;
end;

{ the entry used last is the one in use, as the library marks it }
procedure MarkLast(var Arr: TBinaryOtherDataArray);
var
  k, Best: Integer;
begin
  Best := -1;
  for k := 0 to High(Arr) do
  begin
    Arr[k].LastUsed := 0;
    Arr[k].IsActive := 0;
    if (Best < 0) or (Arr[k].LastUsedDate > Arr[Best].LastUsedDate) then Best := k;
  end;
  if Best >= 0 then
  begin
    Arr[Best].LastUsed := 1;
    Arr[Best].IsActive := 1;
  end;
end;

procedure Fresh;
begin
  ProfileCount := 1;
  SetLength(Profiles, 1);
  FillChar(Profiles[0].Profile, SizeOf(TBinaryProfile), 0);
  Profiles[0].OtherNames := nil;
  Profiles[0].OtherSteams := nil;
  Profiles[0].OtherHWIDs := nil;
  Profiles[0].OtherIPs := nil;
  Profiles[0].Visits := nil;
  FillChar(Profiles[0].Steam, SizeOf(TSteamInfo), 0);
end;

function Dt(Y, Mo, Dd, H, Mi, S: Word): Double;
begin
  Result := EncodeDateTime(Y, Mo, Dd, H, Mi, S, 0);
end;

procedure Visit(Started: Double; Secs: LongInt; const IP, Name, Hwid, Country: AnsiString; Conf, Flags: Byte;
  Servers: Word);
var
  V: TVisitEntry;
begin
  FillChar(V, SizeOf(V), 0);
  V.Started := Started;
  V.Seconds := Secs;
  { as Visit_Note writes them: the address, the name, the computer cut to 15 letters, the country }
  SetGeoString(V.IP, IP);
  SetKeptString(V.Name, Name);
  SetKeptString(V.Hwid, Copy(Hwid, 1, 15));
  SetGeoString(V.CountryCode, Country);
  V.Confidence := Conf;
  V.Flags := Flags;
  V.Servers := Servers;
  SetLength(Profiles[0].Visits, Length(Profiles[0].Visits) + 1);
  Profiles[0].Visits[High(Profiles[0].Visits)] := V;
end;

{ the head shows the entries in use, as the library keeps it }
procedure Heads(const Name, Steam, Hwid, IP: AnsiString);
begin
  SetProfileActiveName(0, Name);
  SetProfileActiveSteam(0, Steam);
  SetProfileActiveHWID(0, Hwid);
  SetProfileActiveIP(0, IP);
end;

function ListJson(const Arr: TBinaryOtherDataArray; CP: Integer): string;
var
  k: Integer;
  E: TBinaryOtherData;
begin
  Result := '[';
  for k := 0 to High(Arr) do
  begin
    E := Arr[k];
    if k > 0 then Result := Result + ',';
    Result := Result + EOL + '    {"text": ' + T(GetOtherDataString(E), CP) + ', "len": ' + IntToStr(E.DataLen) +
      ', "field_hex": ' + J(HexOf(E.DataString, MAX_STRING_LEN)) + ', "is_active": ' + IntToStr(E.IsActive) +
      ', "first_used": ' + IntToStr(E.FirstUsed) + ', "last_used": ' + IntToStr(E.LastUsed) +
      ', "logins": ' + IntToStr(E.LoginCount) + ', "spectator": ' + IntToStr(E.TimeOnSpectator) +
      ', "played": ' + IntToStr(E.TimePlayed) + ', "first_date": ' + D(E.FirstUsedDate) +
      ', "last_date": ' + D(E.LastUsedDate) + '}';
  end;
  if Length(Arr) > 0 then Result := Result + EOL + '  ';
  Result := Result + ']';
end;

procedure WriteProfile(const Name, About: string; CP: Integer);
var
  P: TProfileData;
  Data: AnsiString;
  H: TBinaryProfile;
  S: TSteamInfo;
  k: Integer;
  Body, Vs: string;
  V: TVisitEntry;
begin
  MarkProfileFirstUsed(Profiles[0]);
  P := Profiles[0];
  Data := SharedPackData(P);
  WriteRaw('profile-' + Name + '.bin', Data);
  H := P.Profile;
  S := P.Steam;
  Vs := '[';
  for k := 0 to High(P.Visits) do
  begin
    V := P.Visits[k];
    if k > 0 then Vs := Vs + ',';
    Vs := Vs + EOL + '    {"started": ' + D(V.Started) + ', "seconds": ' + IntToStr(V.Seconds) + ', "ip": ' +
      T(Field(V.IP), CP) + ', "name": ' + T(Field(V.Name), CP) + ', "hwid": ' + T(Field(V.Hwid), CP) +
      ', "country": ' + T(Field(V.CountryCode), CP) + ', "confidence": ' + IntToStr(V.Confidence) +
      ', "flags": ' + IntToStr(V.Flags) + ', "servers": ' + IntToStr(V.Servers) + '}';
  end;
  if Length(P.Visits) > 0 then Vs := Vs + EOL + '  ';
  Vs := Vs + ']';
  Body := '{' + EOL +
    '  "file": ' + J('profile-' + Name + '.bin') + ',' + EOL +
    '  "about": ' + J(About) + ',' + EOL +
    '  "codepage": ' + IntToStr(CP) + ',' + EOL +
    '  "size": ' + IntToStr(Length(Data)) + ',' + EOL +
    '  "head": {"name": ' + T(Copy(H.ActiveName, 1, H.ActiveNameLen), CP) + ', "name_len": ' + IntToStr(H.ActiveNameLen) +
      ', "steam": ' + T(Copy(H.ActiveSteam, 1, H.ActiveSteamLen), CP) + ', "steam_len": ' + IntToStr(H.ActiveSteamLen) +
      ', "hwid": ' + T(Copy(H.ActiveHWID, 1, H.ActiveHWIDLen), CP) + ', "hwid_len": ' + IntToStr(H.ActiveHWIDLen) +
      ', "ip": ' + T(Copy(H.ActiveIP, 1, H.ActiveIPLen), CP) + ', "ip_len": ' + IntToStr(H.ActiveIPLen) +
      ', "register_time": ' + D(H.RegisterTime) + ', "last_played": ' + D(H.LastPlayedTime) +
      ', "time_played": ' + IntToStr(H.TimePlayed) + ', "time_spectator": ' + IntToStr(H.TimeOnSpectator) +
      ', "counts": [' + IntToStr(Length(P.OtherNames)) + ', ' + IntToStr(Length(P.OtherSteams)) + ', ' +
      IntToStr(Length(P.OtherHWIDs)) + ', ' + IntToStr(Length(P.OtherIPs)) + ']},' + EOL +
    '  "names": ' + ListJson(P.OtherNames, CP) + ',' + EOL +
    '  "steams": ' + ListJson(P.OtherSteams, CP) + ',' + EOL +
    '  "hwids": ' + ListJson(P.OtherHWIDs, CP) + ',' + EOL +
    '  "ips": ' + ListJson(P.OtherIPs, CP) + ',' + EOL +
    '  "visits": ' + Vs + ',' + EOL +
    '  "steam_info": {"steam_id": ' + T(Field(S.SteamId), CP) + ', "persona": ' + T(Field(S.Persona), CP) +
      ', "persona_field_hex": ' + J(HexOf(S.Persona, SizeOf(S.Persona))) + ', "country": ' + T(Field(S.Country), CP) +
      ', "created": ' + D(S.Created) + ', "fetched": ' + D(S.Fetched) + ', "visible": ' + IntToStr(S.Visible) +
      ', "vac_bans": ' + IntToStr(S.VacBans) + ', "game_bans": ' + IntToStr(S.GameBans) +
      ', "community_ban": ' + IntToStr(S.CommunityBan) + ', "trade_ban": ' + IntToStr(S.TradeBan) +
      ', "days_since_last_ban": ' + IntToStr(S.DaysSinceLastBan) + '}' + EOL +
    '}';
  WriteJson('profile-' + Name + '.json', Body);
end;

{ ---------------- the accounts ---------------- }

procedure Profiles1;
var
  k: Integer;
  T0: Double;
  S: AnsiString;
begin
  T0 := Dt(2026, 1, 2, 3, 4, 5);

  Fresh;
  WriteProfile('empty', 'nothing in it: SharedEmptyData, 341 bytes (an account emptied by the cleanup or by afforget)', 1250);

  Fresh;
  Add(Profiles[0].OtherNames, NewEntry('Gracz', 3, 60, 3600, T0, T0 + 1));
  Add(Profiles[0].OtherSteams, NewEntry('S12345678', 3, 60, 3600, T0, T0 + 1));
  Add(Profiles[0].OtherHWIDs, NewEntry('A1B2C3D4E5F60718', 3, 60, 3600, T0, T0 + 1));
  Add(Profiles[0].OtherIPs, NewEntry('192.0.2.10', 3, 60, 3600, T0, T0 + 1));
  MarkLast(Profiles[0].OtherNames);
  MarkLast(Profiles[0].OtherSteams);
  MarkLast(Profiles[0].OtherHWIDs);
  MarkLast(Profiles[0].OtherIPs);
  Heads('Gracz', 'S12345678', 'A1B2C3D4E5F60718', '192.0.2.10');
  Profiles[0].Profile.RegisterTime := T0;
  Profiles[0].Profile.LastPlayedTime := T0 + 1;
  Profiles[0].Profile.TimePlayed := 3600;
  Profiles[0].Profile.TimeOnSpectator := 60;
  WriteProfile('minimal', 'one name, Steam account, computer and address', 1250);

  { Polish letters as a Windows 1250 game writes them: Żółw, Gęś, ŁÓDŹ }
  Fresh;
  Add(Profiles[0].OtherNames, NewEntry(#$AF#$F3#$B3'w', 1, 0, 120, T0, T0));
  Add(Profiles[0].OtherNames, NewEntry('G'#$EA#$9C, 2, 0, 240, T0 + 1, T0 + 2));
  Add(Profiles[0].OtherNames, NewEntry(#$A3#$D3'D'#$8F, 1, 0, 60, T0 + 3, T0 + 3));
  Add(Profiles[0].OtherIPs, NewEntry('198.51.100.7', 4, 0, 420, T0, T0 + 3));
  MarkLast(Profiles[0].OtherNames);
  MarkLast(Profiles[0].OtherIPs);
  Heads(#$A3#$D3'D'#$8F, '', '', '198.51.100.7');
  Profiles[0].Profile.RegisterTime := T0;
  Profiles[0].Profile.LastPlayedTime := T0 + 3;
  Profiles[0].Profile.TimePlayed := 420;
  Visit(T0 + 3, 60, '198.51.100.7', #$A3#$D3'D'#$8F, '', 'PL', 90, 0, 1);
  Visit(T0 + 4, 60, '198.51.100.7', 'R'#$D3#$AF'A W'#$CA#$AF, '', 'PL', 90, 0, 1);
  WriteProfile('cp1250', 'names with Polish letters in code page 1250, no Steam account, no computer', 1250);

  { 200 visits, the most an account keeps }
  Fresh;
  Add(Profiles[0].OtherNames, NewEntry('Visitor', 200, 0, 200 * 600, T0, T0 + 199));
  Add(Profiles[0].OtherHWIDs, NewEntry('0011223344556677', 200, 0, 200 * 600, T0, T0 + 199));
  Add(Profiles[0].OtherIPs, NewEntry('203.0.113.1', 100, 0, 100 * 600, T0, T0 + 198));
  Add(Profiles[0].OtherIPs, NewEntry('203.0.113.2', 100, 0, 100 * 600, T0 + 1, T0 + 199));
  MarkLast(Profiles[0].OtherNames);
  MarkLast(Profiles[0].OtherHWIDs);
  MarkLast(Profiles[0].OtherIPs);
  Heads('Visitor', '', '0011223344556677', '203.0.113.2');
  Profiles[0].Profile.RegisterTime := T0;
  Profiles[0].Profile.LastPlayedTime := T0 + 199;
  Profiles[0].Profile.TimePlayed := 200 * 600;
  for k := 0 to 199 do
    Visit(T0 + k, 600 + k, '203.0.113.' + IntToStr(1 + k mod 2), 'Visitor', '0011223344556677', 'DE', k mod 101,
      k mod 4, Word(1 shl (k mod 16)));
  WriteProfile('visits200', '200 visits: confidence 0-100, the flags, the mark of every server 1-16', 1250);

  { full lists }
  Fresh;
  for k := 1 to 20 do Add(Profiles[0].OtherNames, NewEntry('Name' + IntToStr(k), k, k, k * 60, T0 + k, T0 + k + 0.5));
  for k := 1 to 3 do Add(Profiles[0].OtherSteams, NewEntry('S9000000' + IntToStr(k), k, 0, k * 60, T0 + k, T0 + k));
  for k := 1 to 10 do Add(Profiles[0].OtherHWIDs, NewEntry('HW' + IntToStr(1000 + k), k, 0, k * 60, T0 + k, T0 + k));
  for k := 1 to 50 do Add(Profiles[0].OtherIPs, NewEntry('10.0.' + IntToStr(k div 10) + '.' + IntToStr(k), 1, 0, 60, T0 + k,
    T0 + k));
  MarkLast(Profiles[0].OtherNames);
  MarkLast(Profiles[0].OtherSteams);
  MarkLast(Profiles[0].OtherHWIDs);
  MarkLast(Profiles[0].OtherIPs);
  Heads('Name20', 'S90000003', 'HW1010', '10.0.5.50');
  Profiles[0].Profile.RegisterTime := T0 + 1;
  Profiles[0].Profile.LastPlayedTime := T0 + 50;
  Profiles[0].Profile.TimePlayed := 123456789;
  Profiles[0].Profile.TimeOnSpectator := 987654;
  FillChar(Profiles[0].Steam, SizeOf(TSteamInfo), 0);
  SetGeoString(Profiles[0].Steam.SteamId, 'S90000003');
  SetGeoString(Profiles[0].Steam.Persona, 'Full Lists');
  SetGeoString(Profiles[0].Steam.Country, 'CZ');
  Profiles[0].Steam.Created := Dt(2010, 5, 6, 7, 8, 9);
  Profiles[0].Steam.Fetched := T0 + 50;
  Profiles[0].Steam.Visible := 1;
  Profiles[0].Steam.VacBans := 1;
  Profiles[0].Steam.GameBans := 2;
  Profiles[0].Steam.CommunityBan := 1;
  Profiles[0].Steam.TradeBan := 1;
  Profiles[0].Steam.DaysSinceLastBan := 365;
  WriteProfile('full', '20 names, 3 Steam accounts, 10 computers, 50 addresses and what Steam said', 1250);

  { a name on Steam an older version kept as raw UTF-8 (KeptToConsole converts it on its way out) }
  Fresh;
  Add(Profiles[0].OtherNames, NewEntry('Old', 1, 0, 60, T0, T0));
  Add(Profiles[0].OtherSteams, NewEntry('S12340001', 1, 0, 60, T0, T0));
  MarkLast(Profiles[0].OtherNames);
  MarkLast(Profiles[0].OtherSteams);
  Heads('Old', 'S12340001', '', '');
  S := #$C5#$BB#$C3#$B3#$C5#$82'w';
  Move(S[1], Profiles[0].Steam.Persona, Length(S));
  SetGeoString(Profiles[0].Steam.SteamId, 'S12340001');
  Profiles[0].Steam.Fetched := T0;
  WriteProfile('steam-utf8', 'the name on Steam kept as raw UTF-8 (Żółw) by a version before 2.1.1', 1250);

  { dates that are no numbers, and absurd ones }
  Fresh;
  Add(Profiles[0].OtherNames, NewEntry('Clock', 1, 0, 0, NaN, Infinity));
  Add(Profiles[0].OtherIPs, NewEntry('192.0.2.99', 1, 0, 0, -1, 1E300));
  MarkLast(Profiles[0].OtherNames);
  MarkLast(Profiles[0].OtherIPs);
  Heads('Clock', '', '', '192.0.2.99');
  Profiles[0].Profile.RegisterTime := NaN;
  Profiles[0].Profile.LastPlayedTime := -1E300;
  Visit(NaN, -5, '192.0.2.99', 'Clock', '', '', 0, 0, 0);
  WriteProfile('bad-dates', 'dates that are NaN, infinite, negative or absurd, and a visit of -5 seconds', 1250);

  { a name of exactly 64 bytes: no zero after it, in the list and in the head }
  Fresh;
  S := StringOfChar('A', 60) + 'BCDE';
  Add(Profiles[0].OtherNames, NewEntry(S, 1, 0, 60, T0, T0));
  Add(Profiles[0].OtherIPs, NewEntry('192.0.2.64', 1, 0, 60, T0, T0));
  MarkLast(Profiles[0].OtherNames);
  MarkLast(Profiles[0].OtherIPs);
  Heads(S, '', '', '192.0.2.64');
  Visit(T0, 60, '192.0.2.64', S, '', '', 0, 0, 0);
  WriteProfile('name64', 'a name of exactly 64 bytes, without a zero after it (the visit keeps 31 of them)', 1250);

  { bytes that are letters in one code page and nothing in the other }
  Fresh;
  Add(Profiles[0].OtherNames, NewEntry('x'#$81'x', 1, 0, 60, T0, T0));
  Add(Profiles[0].OtherNames, NewEntry('x'#$83'x', 1, 0, 60, T0 + 1, T0 + 1));
  Add(Profiles[0].OtherNames, NewEntry('x'#$88'x', 1, 0, 60, T0 + 2, T0 + 2));
  Add(Profiles[0].OtherNames, NewEntry('x'#$90'x', 1, 0, 60, T0 + 3, T0 + 3));
  Add(Profiles[0].OtherNames, NewEntry('x'#$98'x', 1, 0, 60, T0 + 4, T0 + 4));
  MarkLast(Profiles[0].OtherNames);
  Heads('x'#$98'x', '', '', '');
  WriteProfile('bytes-1250', 'the bytes 81, 83, 88, 90 and 98, read in code page 1250 (none of them is a letter there)', 1250);
  WriteProfile('bytes-1252', 'the same account read in code page 1252 (83, 88 and 98 are letters there)', 1252);

  { names a database must keep apart }
  Fresh;
  Add(Profiles[0].OtherNames, NewEntry('Kowal', 1, 0, 60, T0, T0));
  Add(Profiles[0].OtherNames, NewEntry('kowal', 1, 0, 60, T0 + 1, T0 + 1));
  Add(Profiles[0].OtherNames, NewEntry('Kowal ', 1, 0, 60, T0 + 2, T0 + 2));
  Add(Profiles[0].OtherNames, NewEntry('Zolw', 1, 0, 60, T0 + 3, T0 + 3));
  Add(Profiles[0].OtherNames, NewEntry(#$AF#$F3#$B3'w', 1, 0, 60, T0 + 4, T0 + 4));
  Add(Profiles[0].OtherNames, NewEntry('Kowal'#$A0, 1, 0, 60, T0 + 5, T0 + 5));
  MarkLast(Profiles[0].OtherNames);
  Heads('Kowal'#$A0, '', '', '');
  WriteProfile('pairs', 'names that differ only in a capital, a space at the end, a Polish letter or a no-break space', 1250);

  { UTF-8 that is broken, too short or too long }
  Fresh;
  Add(Profiles[0].OtherNames, NewEntry('Broken'#$C3, 1, 0, 60, T0, T0));
  Add(Profiles[0].OtherSteams, NewEntry('S12340002', 1, 0, 60, T0, T0));
  MarkLast(Profiles[0].OtherNames);
  MarkLast(Profiles[0].OtherSteams);
  Heads('Broken'#$C3, 'S12340002', '', '');
  S := 'a'#$C3#$28'b'#$E2#$82'c'#$C1#$8A'd'#$F0#$9F#$98#$80;
  Move(S[1], Profiles[0].Steam.Persona, Length(S));
  SetGeoString(Profiles[0].Steam.SteamId, 'S12340002');
  WriteProfile('broken-utf8', 'a name that ends in half a letter, and a name on Steam with broken, cut, overlong and 4-byte UTF-8', 1250);
end;

{ ---------------- places ---------------- }

procedure WriteGeo(const Name, About: string; const G: TGeoEntry; CP: Integer);
var
  Data: AnsiString;
begin
  SetLength(Data, SizeOf(TGeoEntry));
  Move(G, Data[1], SizeOf(TGeoEntry));
  WriteRaw('geo-' + Name + '.bin', Data);
  WriteJson('geo-' + Name + '.json', '{' + EOL +
    '  "file": ' + J('geo-' + Name + '.bin') + ', "about": ' + J(About) + ', "codepage": ' + IntToStr(CP) +
    ', "size": ' + IntToStr(Length(Data)) + ',' + EOL +
    '  "ip": ' + T(Field(G.IP), CP) + ', "continent": ' + T(Field(G.Continent), CP) + ', "continent_code": ' +
    T(Field(G.ContinentCode), CP) + ',' + EOL +
    '  "country": ' + T(Field(G.Country), CP) + ', "country_code": ' + T(Field(G.CountryCode), CP) + ',' + EOL +
    '  "region": ' + T(Field(G.Region), CP) + ', "city": ' + T(Field(G.City), CP) + ',' + EOL +
    '  "isp": ' + T(Field(G.ISP), CP) + ', "reverse_dns": ' + T(Field(G.ReverseDNS), CP) + ',' + EOL +
    '  "zip": ' + T(Field(G.Zip), CP) + ', "timezone": ' + T(Field(G.Timezone), CP) + ',' + EOL +
    '  "is_mobile": ' + IntToStr(G.IsMobile) + ', "is_proxy": ' + IntToStr(G.IsProxy) + ', "is_hosting": ' +
    IntToStr(G.IsHosting) + ', "last_updated": ' + D(G.LastUpdated) + EOL + '}');
end;

procedure Places;
var
  G: TGeoEntry;
begin
  Settings.MysqlCodepage := 1250;
  FillChar(G, SizeOf(G), 0);
  SetGeoString(G.IP, '192.0.2.10');
  SetGeoString(G.Continent, 'Europe');
  SetGeoString(G.ContinentCode, 'EU');
  SetGeoString(G.Country, 'Poland');
  SetGeoString(G.CountryCode, 'PL');
  SetGeoString(G.Region, 'Mazowieckie');
  SetGeoString(G.City, 'Warszawa');
  SetGeoString(G.ISP, 'Example Network');
  SetGeoString(G.ReverseDNS, 'host-192-0-2-10.example.net');
  SetGeoString(G.Zip, '00-001');
  SetGeoString(G.Timezone, 'Europe/Warsaw');
  G.LastUpdated := Dt(2026, 3, 4, 5, 6, 7);
  WriteGeo('full', 'every field of a place', G, 1250);

  { the answer of ip-api.com is UTF-8; the library keeps it in the code page of the console }
  FillChar(G, SizeOf(G), 0);
  SetGeoString(G.IP, '192.0.2.11');
  SetGeoString(G.Country, 'Polska');
  SetGeoString(G.CountryCode, 'PL');
  SetGeoString(G.Region, #$C5#$81#$C3#$B3'dzkie');
  SetGeoString(G.City, #$C5#$81#$C3#$B3'd'#$C5#$BA);
  SetGeoString(G.ISP, 'Sie'#$C4#$87' '#$E2#$80#$93' Example');
  G.LastUpdated := Dt(2026, 3, 4, 5, 6, 8);
  WriteGeo('cp1250', 'Łódzkie, Łódź and a dash that 1250 has, from UTF-8 into code page 1250', G, 1250);
  Settings.MysqlCodepage := 1252;
  WriteGeo('cp1250-read-1252', 'the same bytes read in code page 1252', G, 1252);
  FillChar(G, SizeOf(G), 0);
  SetGeoString(G.IP, '192.0.2.12');
  SetGeoString(G.City, #$C5#$81#$C3#$B3'd'#$C5#$BA);
  G.LastUpdated := Dt(2026, 3, 4, 5, 6, 9);
  WriteGeo('cp1252', 'Łódź kept with MysqlCodepage 1252: the letters 1252 lacks are plain ones', G, 1252);
  Settings.MysqlCodepage := 1250;

  FillChar(G, SizeOf(G), 0);
  SetGeoString(G.IP, '2001:db8::1');
  SetGeoString(G.CountryCode, 'NL');
  G.IsMobile := 1;
  G.IsProxy := 1;
  G.IsHosting := 1;
  WriteGeo('flags', 'an IPv6 address, every flag, never looked up (0)', G, 1250);

  FillChar(G, SizeOf(G), 0);
  SetGeoString(G.IP, '255.255.255.255');
  SetGeoString(G.Country, StringOfChar('C', 100));
  SetGeoString(G.ReverseDNS, StringOfChar('r', 200));
  SetGeoString(G.City, 'line'#10'break');
  G.LastUpdated := NaN;
  WriteGeo('long', 'texts longer than their fields (cut to the field less one), a line break (a space), a date that is NaN',
    G, 1250);
end;

{ ---------------- the vectors ---------------- }

const
  NAMES: array[0..23] of AnsiString = (
    '', ' ', 'Kowal', 'KOWAL', 'kowal ', '^1Red^7Name', 'a^', '^^', '[TAG]Player', 'Pl4y3r', 'xXx_N1ck_xXx', '   spaced   ',
    #$AF#$F3#$B3'w', 'Zolw', 'G'#$EA#$9C, #$A3#$D3'D'#$8F, 'x'#$81#$83#$88#$90#$98'x', 'Name'#$A0, #$C5#$BB#$C3#$B3'w',
    'Broken'#$C3, '12345', '-=+=-', 'Mr. Smith', 'aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa');

procedure Vectors;
var
  L, Dd, k, i, Bits, Score, Signals: Integer;
  A, B, Body, Reasons: string;
  Named: Boolean;
  CPs: array[0..3] of Integer = (1250, 1252, 65001, 28591);
  Inputs: array[0..9] of AnsiString;
  Raw: AnsiString;
begin
  Settings.MysqlCodepage := 1250;
  Body := '{"function": "SanitizeString", "cases": [';
  for k := 0 to High(NAMES) do
  begin
    if k > 0 then Body := Body + ',';
    Body := Body + EOL + '  {"in": ' + J(Hex(NAMES[k])) + ', "out": ' + J(Hex(SanitizeString(NAMES[k]))) + '}';
  end;
  WriteJson('sanitize.json', Body + EOL + ']}');

  Body := '{"function": "CalculateSimilarity", "about": "two names of plain letters: the longer has L of them, ' +
    'the other differs in D (Levenshtein); Round of FPC rounds a half to the even number", "table": [';
  for L := 1 to 64 do
    for Dd := 0 to L do
    begin
      A := StringOfChar('a', L);
      B := StringOfChar('a', L - Dd) + StringOfChar('b', Dd);
      if (L > 1) or (Dd > 0) then Body := Body + ',';
      Body := Body + EOL + '  [' + IntToStr(L) + ', ' + IntToStr(Dd) + ', ' + IntToStr(CalculateSimilarity(A, B)) + ']';
    end;
  Body := Body + EOL + '], "pairs": [';
  i := 0;
  for k := 0 to High(NAMES) do
    for L := 0 to High(NAMES) do
      if (k <= L) and ((k < 4) or (L < 4) or ((k + L) mod 5 = 0)) then
      begin
        if i > 0 then Body := Body + ',';
        Body := Body + EOL + '  {"a": ' + J(Hex(NAMES[k])) + ', "b": ' + J(Hex(NAMES[L])) + ', "value": ' +
          IntToStr(CalculateSimilarity(NAMES[k], NAMES[L])) + '}';
        Inc(i);
      end;
  WriteJson('similarity.json', Body + EOL + ']}');

  Body := '{"function": "LinkScoreOf", "bits": {"computer": 1, "address": 2, "steam": 4, "network": 8}, "cases": [';
  i := 0;
  for Bits := 0 to 15 do
    for k := 0 to 6 do
    begin
      Named := k > 0;
      case k of
        1: begin A := 'Kowal'; B := 'Kowal'; end;
        2: begin A := 'Kowalski'; B := 'Kowalsky'; end;
        3: begin A := 'Kowal'; B := 'Nowak'; end;
        4: begin A := ''; B := ''; end;
        5: begin A := '***'; B := '-=-'; end;
        6: begin A := '***'; B := '***'; end;
      else
        begin A := ''; B := ''; end;
      end;
      Score := LinkScoreOf(A, B, Named, Bits, Reasons, Signals);
      if i > 0 then Body := Body + ',';
      Body := Body + EOL + '  {"a": ' + J(A) + ', "b": ' + J(B) + ', "named": ' + BoolToStr(Named, 'true', 'false') +
        ', "bits": ' + IntToStr(Bits) + ', "score": ' + IntToStr(Score) + ', "signals": ' + IntToStr(Signals) +
        ', "reasons": ' + J(Reasons) + '}';
      Inc(i);
    end;
  WriteJson('linkscore.json', Body + EOL + ']}');

  Inputs[0] := 'plain';
  Inputs[1] := #$C5#$BB#$C3#$B3#$C5#$82'w';
  Inputs[2] := 'W'#$CA#$AF;
  Inputs[3] := 'G'#$D3#$A3;
  Inputs[4] := #$C1#$8A;
  Inputs[5] := 'a'#$C3#$28;
  Inputs[6] := #$E2#$80#$93'x';
  Inputs[7] := #$F0#$9F#$98#$80;
  Inputs[8] := #$C3#$A9't'#$C3#$A9;
  Inputs[9] := #$E2#$82;
  Body := '{"function": "KeptToConsole", "cases": [';
  i := 0;
  for k := 0 to 1 do
  begin
    if k = 0 then Settings.MysqlCodepage := 1250 else Settings.MysqlCodepage := 1252;
    for L := 0 to High(Inputs) do
    begin
      if i > 0 then Body := Body + ',';
      Body := Body + EOL + '  {"codepage": ' + IntToStr(Settings.MysqlCodepage) + ', "in": ' + J(Hex(Inputs[L])) +
        ', "out": ' + J(Hex(KeptToConsole(Inputs[L]))) + '}';
      Inc(i);
    end;
  end;
  Settings.MysqlCodepage := 1250;
  WriteJson('kepttoconsole.json', Body + EOL + ']}');

  Body := '{"function": "CodepageToUtf8", "about": "every byte 128-255 alone; 28591 stands for any other code page", "cases": [';
  i := 0;
  for k := 0 to High(CPs) do
    for L := 128 to 255 do
    begin
      Raw := AnsiChar(L);
      if i > 0 then Body := Body + ',';
      Body := Body + EOL + '  [' + IntToStr(CPs[k]) + ', ' + J(Hex(Raw)) + ', ' + J(Hex(CodepageToUtf8(Raw, CPs[k]))) + ']';
      Inc(i);
    end;
  WriteJson('codepage.json', Body + EOL + ']}');
end;

{ ---------------- what only the parts of the library themselves can be asked ---------------- }

procedure Check(const Name: string; Ok: Boolean);
begin
  if Ok then Exit;
  WriteLn('[FAIL] ', Name);
  ExitCode := 1;
end;

{ VisitCooldownMinutes = 0: one visit a day for each address }
procedure VisitDays;
var
  D: Double;
begin
  Settings.VisitCooldownMinutes := 0;
  ProfileCount := 1;
  SetLength(Profiles, 1);
  D := Dt(2026, 3, 4, 10, 0, 0);
  NoteVisitLocked(0, 'Player', 'HW', '192.0.2.1', 60, D, 0, 0, '');
  NoteVisitLocked(0, 'Player', 'HW', '192.0.2.1', 60, D + 0.5, 0, 0, '');
  Check('a visit goes on for the whole day', (Length(Profiles[0].Visits) = 1) and (Profiles[0].Visits[0].Seconds = 120));
  NoteVisitLocked(0, 'Player', 'HW', '192.0.2.1', 60, D + 1, 0, 0, '');
  NoteVisitLocked(0, 'Player', 'HW', '192.0.2.2', 60, D + 1, 0, 0, '');
  Check('the next day begins another one, and so does another address', Length(Profiles[0].Visits) = 3);
  Profiles := nil;
  ProfileCount := 0;
  Settings.VisitCooldownMinutes := DEF_VISIT_COOLDOWN_MINUTES;
end;

{ the place of an address is known only after its visit began }
procedure VisitPlaces;
var
  D: Double;
begin
  ProfileCount := 1;
  SetLength(Profiles, 1);
  D := Dt(2026, 3, 4, 10, 0, 0);
  NoteVisitLocked(0, 'Player', 'HW', '192.0.2.1', 60, D, 0, VF_UNKNOWN, '');
  NoteVisitLocked(0, 'Player', 'HW', '192.0.2.1', 60, D + 1 / 1440, 0, VF_PROXY or VF_HOSTING, 'DE');
  Check('a visit through a proxy in a server room gets its country and its marks later on', (Length(Profiles[0].Visits) = 1) and
    (string(Profiles[0].Visits[0].CountryCode) = 'DE') and
    ((Profiles[0].Visits[0].Flags and (VF_PROXY or VF_HOSTING or VF_UNKNOWN)) = (VF_PROXY or VF_HOSTING)));
  Profiles := nil;
  ProfileCount := 0;
end;

{ lookups of places that get no answer }
procedure GeoPauses;
var
  k: Integer;

  function Seconds: Int64;
  begin
    Result := (Int64(GeoPauseUntil) - Int64(GetTickCount64) + 500) div 1000;
  end;

begin
  InitCriticalSection(GeoCritSec);
  GeoPending := TStringList.Create;
  GeoFailed := TStringList.Create;
  try
    for k := 1 to 4 do GeoLookupDone('192.0.2.' + IntToStr(k), False, -1);
    Check('four lookups that fail together are one failure: a pause of a minute', Seconds = 60);
    GeoPauseUntil := 0;
    GeoLookupDone('192.0.2.5', False, -1);
    Check('the next failure makes it two', Seconds = 120);
    GeoPauseUntil := 0;
    GeoLookupDone('192.0.2.6', False, 0);
    GeoLookupDone('192.0.2.7', False, -1);
    Check('an answer without a place is an answer: a minute again', Seconds = 60);
  finally
    FreeAndNil(GeoPending);
    FreeAndNil(GeoFailed);
    DoneCriticalSection(GeoCritSec);
  end;
end;

{ Batches that Steam does not answer. The "curl" is this program (FakeCurl). }
procedure SteamQuestions;
const
  A = '76561197961500295';
  B = '76561197961500296';
  C = '76561197961500297';
  ANSWER = '{"response":{"players":[{"steamid":"' + C + '","personaname":"Player"}]},"players":[{"SteamId":"' + C + '"}]}'#10'200';

  { one question to its end, whatever the pause }
  procedure Ask(Code: Integer; const Text: string);
  var
    F: TStringList;
  begin
    F := TStringList.Create;
    try
      F.Add(IntToStr(Code));
      F.Add(Text);
      F.SaveToFile(ExtractFilePath(ParamStr(0)) + 'affixture-curl.txt');
    finally F.Free; end;
    SteamPauseUntil := 0;
    Steam_Tick;
    while SteamBusy do Sleep(5);
  end;

begin
  InitCriticalSection(ProfilesCritSec);
  InitCriticalSection(SteamCS);
  InitCriticalSection(BgCS);
  BgThreads := TList.Create;
  SteamQueue := TStringList.Create;
  SteamIndex := TStringList.Create;
  Settings.SteamKey := 'TESTKEY';
  Settings.CurlPath := ParamStr(0);
  SteamQueue.Add(A);
  SteamQueue.Add(B);
  Ask(28, '');
  Check('what curl ended with is said', SteamLastError = 'curl ended with code 28');
  Check('a batch without an answer waits again, after a pause', (SteamQueue.Count = 2) and (SteamPauseUntil > GetTickCount64));
  Ask(28, '');
  Ask(28, '');
  Check('and a third time', SteamQueue.Count = 2);
  Ask(28, '');
  Check('but not for good', SteamQueue.Count = 0);
  SteamQueue.Add(C);
  Ask(0, ANSWER);
  Check('an account that comes later gets its answer', (SteamQueue.Count = 0) and (SteamPauseStep = 0));
  SteamQueue.Add(A);
  Ask(28, '');
  Check('one that waited in vain waits for its player', SteamQueue.Count = 0);
  SteamQueue.Add(A);
  Ask(0, ANSWER);
  SteamQueue.Add(A);
  Ask(28, '');
  Check('until Steam has answered about it', SteamQueue.Count = 1);
  Settings.CurlPath := 'affixture-no-such-curl';
  Ask(28, '');
  Check('a curl that is not there is named', SteamLastError = 'curl could not be started (SteamCurlPath = affixture-no-such-curl)');
  Settings.CurlPath := ParamStr(0);
  Ask(0, '<html></html>'#10'403');
  Check('nothing waits for a key that Steam refused', (SteamQueue.Count = 0) and (SteamRefusedKey = 'TESTKEY'));
  DeleteFile(ExtractFilePath(ParamStr(0)) + 'affixture-curl.txt');
  Settings.SteamKey := '';
end;

{ started as the "curl" of SteamQuestions: the code it ends with and what it says are in the file
  beside it }
procedure FakeCurl;
var
  F: TStringList;
  Code: Integer;
  S: string;
begin
  ReadLn(S);
  F := TStringList.Create;
  F.LoadFromFile(ExtractFilePath(ParamStr(0)) + 'affixture-curl.txt');
  Code := StrToIntDef(F[0], 0);
  F.Delete(0);
  F.LineBreak := #10;
  Write(TrimRight(F.Text));
  F.Free;
  Halt(Code);
end;

begin
  if ParamStr(1) = '-s' then FakeCurl;
  if ParamCount < 1 then
  begin
    WriteLn('Usage: affixture <folder>');
    Halt(2);
  end;
  FS := DefaultFormatSettings;
  FS.DecimalSeparator := '.';
  DefaultFormatSettings.DecimalSeparator := '.';
  OutDir := IncludeTrailingPathDelimiter(ExpandFileName(ParamStr(1)));
  ForceDirectories(OutDir);
  SetDefaultSettings;
  Settings.MysqlCodepage := 1250;
  Written := TStringList.Create;
  try
    Profiles1;
    Places;
    Vectors;
    VisitDays;
    VisitPlaces;
    GeoPauses;
    SteamQuestions;
    Written.LineBreak := EOL;
    WriteRaw('MANIFEST.txt', '; AntiFake Extended 2.2.0 - the fixtures of affixture: the file and its size' + EOL + Written.Text);
    WriteLn(Format('%d files written to %s', [Written.Count, OutDir]));
  finally
    Written.Free;
  end;
end.
