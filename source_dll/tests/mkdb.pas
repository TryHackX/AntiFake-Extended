program mkdb;

{ A made-up database file of AntiFake for the tests that start from one: 600 accounts of nobody - names
  Synth0001..., Steam ids S5000xxxx for two of three, computers, addresses of 10.0.0.0/8 and
  192.0.2.0/24, play time, a visit each, and three decisions of an admin - written by the library
  itself (Engine = local), so no test needs the file of a real server.
    mkdb <antifake library> <file to write>
  Built with FPC 3.2.2 (i386) from source_dll (tests/run_all.py does it):
    fpc -Mobjfpc -Sh -O2 -Fu. -FUbuild/test -FEbuild/test tests/mkdb.pas }

{$mode objfpc}{$H+}

uses
  {$IFDEF UNIX}cthreads,{$ENDIF}
  SysUtils, Classes, dynlibs;

type
  TLoadIni = function(Path: PChar): Boolean; cdecl;
  TPathProc = procedure(Path: PChar); cdecl;
  TFlag = function: Boolean; cdecl;
  TLogin = function(Name, Steam, Hwid, IP: PChar; IncLogin: Boolean): LongInt; cdecl;
  TAddTime = procedure(Index, Played, Spec: LongInt); cdecl;
  TVisitNote = procedure(Index: LongInt; Name, Hwid, IP: PChar; Secs: LongInt); cdecl;
  TSetVerdict = function(A, B, Verdict: LongInt; By: PChar): Boolean; cdecl;
  TCount = function: LongInt; cdecl;
  TPlain = procedure; cdecl;

var
  Lib: TLibHandle;
  LoadIni: TLoadIni;
  StartLoad, StartSave: TPathProc;
  LoadDone, SaveBusy: TFlag;
  Login: TLogin;
  AddTime: TAddTime;
  VisitNote: TVisitNote;
  SetVerdict: TSetVerdict;
  Count: TCount;
  Cleanup: TPlain;
  Db, Ini, Name, Steam, Hwid, IP: string;
  L: TStringList;
  k, Idx, T: LongInt;

function Bind(const N: string): Pointer;
begin
  Result := GetProcedureAddress(Lib, N);
  if Result = nil then begin WriteLn('the library has no ', N); Halt(1); end;
end;

begin
  if ParamCount < 2 then begin WriteLn('Usage: mkdb <antifake library> <file to write>'); Halt(2); end;
  Db := ExpandFileName(ParamStr(2));
  if FileExists(Db) then begin WriteLn(Db, ' is there already'); Halt(1); end;
  Lib := LoadLibrary(ExpandFileName(ParamStr(1)));
  if Lib = NilHandle then begin WriteLn('no library ', ParamStr(1)); Halt(1); end;
  LoadIni := TLoadIni(Bind('Load_Settings'));
  StartLoad := TPathProc(Bind('Start_Load_Binary'));
  StartSave := TPathProc(Bind('Start_Save_Binary'));
  LoadDone := TFlag(Bind('Is_Load_Complete'));
  SaveBusy := TFlag(Bind('Is_Save_In_Progress'));
  Login := TLogin(Bind('Login_Player'));
  AddTime := TAddTime(Bind('Add_Profile_Time'));
  VisitNote := TVisitNote(Bind('Visit_Note'));
  SetVerdict := TSetVerdict(Bind('Set_Multi_Verdict'));
  Count := TCount(Bind('Get_Profile_Count'));
  Cleanup := TPlain(Bind('Cleanup'));
  Ini := ChangeFileExt(Db, '.ini');
  L := TStringList.Create;
  try
    L.Add('DatabaseFile = ' + Db);
    L.Add('Engine = local');
    L.Add('JournalSeconds = 0');
    L.Add('Enabled = 0');
    L.SaveToFile(Ini);
  finally L.Free; end;
  LoadIni(PChar(Ini));
  StartLoad(PChar(Db));
  T := 0;
  while (T < 600) and not LoadDone() do begin Sleep(20); Inc(T); end;
  for k := 1 to 600 do
  begin
    Name := Format('Synth%.4d', [k]);
    if k mod 3 <> 0 then Steam := Format('S5000%.4d', [k]) else Steam := '';
    Hwid := Format('%.8X%.8X', [k * 7919, k * 104729]);
    if k mod 4 = 0 then IP := Format('192.0.2.%d', [k mod 250 + 1])
    else IP := Format('10.%d.%d.%d', [k div 200 + 1, k mod 200, k mod 7 + 1]);
    Idx := Login(PChar(Name), PChar(Steam), PChar(Hwid), PChar(IP), True);
    if Idx < 0 then begin WriteLn('a login failed at ', k); Halt(1); end;
    AddTime(Idx, 60 * (k mod 50 + 1), 5 * (k mod 3));
    VisitNote(Idx, PChar(Name), PChar(Hwid), PChar(IP), 60 * (k mod 50 + 1));
  end;
  SetVerdict(0, 1, 1, PChar('mkdb'));
  SetVerdict(2, 3, 2, PChar('mkdb'));
  SetVerdict(4, 5, 3, PChar('mkdb'));
  StartSave(PChar(Db));
  Sleep(100);
  T := 0;
  while (T < 600) and SaveBusy() do begin Sleep(20); Inc(T); end;
  WriteLn(Format('%d accounts written to %s', [Count(), Db]));
  Cleanup();
  FreeLibrary(Lib);
  DeleteFile(Ini);
  DeleteFile(Db + '.bak');
  DeleteFile(Db + '.jrn');
  DeleteFile(ChangeFileExt(Db, '.shared'));
end.
