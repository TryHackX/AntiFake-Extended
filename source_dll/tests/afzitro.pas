library afzitro;

{ The functions of the ZitroStats library AntiFake asks for the commands of the website and for the rights by a SteamID,
  for afwebcmd: the accounts and the rights are made up. run_all.py puts it beside the test as zitrostats_dll.dll (or .so).

  Built from the library folder (source_dll) with FPC 3.2.2:
    fpc -Mobjfpc -Sh -O2 -FUbuild/test -FEbuild/test tests/afzitro.pas }

{$mode objfpc}{$H+}

function ZS_API_Account_Copy(Id: LongInt; Buf: PChar; Size: LongInt): LongInt; cdecl;
var
  S: AnsiString;
begin
  case Id of
    { an account without Steam; a Steam account; one that never played here; one without Steam of the computer of the
      Steam account }
    11: S := 'Anna' + #9 + '' + #9 + 'HWWEB00000000002';
    12: S := 'Basia' + #9 + 'S7000002' + #9 + 'HWWEB00000000001';
    13: S := 'Celina' + #9 + '' + #9 + 'HWWEB00000000009';
    14: S := 'Dorota' + #9 + '' + #9 + 'HWWEB00000000001';
  else
    S := '';
  end;
  Result := 0;
  if (Buf = nil) or (Size <= Length(S)) then Exit;
  if S <> '' then Move(S[1], Buf^, Length(S));
  Buf[Length(S)] := #0;
  Result := Length(S);
end;

{ slot 5 has two commands of the admins by their SteamID, slot 6 the one of the database }
function ZS_API_Staff_May(Slot: LongInt; Cmd: PChar): LongInt; cdecl;
var
  C: AnsiString;
begin
  C := AnsiString(Cmd);
  Result := Ord(((Slot = 5) and ((C = 'searchall') or (C = 'multi'))) or ((Slot = 6) and (C = 'storage')));
end;

exports
  ZS_API_Account_Copy, ZS_API_Staff_May;

begin
end.
