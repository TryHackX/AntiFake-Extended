{ ---------------------------------------------------------------------------------------
  AntiFake Extended - where an address is: the cache, the lookups and the thread that asks.
  --------------------------------------------------------------------------------------- }

const
  { ip-api.com answers 45 questions a minute from one address; over that it refuses them
    (HTTP 429), and an address that keeps asking is shut out for an hour. However many joins
    and searches ask, no more than this many lookups start in any 60 seconds. }
  GEO_PER_MINUTE = 40;
  { after a lookup that got no answer nothing is asked for a while: 1 minute, then 2, 4 ... }
  GEO_PAUSE_FIRST = 60;
  GEO_PAUSE_MAX = 1800;
  { The service says how long to wait when its minute is used up (X-Ttl, at most 60 seconds in
    practice); a longer wait than this is not taken from an answer that came over plain HTTP, where
    anyone on the way can write it - 99999999 would stop every lookup until the restart. }
  GEO_TTL_MAX = 300;
  { An answer is a few hundred bytes; one bigger than this, headers included, is refused before
    it is all read, so up to MaxLookups of them never fill the memory of the server. }
  GEO_ANSWER_MAX = 16 * 1024;

var
  { when the last GEO_PER_MINUTE lookups started (GetTickCount64), as a ring. GeoCritSec. }
  GeoAsked: array[0..GEO_PER_MINUTE - 1] of QWord;
  GeoAskedNext: Integer = 0;
  GeoPauseUntil: QWord = 0;     { no lookup starts before this }
  GeoPauseStep: Integer = 0;    { pauses in a row, without an answer between them }

procedure TraceStep(const Step: string); forward;

{ a text for the trace with every byte above 127 as <XX>: the letters of a place as they came }
function TraceBytes(const S: string): string;
var
  k: Integer;
begin
  Result := '';
  for k := 1 to Length(S) do
    if Byte(S[k]) > 127 then Result := Result + '<' + IntToHex(Byte(S[k]), 2) + '>'
    else Result := Result + S[k];
end;

{ "Poland, Mazovia, Warsaw": a place without the parts nobody knows, '' when that is all of them }
function PlaceText(const G: TGeoEntry): string;

  procedure Part(const S: string);
  begin
    if (S = '') or (S = 'Unknown') then Exit;
    if Result <> '' then Result := Result + ', ';
    Result := Result + S;
  end;

begin
  Result := '';
  Part(string(G.Country));
  if not SameText(string(G.Region), string(G.City)) then Part(string(G.Region));
  Part(string(G.City));
end;

{ A lookup of IP on a thread of its own, unless the address is local, its lookup runs already or
  failed a short while ago, or enough of them are running. The script asks for a new address 60
  times a second until it has a place, so these limits are what keeps the server alive. }
procedure StartGeoLookup(const IP: string);
var
  k: Integer;
  T: QWord;
begin
  { [Geo] Enabled = 0: no address leaves the server, whichever command or join asks }
  if not Settings.GeoEnabled then Exit;
  if IsLocalAddress(IP) or ShuttingDown then Exit;
  { the game thread calls this at a join and once a minute: it asks again a minute later rather
    than wait (the searches that call it hold the lock already, and take it again at once) }
  if not GrabLock(GeoCritSec, 5) then Exit;
  try
    if ShuttingDown then Exit;
    if (GeoPending.IndexOf(IP) >= 0) or (GeoPending.Count >= Settings.GeoMaxLookups) then Exit;
    T := GetTickCount64;
    { the service refused or did not answer a moment ago }
    if T < GeoPauseUntil then Exit;
    { the oldest of the last GEO_PER_MINUTE lookups is less than a minute old }
    if (GeoAsked[GeoAskedNext] <> 0) and (T - GeoAsked[GeoAskedNext] < 60000) then Exit;
    k := GeoFailed.IndexOfName(IP);
    if (k >= 0) and (Int64(T div 1000) - StrToInt64Def(GeoFailed.ValueFromIndex[k], 0) < Settings.GeoRetrySeconds) then Exit;
    GeoPending.Add(IP);
    if Settings.Trace then TraceStep('geo lookup of ' + IP + ' started');
    try
      StartBackground(TGeoThread.Create(IP));
      GeoAsked[GeoAskedNext] := T;
      GeoAskedNext := (GeoAskedNext + 1) mod GEO_PER_MINUTE;
    except
      GeoPending.Delete(GeoPending.IndexOf(IP));
    end;
  finally
    LeaveCriticalSection(GeoCritSec);
  end;
