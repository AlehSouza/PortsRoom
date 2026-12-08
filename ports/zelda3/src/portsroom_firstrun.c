// PortsRoom: first launch of the public Windows .exe.
//
// The public executable carries no game data. When zelda3_assets.dat is missing, it asks the
// player for their own ROM, runs the embedded extractor (assets/portsroom_extract.py frozen with
// PyInstaller, code only) and writes zelda3_assets.dat next to the game. No Python install needed.
#if defined(_WIN32) && defined(PORTSROOM_EMBED_EXTRACTOR)

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <wchar.h>
#include "portsroom_firstrun.h"

extern const unsigned char portsroom_extractor[], portsroom_extractor_end[];

static const wchar_t kTitle[] = L"The Legend of Zelda: A Link to the Past";

static bool WriteExtractor(const wchar_t *path) {
  HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (h == INVALID_HANDLE_VALUE)
    return false;
  DWORD size = (DWORD)(portsroom_extractor_end - portsroom_extractor), written = 0;
  BOOL ok = WriteFile(h, portsroom_extractor, size, &written, NULL);
  CloseHandle(h);
  return ok && written == size;
}

static void ReadErrorFile(const wchar_t *path, wchar_t *out, size_t out_len) {
  out[0] = 0;
  FILE *f = _wfopen(path, L"rb");
  if (!f)
    return;
  char buf[2048];
  size_t n = fread(buf, 1, sizeof(buf) - 1, f);
  fclose(f);
  buf[n] = 0;
  MultiByteToWideChar(CP_UTF8, 0, buf, -1, out, (int)out_len);
  out[out_len - 1] = 0;
}

// Runs the extractor on |rom|. Returns true when zelda3_assets.dat was created.
static bool RunExtractor(const wchar_t *rom) {
  wchar_t temp[MAX_PATH], dir[MAX_PATH + 32], exe[MAX_PATH + 64], err[MAX_PATH + 64];
  wchar_t out[MAX_PATH + 32], cwd[MAX_PATH];
  if (!GetTempPathW(MAX_PATH, temp) || !GetCurrentDirectoryW(MAX_PATH, cwd))
    return false;
  _snwprintf(dir, MAX_PATH + 32, L"%lsPortsRoom", temp);
  CreateDirectoryW(dir, NULL);
  _snwprintf(exe, MAX_PATH + 64, L"%ls\\portsroom_extract_%lu.exe", dir, GetCurrentProcessId());
  _snwprintf(err, MAX_PATH + 64, L"%ls\\erro_%lu.txt", dir, GetCurrentProcessId());
  _snwprintf(out, MAX_PATH + 32, L"%ls\\zelda3_assets.dat", cwd);
  DeleteFileW(err);

  if (!WriteExtractor(exe)) {
    MessageBoxW(NULL, L"Não consegui preparar o extrator na pasta temporária do Windows.", kTitle, MB_ICONERROR);
    return false;
  }

  size_t cmd_len = wcslen(exe) + wcslen(rom) + wcslen(out) + wcslen(err) + 16;
  wchar_t *cmd = (wchar_t *)calloc(cmd_len, sizeof(wchar_t));
  _snwprintf(cmd, cmd_len, L"\"%ls\" \"%ls\" \"%ls\" \"%ls\"", exe, rom, out, err);

  STARTUPINFOW si = { sizeof(si) };
  si.dwFlags = STARTF_USESHOWWINDOW;
  si.wShowWindow = SW_SHOWMINNOACTIVE;
  PROCESS_INFORMATION pi;
  DWORD code = 1;
  // Small "please wait" window while the extractor runs (it takes a few seconds).
  HWND wait = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"STATIC",
      L"\r\nPreparando o jogo a partir da sua ROM...\r\nIsso leva alguns segundos.",
      WS_POPUP | WS_BORDER | WS_VISIBLE | SS_CENTER,
      (GetSystemMetrics(SM_CXSCREEN) - 420) / 2, (GetSystemMetrics(SM_CYSCREEN) - 90) / 2,
      420, 90, NULL, NULL, GetModuleHandleW(NULL), NULL);
  if (wait) {
    SendMessageW(wait, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    UpdateWindow(wait);
  }
  bool started = CreateProcessW(exe, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, cwd, &si, &pi);
  if (started) {
    // Keep the "please wait" window painted while waiting.
    for (;;) {
      DWORD r = MsgWaitForMultipleObjects(1, &pi.hProcess, FALSE, INFINITE, QS_ALLINPUT);
      if (r == WAIT_OBJECT_0)
        break;
      MSG msg;
      while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
      }
    }
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
  }
  if (wait)
    DestroyWindow(wait);
  free(cmd);
  DeleteFileW(exe);

  if (!started) {
    MessageBoxW(NULL, L"Não consegui iniciar o extrator. Seu antivírus pode ter bloqueado o arquivo "
                L"temporário: libere o jogo no antivírus e tente de novo.", kTitle, MB_ICONERROR);
    return false;
  }
  if (code == 0 && GetFileAttributesW(out) != INVALID_FILE_ATTRIBUTES)
    return true;

  wchar_t detail[2048], msg[2600];
  ReadErrorFile(err, detail, 2048);
  DeleteFileW(err);
  _snwprintf(msg, 2600,
      L"Essa ROM não pôde ser usada.\n\n"
      L"Use a ROM de \"The Legend of Zelda: A Link to the Past\" de Super Nintendo: "
      L"a original americana (USA) ou a tradução brasileira \"A Lenda de Zelda (BR)\" da Kaptor-X/CBT.\n\n"
      L"Detalhe: %ls", detail[0] ? detail : L"(sem detalhes)");
  msg[2599] = 0;
  MessageBoxW(NULL, msg, kTitle, MB_ICONWARNING);
  return false;
}

