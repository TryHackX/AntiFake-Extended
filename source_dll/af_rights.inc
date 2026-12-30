{ ---------------------------------------------------------------------------------------
  AntiFake Extended - commands of the admins for people who are no admins of the server, by
  their SteamID.

  Who may use which comes from ZitroStats (7.32.0 and later: the people of its website's panel
  and [Rights] of its settings.ini), asked through its ZS_API_Staff_May, and from [Rights] of
  this settings.ini, for a server without it. It counts only for a SteamID Steam has confirmed
  in this visit: ZitroStats sees to that itself, for the list here the script says it
  (Steam_Confirmed).

  A command the player has then runs as an admin's: with every address in full, as it is made
  for the ones who look after the server. Everything here is for the game thread.
  --------------------------------------------------------------------------------------- }

const
  { "*" in a list does not mean these: the removal of an account and the database. A list has to name them }
  RIGHTS_NAMED = ' af_forget storage ';
  { no commands of the admins: the help and the pages go with the ones the player has }
  RIGHTS_NONE = ' help next prev page ';
  PLAYER_SLOTS = 32;

var
  { the SteamID Steam has confirmed on a slot, and the command by which the slot got its last list as an admin }
  ConfirmedSteam: array[1..PLAYER_SLOTS] of string;
  RightList: array[1..PLAYER_SLOTS] of string;

{ a SteamID in any of its forms - 7656..., S123, STEAM_0:y:z, [U:1:n], the address of a profile - as 7656...; '' = none }
function RightsSteam(const S: string): string;
var
  T: string;
  P: Integer;
  V: Int64;
begin
  T := Trim(S);
  P := Pos('/profiles/', LowerCase(T));
  if P > 0 then
  begin
    T := Copy(T, P + 10, Length(T));
    if Pos('/', T) > 0 then T := Copy(T, 1, Pos('/', T) - 1);
  end
  else if (Length(T) > 10) and (Length(T) < 21) and SameText(Copy(T, 1, 6), 'STEAM_') and (T[8] = ':') and
     ((T[9] = '0') or (T[9] = '1')) and (T[10] = ':') and TryStrToInt64(Copy(T, 11, Length(T)), V) and (V >= 0) then
    T := IntToStr(V * 2 + Ord(T[9]) - Ord('0'))
  else if (Length(T) > 6) and SameText(Copy(T, 1, 5), '[U:1:') and (T[Length(T)] = ']') then
    T := Copy(T, 6, Length(T) - 6);
  Result := SteamToId64(T);
end;

