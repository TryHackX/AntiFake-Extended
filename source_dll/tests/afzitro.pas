library afzitro;

{ The one function of the ZitroStats library AntiFake asks for the commands of the website, for afwebcmd: the accounts it
  names are made up. run_all.py puts it beside the test as zitrostats_dll.dll (or .so).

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

exports
  ZS_API_Account_Copy;

begin
end.