// A ROM placed next to the game is used without asking.
static bool FindRomNextToGame(wchar_t *path, size_t len) {
  static const wchar_t *const kPatterns[] = { L"*.sfc", L"*.smc" };
  for (int i = 0; i < 2; i++) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(kPatterns[i], &fd);
    if (h != INVALID_HANDLE_VALUE) {
      FindClose(h);
      GetFullPathNameW(fd.cFileName, (DWORD)len, path, NULL);
      return true;
    }
  }
  return false;
}

static bool AskForRom(wchar_t *path, size_t len) {
  path[0] = 0;
  OPENFILENAMEW ofn = { sizeof(ofn) };
  ofn.lpstrTitle = L"Escolha a sua ROM de Zelda: A Link to the Past";
  ofn.lpstrFilter = L"ROM de Super Nintendo (*.sfc;*.smc)\0*.sfc;*.smc\0Todos os arquivos\0*.*\0";
  ofn.lpstrFile = path;
  ofn.nMaxFile = (DWORD)len;
  ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
  return GetOpenFileNameW(&ofn) != 0;
}

bool PortsRoom_BuildAssetsFromRom(void) {
  wchar_t rom[MAX_PATH * 2];
  if (FindRomNextToGame(rom, MAX_PATH * 2) && RunExtractor(rom))
    return true;

  if (MessageBoxW(NULL,
      L"Bem-vindo ao Port's Room!\n\n"
      L"Este jogo não vem com os dados do cartucho. Na primeira vez, escolha a sua ROM de "
      L"\"The Legend of Zelda: A Link to the Past\" (arquivo .sfc ou .smc).\n\n"
      L"Funciona com a ROM original americana (USA) ou com a tradução \"A Lenda de Zelda (BR)\".\n"
      L"Isso só é feito uma vez: depois o jogo abre direto.",
      kTitle, MB_OKCANCEL | MB_ICONINFORMATION) != IDOK)
    return false;

  while (AskForRom(rom, MAX_PATH * 2)) {
    if (RunExtractor(rom))
      return true;
  }
  return false;
}

#endif  // _WIN32 && PORTSROOM_EMBED_EXTRACTOR