{ the words of a list, split at commas and spaces }
procedure RightsWords(const S: string; W: TStringList);
begin
  SplitWords(Trim(StringReplace(StringReplace(LowerCase(S), ',', ' ', [rfReplaceAll]), #9, ' ', [rfReplaceAll])), W);
end;

{ the first name of a row, as the library knows it }
function RowName(Row: Integer): string;
var
  P: Integer;
begin
  Result := COMMAND_HELP[Row].Names;
  P := Pos(' ', Result);
  if P > 0 then Result := Copy(Result, 1, P - 1);
end;

{ [Rights] here gives the player of the slot this row of COMMAND_HELP }
function OwnRight(Slot, Row: Integer): Boolean;

  function Gives(const People, Commands: string): Boolean;
  var
    W: TStringList;
    C: string;
    k: Integer;
  begin
    Result := False;
    if Trim(People) = '' then Exit;
    W := TStringList.Create;
    try
      RightsWords(People, W);
      for k := 0 to W.Count - 1 do Result := Result or (RightsSteam(W[k]) = ConfirmedSteam[Slot]);
      if not Result then Exit;
      Result := False;
      RightsWords(Commands, W);
      for k := 0 to W.Count - 1 do
      begin
        C := W[k];
        while (C <> '') and ((C[1] = '/') or (C[1] = '!')) do Delete(C, 1, 1);
        if C = '*' then Result := Result or (Pos(' ' + RowName(Row) + ' ', RIGHTS_NAMED) = 0)
        else if C <> '' then Result := Result or (HelpRow(InternalName(C)) = Row);
      end;
    finally W.Free; end;
  end;

begin
  Result := False;
  if ConfirmedSteam[Slot] = '' then Exit;
  Result := Gives(Settings.RightsAdmins, Settings.RightsAdminWords) or
    Gives(Settings.RightsModerators, Settings.RightsModeratorWords);
end;

{ ' searchall multi ': the commands of the admins the player of the slot may use; '' = none }
function RightsOf(Slot: Integer): string;
type
  TStaffMay = function(Slot: LongInt; Cmd: PChar): LongInt; cdecl;
var
  Path, Name: string;
  H: TLibHandle;
  F: TStaffMay;
  W: TStringList;
  k, n: Integer;
  Yes: Boolean;
begin
  Result := '';
  if (Slot < 1) or (Slot > PLAYER_SLOTS) then Exit;
  Path := ZitroLibraryPath;
  if (Path = '') and (ConfirmedSteam[Slot] = '') then Exit;
  F := nil;
  H := NilHandle;
  if Path <> '' then H := LoadLibrary(Path);
  W := TStringList.Create;
  try
    if H <> NilHandle then F := TStaffMay(GetProcedureAddress(H, 'ZS_API_Staff_May'));
    for k := 0 to High(COMMAND_HELP) do
    begin
      Name := RowName(k);
      if Pos(' ' + Name + ' ', RIGHTS_NONE) > 0 then Continue;
      Yes := OwnRight(Slot, k);
      if not Yes and Assigned(F) then
      begin
        { by any of its names, as they are typed }
        SplitWords(COMMAND_HELP[k].Names, W);
        for n := 0 to W.Count - 1 do
          if not Yes then Yes := F(Slot, PChar(TypedName(W[n]))) = 1;
      end;
      if Yes then Result := Result + ' ' + Name + ' ';
    end;
  finally
    W.Free;
    if H <> NilHandle then UnloadLibrary(H);
  end;
end;

{ this command, as it is typed, is one of Rights: its first name is there }
function RightsHave(const Rights, Typed: string): Boolean;
var
  C, Stem: string;
  Row: Integer;
begin
  C := LowerCase(Trim(Typed));
  if Pos(' ', C) > 0 then C := Copy(C, 1, Pos(' ', C) - 1);
  while (C <> '') and ((C[1] = '/') or (C[1] = '!')) do Delete(C, 1, 1);
  FormOf(C, Stem);
  Row := HelpRow(InternalName(Stem));
  Result := (Row >= 0) and (Pos(' ' + RowName(Row) + ' ', Rights) > 0);
end;

{ The player of the slot, no admin of the server, runs this command as one. The pages of a list go on as the
  list began, while the right for it is still there. }
function RunsByRight(Slot: Integer; const C, Rights: string): Boolean;
var
  Stem, Inner: string;
begin
  Result := False;
  if Rights = '' then Exit;
  FormOf(C, Stem);
  Inner := InternalName(Stem);
  if (Inner = 'help') or (Inner = 'antifake') then Result := True
  else if (Inner = 'next') or (Inner = 'prev') or (Inner = 'page') then
    Result := (RightList[Slot] <> '') and RightsHave(Rights, RightList[Slot])
  else Result := IsKnownCommand(Stem) and RightsHave(Rights, Stem);
end;

{ Steam has confirmed the player of the slot: their SteamID; '' = the slot is free again }
procedure Steam_Confirmed(Slot: Integer; Steam: PChar); cdecl;
begin
  try
    if (Slot < 1) or (Slot > PLAYER_SLOTS) then Exit;
    RightList[Slot] := '';
    ConfirmedSteam[Slot] := SteamToId64(string(Steam));
  except
    ExportFailed('Steam_Confirmed');
  end;
end;

{ A / command of a player who is no admin, on a server that does not listen to those of the players
  ([Commands] PlayerCommands = 0): whether the script hands it over. Cmd: its first word alone. }
function May_Run(Slot: Integer; Cmd: PChar): Boolean; cdecl;
var
  C: string;
begin
  Result := False;
  try
    C := LowerCase(Trim(string(Cmd)));
    { "/af search ..." is taken apart by Run_Command }
    if C = 'af' then C := 'af_help';
    if FormKnown(C) then Result := RunsByRight(Slot, C, RightsOf(Slot));
  except
    ExportFailed('May_Run');
    Result := False;
  end;
end;
