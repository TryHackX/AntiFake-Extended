{ ---------------------------------------------------------------------------------------
  AntiFake Extended - the end: every thread is waited for, then the library may go.
  --------------------------------------------------------------------------------------- }

const
  { how long the end of the server waits for each kind of thread. A thread that is not done by
    then is left running and named in the log: a server that never stops is worse. }
  SEARCH_STOP_MS = 10000;   { every search together; they look at Terminated as they go }
  LOAD_STOP_MS = 20000;     { the reading looks at Terminated, and MySQL is cut before }
  SAVE_STOP_MS = 60000;     { a full write is the data: it gets the longest }
  SAVE_ABORT_MS = 10000;    { a write told to stop keeps the old file and ends at once }

  GET_MODULE_HANDLE_EX_FLAG_PIN = 1;
  GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS = 4;
{$IFNDEF WINDOWS}
  RTLD_NOW_FLAG = 2;
  RTLD_NODELETE_FLAG = $1000;
{$ENDIF}

var
  { the script has called Cleanup: the unload of the library does not do it again }
  CleanupCalled: Boolean = False;
  LibraryPinned: Boolean = False;

{$IFDEF WINDOWS}
function AfGetModuleHandleEx(Flags: LongWord; Addr: Pointer; out Module: THandle): LongBool; stdcall;
  external 'kernel32.dll' name 'GetModuleHandleExW';
{$ELSE}
type
  TAfDlInfo = record
    dli_fname: PAnsiChar;
    dli_fbase: Pointer;
    dli_sname: PAnsiChar;
    dli_saddr: Pointer;
  end;

function af_dladdr(Addr: Pointer; var Info: TAfDlInfo): LongInt; cdecl; external 'dl' name 'dladdr';
function af_dlopen(Name: PAnsiChar; Flags: LongInt): Pointer; cdecl; external 'dl' name 'dlopen';
{$ENDIF}

{ Keeps the library in the process for good: the server unloads it after the script has
  stopped, and a thread of it that is still running would then run on in code that is gone and
  bring the server down. BasicExtended and ZitroStats do the same from the start; AntiFake only
  when a thread is left over. The address is that of a variable of the library: the name of this
  function means its result in here, which lies on the stack. }
function PinLibrary: Boolean;
{$IFDEF WINDOWS}
var
  H: THandle;
begin
  H := 0;
  if not LibraryPinned then
    LibraryPinned := AfGetModuleHandleEx(GET_MODULE_HANDLE_EX_FLAG_PIN or GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
      @LibraryPinned, H);
  Result := LibraryPinned;
end;
{$ELSE}
var
  Info: TAfDlInfo;
begin
  if not LibraryPinned then
  begin
    FillChar(Info, SizeOf(Info), 0);
    if (af_dladdr(@LibraryPinned, Info) <> 0) and (Info.dli_fname <> nil) then
      LibraryPinned := af_dlopen(Info.dli_fname, RTLD_NOW_FLAG or RTLD_NODELETE_FLAG) <> nil;
  end;
  Result := LibraryPinned;
end;
{$ENDIF}

{ The script calls this when it stops (CleanupCalled); the unload of the library does not call
  it again. The order matters: no new search may start (ShuttingDown), the connections to MySQL
  are cut so nothing waits for a database, the searches are told to stop, then every background
  thread - the commands first among them, which may still be starting a search - is waited for,
  and the searches are collected last. Every wait has an end, and one step that fails does not
  stop the others. A thread that still runs at the end keeps the library loaded (pinned): the
  server unloads it right after, and that must not happen under a running thread. }
procedure Cleanup(); cdecl;
var
  i, Left: Integer;
  T: TThread;
  Deadline: QWord;
  Again: Boolean;

  { the full write that runs, to its end; one that does not end in time is told to stop, and
    it leaves the old file as it was }
  procedure WaitForSave;
  begin
    if SaveThread = nil then Exit;
    if not ThreadEnded(SaveThread, SAVE_STOP_MS) then
    begin
      LogEvent('the full write did not end in time and was told to stop; the file that was there is kept');
      SaveThread.Terminate;
      ThreadEnded(SaveThread, SAVE_ABORT_MS);
    end;
    if ThreadGone(SaveThread) then
    begin
      { past its last line: waited for before it is freed, like every thread here }
      SaveThread.WaitFor;
      FreeAndNil(SaveThread);
    end
    else
      LogEvent('the full write did not stop and was left running');
  end;