end;

{ a lookup ended. Pause is how long no lookup may start: the seconds the service asked for, 0
  for none, -1 for the next step of the pause after a lookup that got no answer (the ones that
  fail while a pause runs were started before it: that is one failure). }
procedure GeoLookupDone(const IP: string; Found: Boolean; Pause: Integer);
var
  k: Integer;
  T: QWord;
begin
  EnterCriticalSection(GeoCritSec);
  try
    k := GeoPending.IndexOf(IP);
    if k >= 0 then GeoPending.Delete(k);
    k := GeoFailed.IndexOfName(IP);
    if k >= 0 then GeoFailed.Delete(k);
    T := GetTickCount64;
    if not Found then
    begin
      if GeoFailed.Count >= 1000 then GeoFailed.Delete(0);
      GeoFailed.Add(IP + '=' + IntToStr(T div 1000));
    end;
    if Pause >= 0 then
      GeoPauseStep := 0
    else if T >= GeoPauseUntil then
    begin
      Pause := Min(GEO_PAUSE_MAX, GEO_PAUSE_FIRST shl Min(GeoPauseStep, 5));
      Inc(GeoPauseStep);
    end;
    if (Pause > 0) and (T + QWord(Pause) * 1000 > GeoPauseUntil) then
      GeoPauseUntil := T + QWord(Pause) * 1000;
  finally
    LeaveCriticalSection(GeoCritSec);
  end;
end;

{ a header of the answer, '' when it has none }
function GeoHeader(Headers: TStrings; const Name: string): string;
var
  k, p: Integer;
begin
  Result := '';
  if Headers = nil then Exit;
  for k := 0 to Headers.Count - 1 do
  begin
    p := Pos(':', Headers[k]);
    if (p > 1) and SameText(Trim(Copy(Headers[k], 1, p - 1)), Name) then
    begin
      Result := Trim(Copy(Headers[k], p + 1, MaxInt));
      Exit;
    end;
  end;
end;

{ The limits of one lookup, checked at every read of the connection. TimeoutMs of the client holds
  for each read alone, so an answer that comes a byte at a time could keep the thread for hours,
  longer than the end of the library waits for it: the whole lookup ends after twice TimeoutMs (and
  the read running then), whatever the other side sends. }
type
  EGeoLimit = class(Exception);

  TGeoSocket = class(TSocketHandler)
  public
    Deadline: QWord;
    Got: Integer;
    function Recv(const Buffer; Count: Integer): Integer; override;
  end;

  TGeoClient = class(TFPHTTPClient)
  public
    Deadline: QWord;
    procedure GiveSocket(Sender: TObject; const UseSSL: Boolean; out AHandler: TSocketHandler);
  end;

function TGeoSocket.Recv(const Buffer; Count: Integer): Integer;
begin
  if GetTickCount64 > Deadline then raise EGeoLimit.Create('the answer took too long');
  Result := inherited Recv(Buffer, Count);
  if Result > 0 then
  begin
    Inc(Got, Result);
    if Got > GEO_ANSWER_MAX then raise EGeoLimit.Create('the answer is too big');
  end;
end;

procedure TGeoClient.GiveSocket(Sender: TObject; const UseSSL: Boolean; out AHandler: TSocketHandler);
begin
  { the plain one: the lookup never goes over TLS }
  AHandler := TGeoSocket.Create;
  TGeoSocket(AHandler).Deadline := Deadline;
end;

{ a pause the service asked for, kept within GEO_TTL_MAX }
function GeoTtl(Headers: TStrings): Integer;
begin
  Result := Min(GEO_TTL_MAX, Max(1, StrToIntDef(GeoHeader(Headers, 'X-Ttl'), GEO_PAUSE_FIRST)));
