// RB4Recomp.exe: a small stand-in for the old game executable, which RB4Native.exe replaced in 0.1.4. Launchers up
// to 0.1.3 take an update only when its archive has a file of this name (updater.cpp), and their Play, install and
// add-on steps start it: it starts RB4Native.exe next to it with the same arguments, the same console handles (the
// installer's progress goes through them), and returns its exit code. Not shadPS4, and no part of the game.

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR arguments, int show) {
  (void)instance;
  (void)previous;
  (void)arguments;
  (void)show;
  static wchar_t path[32768];
  DWORD length = GetModuleFileNameW(NULL, path, 32768);
  wchar_t* slash = wcsrchr(path, L'\\');
  if (length == 0 || length >= 32768 || slash == NULL) return 1;
  slash[1] = L'\0';
  if (wcslen(path) + 14 >= 32768) return 1;
  wcscat_s(path, 32768, L"RB4Native.exe");

  // The arguments after this program's name (quoted or not), as they were given.
  const wchar_t* rest = GetCommandLineW();
  if (*rest == L'"') {
    ++rest;
    while (*rest && *rest != L'"') ++rest;
    if (*rest == L'"') ++rest;
  } else {
    while (*rest && *rest != L' ' && *rest != L'\t') ++rest;
  }
  static wchar_t command[32768 * 2];
  if (swprintf_s(command, 32768 * 2, L"\"%ls\"%ls", path, rest) < 0) return 1;

  STARTUPINFOW startup;
  ZeroMemory(&startup, sizeof(startup));
  startup.cb = sizeof(startup);
  startup.dwFlags = STARTF_USESTDHANDLES;
  startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
  startup.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
  startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
  PROCESS_INFORMATION process;
  if (!CreateProcessW(path, command, NULL, NULL, TRUE, 0, NULL, NULL, &startup, &process)) {
    MessageBoxW(NULL, L"RB4Native.exe is missing next to RB4Recomp.exe. Reinstall Rock Band 4 PC.", L"Rock Band 4",
                MB_OK | MB_ICONERROR);
    return 1;
  }
  WaitForSingleObject(process.hProcess, INFINITE);
  DWORD code = 1;
  GetExitCodeProcess(process.hProcess, &code);
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return (int)code;
}