begin
  CleanupCalled := True;
  { Engine = mysql: the last exchange, while the connections are still there }
  try SharedStop; except ExportFailed('Cleanup (the last exchange)'); end;
  ShuttingDown := True;
  try
    AbortMysqlConnections;
    for i := 1 to MAX_SLOTS do
    begin
      EnterCriticalSection(Contexts[i].Lock);
      try
        if Contexts[i].Thread <> nil then Contexts[i].Thread.Terminate;
      finally LeaveCriticalSection(Contexts[i].Lock); end;
    end;
    if LoadThread <> nil then LoadThread.Terminate;
    WaitBackground(40000);
  except
    ExportFailed('Cleanup (the threads in the background)');
  end;
  try
    Deadline := GetTickCount64 + SEARCH_STOP_MS;
    for i := 1 to MAX_SLOTS do begin
      { the thread is taken out under the lock and waited for without it: the finishing thread
        needs that same lock to write its result }
      EnterCriticalSection(Contexts[i].Lock);
      T := Contexts[i].Thread;
      Contexts[i].Thread := nil;
      LeaveCriticalSection(Contexts[i].Lock);
      if T <> nil then begin
        T.Terminate;
        if ThreadEnded(T, Int64(Deadline) - Int64(GetTickCount64)) then
          T.Free
        else
        begin
          LogEvent('the search of slot ' + IntToStr(i) + ' did not stop in time and was left running');
          { kept, so the end below knows it still runs (no new search can take the slot now) }
          EnterCriticalSection(Contexts[i].Lock);
          Contexts[i].Thread := TSearchThread(T);
          LeaveCriticalSection(Contexts[i].Lock);
        end;
      end;
    end;
  except
    ExportFailed('Cleanup (the searches)');
  end;
  try
    if LoadThread <> nil then
    begin
      LoadThread.Terminate;
      if ThreadEnded(LoadThread, LOAD_STOP_MS) then
        FreeAndNil(LoadThread)
      else
        LogEvent('the reading of the database did not stop in time and was left running');
    end;
  except
    ExportFailed('Cleanup (the reading)');
  end;
  { a load that ended while the server stopped may have started an exchange }
  try SharedStop; except ExportFailed('Cleanup (the last exchange)'); end;
  try
    WaitForSave;
    { What that write missed is written once more, or it would be lost with the server: the script
      asks for it whenever a write runs at the end (Journal_Final is False then), and there is no
      later round of the journal to take it any more. }
    if (SaveThread = nil) and LoadComplete and not LoadError then
    begin
      Again := SaveAgain;
      { an append to the journal failed since the last full write - Journal_Final's own among
        them, which nobody waited for: the journal misses changes, the file has to take them }
      if not Again then
      begin
        EnterCriticalSection(JournalCS);
        try Again := JournalWriteFailed; finally LeaveCriticalSection(JournalCS); end;
        if Again then LogEvent('the journal could not take every change; the whole database is written instead');
      end;
      SaveAgain := False;
      if SaveAgainPath = '' then SaveAgainPath := CurrentDbPath;
      if Again and (SaveAgainPath <> '') then
        if StartSave(SaveAgainPath, 0, 0) then WaitForSave;
    end;
  except
    ExportFailed('Cleanup (the full write)');
  end;
  { a search may have asked for a location on its way out }
  Left := 0;
  try Left := WaitBackground(3 * Settings.GeoTimeoutMs); except end;
  { What still runs now would run on in a library the server unloads in a moment: the unload
    waits for nothing, and the code is gone under the thread. Whatever has ended since is
    collected; for the rest the library stays in the process until the server ends. }
  try
    for i := 1 to MAX_SLOTS do
    begin
      EnterCriticalSection(Contexts[i].Lock);
      T := Contexts[i].Thread;
      LeaveCriticalSection(Contexts[i].Lock);
      if T = nil then Continue;
      if ThreadEnded(T, 0) then
      begin
        EnterCriticalSection(Contexts[i].Lock);
        Contexts[i].Thread := nil;
        LeaveCriticalSection(Contexts[i].Lock);
        T.Free;
      end
      else
        Inc(Left);
    end;
    if LoadThread <> nil then
      if ThreadEnded(LoadThread, 0) then FreeAndNil(LoadThread) else Inc(Left);
    if SaveThread <> nil then
      if ThreadEnded(SaveThread, 0) then FreeAndNil(SaveThread) else Inc(Left);
    if SharedThread <> nil then
      if ThreadEnded(SharedThread, 0) then FreeAndNil(SharedThread) else Inc(Left);
    if Left > 0 then
    begin
      if PinLibrary then
        LogEvent(IntToStr(Left) + ' thread(s) of AntiFake were still running when the script stopped: ' +
          'the library stays loaded so they cannot bring the server down, and AntiFake works again ' +
          'after a restart of the server')
      else
        LogEvent(IntToStr(Left) + ' thread(s) of AntiFake were still running when the script stopped, ' +
          'and the library could not be kept loaded: restart the server');
    end;
  except
    ExportFailed('Cleanup (the threads left running)');
  end;
  try LogFlush; except end;
end;

{ What the unload of the library may still do. It runs under the lock of the system's loader:
  a thread that ends needs that lock to end, so a wait for one there never returns. Nothing is
  waited for here; the script's Cleanup did the waiting, and a library with a thread left over
  was pinned by it and stays until the process ends (when every thread has been ended already).
  Without a Cleanup of the script (a test program that just ends) the threads are only told to
  stop. }
procedure CleanupAtUnload;
var
  i: Integer;
begin
  if CleanupCalled then Exit;
  ShuttingDown := True;
  try
    for i := 1 to MAX_SLOTS do
      if Contexts[i].Thread <> nil then Contexts[i].Thread.Terminate;
    if LoadThread <> nil then LoadThread.Terminate;
    if SaveThread <> nil then SaveThread.Terminate;
  except
  end;
  try LogFlush; except end;
end;