end;

constructor TGeoThread.Create(const TargetIP: string);
begin
  inherited Create(True);
  FIP := TargetIP;
end;

{ Where the value of the first key Name at or after From begins: past the colon and the white
  space JSON allows around it. 0 when there is none. Steam writes its answers with tabs, line
  breaks and a space after every colon ("steamid": "7656..."); ip-api.com writes them without. }
function JsonKeyEnd(const Body, Name: string; From: Integer): Integer;
var
  p, k, m, n: Integer;
  Pat: string;
begin
  Result := 0;
  Pat := '"' + Name + '"';
  m := Length(Pat);
  n := Length(Body);
  if From < 1 then From := 1;
  p := From;
  while p + m - 1 <= n do
  begin
    k := 0;
    while (k < m) and (Body[p + k] = Pat[k + 1]) do Inc(k);
    if k = m then
    begin
      { a key is followed by its colon; the same text as a value is not }
      k := p + m;
      while (k <= n) and (Body[k] in [' ', #9, #10, #13]) do Inc(k);
      if (k <= n) and (Body[k] = ':') then
      begin
        Inc(k);
        while (k <= n) and (Body[k] in [' ', #9, #10, #13]) do Inc(k);
        Exit(k);
      end;
    end;
    Inc(p);
  end;
end;

{ The text of one string field of the flat object ip-api.com answers with, as UTF-8 bytes, read byte
  by byte out of the body. No conversion of the run time library touches it: on a Linux server
  without a locale the letters outside ASCII would come out as "?" ("Poland, ?wilcza"). Def when the
  field is not there or is not a string. }
function JsonField(const Body, Name, Def: string): string;
var
  p, n: Integer;
  u: LongWord;
begin
  Result := Def;
  p := JsonKeyEnd(Body, Name, 1);
  if p = 0 then Exit;
  n := Length(Body);
  if (p > n) or (Body[p] <> '"') then Exit;
  Inc(p);
  Result := '';
  while p <= n do
  begin
    if Body[p] = '"' then Exit;
    if (Body[p] = '\') and (p < n) then
    begin
      Inc(p);
      case Body[p] of
        'u':
          if p + 4 <= n then
          begin
            u := StrToIntDef('$' + Copy(Body, p + 1, 4), 63);
            Inc(p, 4);
            { half of a pair beyond U+FFFF: no letter of a place }
            if (u >= $D800) and (u <= $DFFF) then u := 63;
            if u < $80 then Result := Result + Chr(u)
            else if u < $800 then Result := Result + Chr($C0 or (u shr 6)) + Chr($80 or (u and $3F))
            else Result := Result + Chr($E0 or (u shr 12)) + Chr($80 or ((u shr 6) and $3F)) + Chr($80 or (u and $3F));
          end;
        'n', 'r', 't', 'b', 'f': Result := Result + ' ';
      else
        Result := Result + Body[p];
      end;
    end
    else
      Result := Result + Body[p];
    Inc(p);
  end;
  { no closing quote: a broken answer }
  Result := Def;
end;

{ Part holds the key Key with the string Value, white space around the colon or not }
function JsonHasPair(const Part, Key, Value: string): Boolean;
var
  p: Integer;
begin
  Result := False;
  p := 1;
  repeat
    p := JsonKeyEnd(Part, Key, p);
    if p = 0 then Exit;
    if Copy(Part, p, Length(Value) + 2) = '"' + Value + '"' then Exit(True);
  until False;
end;

{ The object of a JSON answer that holds "Key":"Value" and no other object, as raw bytes: the
  entry of one player in the answer of Steam. Strings are skipped whole, so a brace in a name
  does not count. '' when there is none. }
function JsonObjectWith(const Body, Key, Value: string): string;
var
  p, n, Depth: Integer;
  InStr: Boolean;
  Starts: array of Integer;
  Part: string;
begin
  Result := '';
  n := Length(Body);
  Depth := 0;
  InStr := False;
  SetLength(Starts, 0);
  p := 1;
  while p <= n do
  begin
    if InStr then
    begin
      if Body[p] = '\' then Inc(p)
      else if Body[p] = '"' then InStr := False;
    end
    else if Body[p] = '"' then InStr := True
    else if Body[p] = '{' then
    begin
      Inc(Depth);
      SetLength(Starts, Depth);
      Starts[Depth - 1] := p;
    end
    else if (Body[p] = '}') and (Depth > 0) then
    begin
      Part := Copy(Body, Starts[Depth - 1], p - Starts[Depth - 1] + 1);
      Dec(Depth);
      { not by the exact text "steamid":"...": Steam writes a space behind the colon }
      if JsonHasPair(Part, Key, Value) then
      begin
        Result := Part;
        Exit;
      end;
    end;
    Inc(p);
  end;
end;

procedure TGeoThread.Execute;
var
  Client: TGeoClient;
  Response: string;
  Body: TMemoryStream;
  JData: TJSONData;
  JObj: TJSONObject;
  Idx, Pause: Integer;
  Found: Boolean;
begin
  GuardWorkerThread;
  Found := False;
  Pause := 0;
  { whatever happens, the thread has to report that it is gone: Cleanup counts on it }
  try
  Client := TGeoClient.Create(nil);
  Client.ConnectTimeout := Settings.GeoTimeoutMs;
  Client.IOTimeout := Settings.GeoTimeoutMs;
  Client.Deadline := GetTickCount64 + 2 * QWord(Settings.GeoTimeoutMs);
  Client.OnGetSocketHandler := @Client.GiveSocket;
  try
    try
      { the bytes of the body as they came over the wire }
      Body := TMemoryStream.Create;
      try
        Client.Get('http://ip-api.com/json/' + FIP + '?fields=20181819', Body);
        Response := '';
        SetLength(Response, Body.Size);
        if Body.Size > 0 then Move(Body.Memory^, Response[1], Body.Size);
      finally
        Body.Free;
      end;
      { the last question of the service's minute: the next lookup waits for the next one }
      if GeoHeader(Client.ResponseHeaders, 'X-Rl') = '0' then
        Pause := GeoTtl(Client.ResponseHeaders);

      JData := GetJSON(AsUtf8(Response));
      try
        { an answer that is not an object, or has no status, is no place }
        if (JData is TJSONObject) and (TJSONObject(JData).Get('status', '') = 'success') then
        begin
          JObj := TJSONObject(JData);

          EnterCriticalSection(GeoCritSec);
          try
            Idx := FindGeoIndex(FIP);
            if Idx = -1 then begin
              Idx := GeoCount;
              Inc(GeoCount);
              if GeoCount > Length(GeoCache) then
                SetLength(GeoCache, GeoCount * 2 + 50);
              InitGeoEntry(GeoCache[Idx], FIP);
              IndexAdd(GeoIndex, FIP, Idx);
            end;

            with GeoCache[Idx] do begin
              SetGeoString(Continent, JsonField(Response, 'continent', 'UNK'));
              SetGeoString(ContinentCode, JsonField(Response, 'continentCode', 'UNK'));

              SetGeoString(Country, JsonField(Response, 'country', 'Unknown'));
              SetGeoString(CountryCode, JsonField(Response, 'countryCode', '??'));
              SetGeoString(Region, JsonField(Response, 'regionName', 'Unknown'));
              SetGeoString(City, JsonField(Response, 'city', 'Unknown'));
              if Settings.Trace then
                TraceStep('geo answer for ' + FIP + ': city ' + TraceBytes(JsonField(Response, 'city', '')) +
                  ' (fpjson: ' + TraceBytes(Utf8Bytes(JObj.Get('city', ''))) + '), kept as ' + TraceBytes(string(City)));
              SetGeoString(Zip, JsonField(Response, 'zip', ''));

              SetGeoString(ISP, JsonField(Response, 'isp', 'Unknown'));
              SetGeoString(ReverseDNS, JsonField(Response, 'reverse', ''));
              SetGeoString(Timezone, JsonField(Response, 'timezone', ''));

              if JObj.Get('mobile', False) then IsMobile := 1 else IsMobile := 0;
              if JObj.Get('proxy', False) then IsProxy := 1 else IsProxy := 0;
              if JObj.Get('hosting', False) then IsHosting := 1 else IsHosting := 0;

              LastUpdated := Now;
              Found := True;
            end;
            { Engine = mysql: the other servers get the place at the next exchange (once, however
              often it was located meanwhile) }
            if SharedOn and (SharedGeoNew <> nil) and (SharedGeoNew.IndexOf(FIP) < 0) then
              SharedGeoNew.Add(FIP);
          finally
            LeaveCriticalSection(GeoCritSec);
          end;
        end;
      finally
        JData.Free;
      end;
    except
      { refused for asking too often (429: as long as it says), or no answer at all: every
        lookup waits, longer after every failure in a row }
      if Settings.Trace then
        if ExceptObject is Exception then
          TraceStep('geo lookup of ' + FIP + ' failed (HTTP ' + IntToStr(Client.ResponseStatusCode) + '): ' +
            Exception(ExceptObject).Message);
      if Client.ResponseStatusCode = 429 then
        Pause := GeoTtl(Client.ResponseHeaders)
      else
        Pause := -1;
    end;
  finally
    Client.Free;
  end;
  finally
    GeoLookupDone(FIP, Found, Pause);
  end;
end;

{ A date read from a file, a journal or another server that is no date at all - not a number,
  infinite, before 1899 or after the year 9999 - is taken as "never". The bits are looked at
  first: the FPU raises an exception for comparing a NaN, and one at a join (on the game
  thread) unloaded the script. }
procedure SaneDate(var D: Double);
begin
  if ((PQWord(@D)^ shr 52) and $7FF) = $7FF then D := 0
  else if (D < 0) or (D > 2958465) then D := 0;
end;

{ every date of a profile; the caller owns the record }
procedure SaneProfile(var P: TProfileData);

  procedure List(var Arr: TBinaryOtherDataArray);
  var
    k: Integer;
  begin
    for k := 0 to High(Arr) do
    begin
      SaneDate(Arr[k].FirstUsedDate);
      SaneDate(Arr[k].LastUsedDate);
    end;
  end;

var
  k: Integer;
begin
  SaneDate(P.Profile.RegisterTime);
  SaneDate(P.Profile.LastPlayedTime);
  List(P.OtherNames);
  List(P.OtherSteams);
  List(P.OtherHWIDs);
  List(P.OtherIPs);
  for k := 0 to High(P.Visits) do
  begin
    SaneDate(P.Visits[k].Started);
    if P.Visits[k].Seconds < 0 then P.Visits[k].Seconds := 0;
  end;
  SaneDate(P.Steam.Created);
  SaneDate(P.Steam.Fetched);
end;

function GetOtherDataString(const Data: TBinaryOtherData): string;
begin
  Result := Copy(Data.DataString, 1, Data.DataLen);
end;

procedure SetOtherDataString(var Data: TBinaryOtherData; const Value: string);
begin
  PutText(Data.DataString, Data.DataLen, MAX_STRING_LEN, Value);
end;

{ With Trace = 1 every step of the library is appended to logs/antifake/trace.log, one line at
  a time and closed again, so the file is complete even if the server has to be killed. }
var
  TraceCS: TRTLCriticalSection;
  TraceReady: Boolean = False;

procedure TraceStep(const Step: string);
var
  F: TextFile;
begin
  if not Settings.Trace then Exit;
  if not TraceReady then Exit;
  EnterCriticalSection(TraceCS);
  try
    AssignFile(F, LOG_DIR + DirectorySeparator + 'trace.log');
    try
      ForceDirectories(LOG_DIR);
      if FileExists(LOG_DIR + DirectorySeparator + 'trace.log') then Append(F) else Rewrite(F);
      { the HWID of a player comes from the client unfiltered: no control characters (LogSafe) }
      WriteLn(F, FormatDateTime('hh:nn:ss.zzz', Now), '  ', LogSafe(Step));
      CloseFile(F);
    except
    end;
  finally
    LeaveCriticalSection(TraceCS);
  end;
end;
