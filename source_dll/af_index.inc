{ ---------------------------------------------------------------------------------------
  AntiFake Extended - the lists of keys that find an account or a place in memory.
  --------------------------------------------------------------------------------------- }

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
