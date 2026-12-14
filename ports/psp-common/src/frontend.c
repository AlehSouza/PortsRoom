// PortsRoom: shared frontend for PlayStation Portable games ported with an embedded core.
// Each game passes its own settings through a header (-include game.h, see GAME_* below).
//
// One executable: a small SDL2 + OpenGL frontend and the PPSSPP core (libretro API, linked
// statically, OpenGL renderer) running the player's own UMD image inside it.
// - PortsRoom standard: the menu is the first screen (Jogar, Carregar estado, Controles, Volume,
//   Idioma do menu, Idioma do jogo, Resolução, Tela cheia, Sair). The core only boots on "Jogar",
//   so the game's intro starts there and the game language is the one picked in the menu.
// - Esc (or the gamepad Guide button) pauses and opens the same menu. The music keeps playing at
//   a lower volume (the game runs with no input behind the frozen picture and is put back exactly
//   where it was when the menu closes). F5/F9 save/load the state in game. F11 or Alt+Enter:
//   fullscreen.
// - The game's own saves (memory stick) live in saves/PSP/SAVEDATA next to the .exe.
// - Keys can be changed in "<GAME_TITLE>.ini" next to the .exe (key names as SDL writes them).
// - The UMD image (1-2 GB) is never inside the .exe: it is found next to the .exe (or one folder
//   down), or asked for once and remembered in the .ini.
// - The PPSSPP data files it needs (fonts, compat.ini, VFPU tables...) are inside the .exe and
//   unpacked into sistema/ next to it on the first start.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <SDL.h>
#include <SDL_opengl.h>
#include "libretro.h"
#include "font8x8_basic.h"
#include "font8x8_ext_latin.h"
#include "xz.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commdlg.h>
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#include <unistd.h>
#define MKDIR(p) mkdir(p, 0755)
#endif
#define LOG_STEP(s) fprintf(stderr, "[PortsRoom] %s\n", s)

// Per-game settings (from the game's game.h):
//   GAME_TITLE        window title, .ini name and dialog texts
//   GAME_DISC_IDS     UMD serials accepted, "|" separated, without the dash ("UCUS98737")
//   GAME_DISC_LABEL   the serial as printed on the box, for messages ("UCUS-98737")
//   GAME_MENU_SMALL / GAME_MENU_BIG   title lines of the start menu
//   GAME_MENU_BG1 / GAME_MENU_BG2    top and bottom colours of its background, 0xRRGGBB
//   GAME_LANGS / GAME_LANGS_CORE     languages the UMD has (shown / PPSSPP names), "|" separated
//   GAME_DEFAULT_KEYS                default keyboard, in the order of kInputIniKeys below
//   GAME_LABELS_PT / GAME_LABELS_EN  what the buttons do, Cross..Select (kCross..kSelect)
#ifndef GAME_TITLE
#error "Build with -include <game>/src/game.h"
#endif
#define INI_NAME GAME_TITLE ".ini"
#define SAVE_DIR "saves"
#define SYSTEM_DIR "sistema"
#define STATE_PATH SAVE_DIR "/estado-rapido.st"
#ifndef PORTSROOM_SISTEMA_VERSAO
#define PORTSROOM_SISTEMA_VERSAO "dev"
#endif

extern const unsigned char portsroom_sistema[], portsroom_sistema_end[];

// ---------------------------------------------------------------- settings

// PSP inputs, in the order of the ini. The stick is digital on the keyboard.
enum {
  kStickUp, kStickDown, kStickLeft, kStickRight, kWalk,
  kCross, kSquare, kCircle, kTriangle, kL, kR, kLR, kStart, kSelect,
  kDUp, kDDown, kDLeft, kDRight,
  kNumInputs
};
static const char *const kInputIniKeys[kNumInputs] = {
  "Analogico_Cima", "Analogico_Baixo", "Analogico_Esquerda", "Analogico_Direita", "Andar_Devagar",
  "X", "Quadrado", "Bola", "Triangulo", "L", "R", "L_e_R", "Start", "Select",
  "Direcional_Cima", "Direcional_Baixo", "Direcional_Esquerda", "Direcional_Direita",
};
static const SDL_Keycode kDefaultKeys[kNumInputs] = { GAME_DEFAULT_KEYS };

static const char *const kResolutions[] = { "960x544", "1440x816", "1920x1088" };
enum { kNumResolutions = 3, kDefaultResolution = 1 };

typedef struct Settings {
  int volume;     // 0..100
  int lang;       // menu language: 0 Português, 1 English
  int game_lang;  // index in GAME_LANGS
  int res;        // index in kResolutions
  bool fullscreen;
  SDL_Keycode keys[kNumInputs];
  char disc_path[1024];
} Settings;

static Settings g_cfg;
#define TR(pt, en) (g_cfg.lang ? (en) : (pt))

// The n-th entry of a "a|b|c" list (into buf); NULL past the end.
static const char *ListItem(const char *list, int n, char *buf, size_t size) {
  for (int i = 0; *list; i++) {
    size_t len = strcspn(list, "|");
    if (i == n) {
      snprintf(buf, size, "%.*s", (int)len, list);
      return buf;
    }
    list += len;
    if (*list == '|') list++;
  }
  return NULL;
}

static int ListCount(const char *list) {
  int n = 1;
  for (; *list; list++) n += *list == '|';
  return n;
}

static char *Trim(char *s) {
  while (*s == ' ' || *s == '\t') s++;
  char *e = s + strlen(s);
  while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) *--e = 0;
  return s;
}

static void LoadSettings(void) {
  g_cfg.volume = 80;
  g_cfg.fullscreen = false;
  g_cfg.res = kDefaultResolution;
  memcpy(g_cfg.keys, kDefaultKeys, sizeof(kDefaultKeys));
  g_cfg.disc_path[0] = 0;
  FILE *f = fopen(INI_NAME, "rb");
  if (!f)
    return;
  char line[1200];
  while (fgets(line, sizeof(line), f)) {
    char *s = Trim(line);
    if (*s == '#' || *s == ';' || *s == 0 || *s == '[')
      continue;
    char *eq = strchr(s, '=');
    if (!eq)
      continue;
    *eq = 0;
    char *key = Trim(s), *val = Trim(eq + 1);
    if (!strcmp(key, "Volume")) {
      int v = atoi(val);
      g_cfg.volume = v < 0 ? 0 : v > 100 ? 100 : v;
    } else if (!strcmp(key, "Idioma")) {
      g_cfg.lang = !strcmp(val, "en") || !strcmp(val, "English");
    } else if (!strcmp(key, "IdiomaDoJogo")) {
      char buf[64];
      for (int i = 0; ListItem(GAME_LANGS_CORE, i, buf, sizeof(buf)); i++)
        if (!strcmp(buf, val)) g_cfg.game_lang = i;
    } else if (!strcmp(key, "Resolucao")) {
      for (int i = 0; i < kNumResolutions; i++)
        if (!strcmp(kResolutions[i], val)) g_cfg.res = i;
    } else if (!strcmp(key, "TelaCheia")) {
      g_cfg.fullscreen = atoi(val) != 0;
    } else if (!strcmp(key, "Caminho")) {
      snprintf(g_cfg.disc_path, sizeof(g_cfg.disc_path), "%s", val);
    } else {
      for (int i = 0; i < kNumInputs; i++) {
        if (!strcmp(key, kInputIniKeys[i])) {
          SDL_Keycode k = SDL_GetKeyFromName(val);
          if (k != SDLK_UNKNOWN || !strcmp(val, "-"))
            g_cfg.keys[i] = k;
        }
      }
    }
  }
  fclose(f);
}

static void SaveSettings(void) {
  FILE *f = fopen(INI_NAME, "wb");
  if (!f)
    return;
  char gl[64];
  fprintf(f, "# " GAME_TITLE " (Port's Room)\r\n"
             "# Teclas: use os nomes que o SDL usa (ex.: W, Left Shift, Return, Up, Space, Keypad 5; - = nenhuma).\r\n"
             "# Resolucao interna: 960x544, 1440x816 ou 1920x1088.\r\n"
             "# IdiomaDoJogo: " GAME_LANGS_CORE "\r\n\r\n");
  fprintf(f, "[Geral]\r\nVolume = %d\r\nIdioma = %s\r\nIdiomaDoJogo = %s\r\nResolucao = %s\r\nTelaCheia = %d\r\n\r\n[Teclado]\r\n",
          g_cfg.volume, g_cfg.lang ? "en" : "pt", ListItem(GAME_LANGS_CORE, g_cfg.game_lang, gl, sizeof(gl)),
          kResolutions[g_cfg.res], g_cfg.fullscreen ? 1 : 0);
  for (int i = 0; i < kNumInputs; i++)
    fprintf(f, "%s = %s\r\n", kInputIniKeys[i], g_cfg.keys[i] == SDLK_UNKNOWN ? "-" : SDL_GetKeyName(g_cfg.keys[i]));
  if (g_cfg.disc_path[0])
    fprintf(f, "\r\n[UMD]\r\nCaminho = %s\r\n", g_cfg.disc_path);
  fclose(f);
}

static void ShowError(const char *msg) {
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, GAME_TITLE, msg, NULL);
}

// ---------------------------------------------------------------- PPSSPP data files

// The blob is an .xz of: repeated [u32 name length][name][u32 size][data] (little endian),
// made by tools/empacotar_sistema.py. Unpacked once per version into sistema/PPSSPP/.
static void MakeDirsFor(char *path) {
  for (char *p = path + 1; *p; p++) {
    if (*p == '/') {
      *p = 0;
      MKDIR(path);
      *p = '/';
    }
  }
}

static bool UnpackSystemFiles(void) {
  const char *stamp_path = SYSTEM_DIR "/PPSSPP/portsroom-versao.txt";
  char have[64] = "";
  FILE *f = fopen(stamp_path, "rb");
  if (f) {
    if (!fgets(have, sizeof(have), f)) have[0] = 0;
    fclose(f);
  }
  if (!strcmp(Trim(have), PORTSROOM_SISTEMA_VERSAO))
    return true;
  xz_crc32_init();
  struct xz_dec *dec = xz_dec_init(XZ_DYNALLOC, 1u << 26);
  size_t cap = 32u << 20;
  uint8_t *data = (uint8_t *)malloc(cap);
  struct xz_buf b = { portsroom_sistema, 0, (size_t)(portsroom_sistema_end - portsroom_sistema), data, 0, cap };
  enum xz_ret r;
  while ((r = xz_dec_run(dec, &b)) == XZ_OK) {
    if (b.out_pos == b.out_size) {
      cap *= 2;
      data = (uint8_t *)realloc(data, cap);
      b.out = data;
      b.out_size = cap;
    }
  }
  xz_dec_end(dec);
  bool ok = r == XZ_STREAM_END;
  size_t pos = 0, end = b.out_pos;
  while (ok && pos + 8 <= end) {
    uint32_t nlen;
    memcpy(&nlen, data + pos, 4);
    pos += 4;
    if (nlen > 400 || pos + nlen + 4 > end) { ok = false; break; }
    char path[512];
    snprintf(path, sizeof(path), SYSTEM_DIR "/PPSSPP/%.*s", (int)nlen, (const char *)data + pos);
    pos += nlen;
    uint32_t size;
    memcpy(&size, data + pos, 4);
    pos += 4;
    if (pos + size > end) { ok = false; break; }
    MakeDirsFor(path);
    FILE *o = fopen(path, "wb");
    ok = o && fwrite(data + pos, 1, size, o) == size;
    if (o) fclose(o);
    pos += size;
  }
  free(data);
  if (ok) {
    char p[] = SYSTEM_DIR "/PPSSPP/x";
    MakeDirsFor(p);
    f = fopen(stamp_path, "wb");
    if (f) {
      fputs(PORTSROOM_SISTEMA_VERSAO "\n", f);
      fclose(f);
    }
  }
  return ok;
}

// ---------------------------------------------------------------- UMD image

// Reads the UMD serial from an .iso (ISO 9660, file UMD_DATA.BIN at the root starts with
// "UCUS-98737|..."). Returns false when the file is not a readable ISO.

// The disc image can live inside the .exe itself (appended, see tools/embutir_umd.py): the last
// 24 bytes are "PRUMD001", its offset and its size. The core then opens "<exe>.iso", which the
// patched LocalFileLoader maps onto that part of the .exe.
static bool SelfPath(char *exe, size_t size) {
#ifdef _WIN32
  wchar_t wexe[1024];
  DWORD n = GetModuleFileNameW(NULL, wexe, 1024);
  return n && n < 1024 && WideCharToMultiByte(CP_UTF8, 0, wexe, -1, exe, (int)size, NULL, NULL);
#else
  ssize_t n = readlink("/proc/self/exe", exe, size - 1);
  if (n <= 0) return false;
  exe[n] = 0;
  return true;
#endif
}

// Size of the image already inside this file, 0 if none (offset in *off).
static Sint64 EmbeddedSize(SDL_RWops *rw, Sint64 *off) {
  unsigned char tail[24];
  if (SDL_RWseek(rw, -24, RW_SEEK_END) < 0 || SDL_RWread(rw, tail, 1, 24) != 24 || memcmp(tail, "PRUMD001", 8))
    return 0;
  Uint64 o = 0, n = 0;
  for (int i = 7; i >= 0; i--) { o = o << 8 | tail[8 + i]; n = n << 8 | tail[16 + i]; }
  *off = (Sint64)o;
  return (Sint64)n;
}

static bool EmbeddedDisc(char *out, size_t size) {
  char exe[1024];
  if (!SelfPath(exe, sizeof(exe))) return false;
  SDL_RWops *rw = SDL_RWFromFile(exe, "rb");
  if (!rw) return false;
  Sint64 off;
  bool ok = EmbeddedSize(rw, &off) > 0;
  SDL_RWclose(rw);
  size_t len = strlen(exe);
  if (!ok || len < 4 || len + 5 > size || SDL_strcasecmp(exe + len - 4, ".exe")) return false;
  snprintf(out, size, "%.*s.exe.iso", (int)(len - 4), exe);  // the core looks for ".exe.iso"
  return true;
}

// "--embutir <imagem> <saida.exe>": writes a copy of this program with the disc image inside.
static int EmbedDisc(const char *iso, const char *outpath) {
  char exe[1024];
  if (!SelfPath(exe, sizeof(exe))) return 1;
  SDL_RWops *self = SDL_RWFromFile(exe, "rb"), *img = SDL_RWFromFile(iso, "rb");
  SDL_RWops *out = SDL_RWFromFile(outpath, "wb");
  if (!self || !img || !out) { fprintf(stderr, "embutir: nao abriu os arquivos\n"); return 1; }
  Sint64 off = 0, prog = SDL_RWsize(self);
  if (EmbeddedSize(self, &off) > 0) prog = off;  // already has one: replace it
  SDL_RWseek(self, 0, RW_SEEK_SET);
  static unsigned char buf[1 << 20];
  Sint64 done = 0;
  while (done < prog) {
    size_t want = prog - done < (Sint64)sizeof(buf) ? (size_t)(prog - done) : sizeof(buf);
    size_t got = SDL_RWread(self, buf, 1, want);
    if (!got || SDL_RWwrite(out, buf, 1, got) != got) { fprintf(stderr, "embutir: erro copiando o programa\n"); return 1; }
    done += got;
  }
  // The image starts on a 2048 byte boundary.
  memset(buf, 0, 2048);
  Sint64 pad = (2048 - prog % 2048) % 2048;
  if (pad && SDL_RWwrite(out, buf, 1, (size_t)pad) != (size_t)pad) return 1;
  Sint64 start = prog + pad, size = 0;
  size_t got;
  while ((got = SDL_RWread(img, buf, 1, sizeof(buf))) > 0) {
    if (SDL_RWwrite(out, buf, 1, got) != got) { fprintf(stderr, "embutir: erro gravando (disco cheio?)\n"); return 1; }
    size += got;
  }
  unsigned char tail[24];
  memcpy(tail, "PRUMD001", 8);
  for (int i = 0; i < 8; i++) { tail[8 + i] = (Uint64)start >> (8 * i) & 255; tail[16 + i] = (Uint64)size >> (8 * i) & 255; }
  bool ok = SDL_RWwrite(out, tail, 1, 24) == 24;
  ok = SDL_RWclose(out) == 0 && ok;
  SDL_RWclose(self);
  SDL_RWclose(img);
  fprintf(stderr, "embutir: %s (%lld bytes de imagem)\n", ok ? "ok" : "FALHOU", (long long)size);
  return ok ? 0 : 1;
}

static bool IsoSerial(const char *path, char *out, size_t size) {
  SDL_RWops *rw = SDL_RWFromFile(path, "rb");
  if (!rw)
    return false;
  uint8_t pvd[2048];
  bool ok = SDL_RWseek(rw, 16 * 2048, RW_SEEK_SET) >= 0 && SDL_RWread(rw, pvd, 1, 2048) == 2048 &&
            pvd[0] == 1 && !memcmp(pvd + 1, "CD001", 5);
  out[0] = 0;
  if (ok) {
    const uint8_t *root = pvd + 156;
    uint32_t lba = root[2] | root[3] << 8 | root[4] << 16 | (uint32_t)root[5] << 24;
    uint32_t len = root[10] | root[11] << 8 | root[12] << 16 | (uint32_t)root[13] << 24;
    if (len > 65536) len = 65536;
    uint8_t *dir = (uint8_t *)malloc(len);
    if (dir && SDL_RWseek(rw, (Sint64)lba * 2048, RW_SEEK_SET) >= 0 && SDL_RWread(rw, dir, 1, len) == len) {
      for (uint32_t p = 0; p + 33 < len;) {
        uint8_t rec = dir[p];
        if (rec == 0) { p = (p / 2048 + 1) * 2048; continue; }  // records never cross sectors
        uint8_t nl = dir[p + 32];
        if (p + 33 + nl <= len && nl >= 12 && !memcmp(dir + p + 33, "UMD_DATA.BIN", 12)) {
          uint32_t flba = dir[p + 2] | dir[p + 3] << 8 | dir[p + 4] << 16 | (uint32_t)dir[p + 5] << 24;
          char s[16] = { 0 };
          if (SDL_RWseek(rw, (Sint64)flba * 2048, RW_SEEK_SET) >= 0 && SDL_RWread(rw, s, 1, 15) == 15) {
            size_t o = 0;
            for (int i = 0; i < 15 && s[i] != '|' && o + 1 < size; i++)
              if (s[i] != '-') out[o++] = s[i];
            out[o] = 0;
          }
          break;
        }
        p += rec;
      }
    }
    free(dir);
  }
  SDL_RWclose(rw);
  return ok;
}

static bool SerialIsTheGame(const char *serial) {
  char buf[32];
  for (int i = 0; ListItem(GAME_DISC_IDS, i, buf, sizeof(buf)); i++)
    if (!strcmp(buf, serial))
      return true;
  return false;
}

static bool EndsWithNoCase(const char *s, const char *ext) {
  size_t a = strlen(s), b = strlen(ext);
  return a >= b && !SDL_strcasecmp(s + a - b, ext);
}

// An .iso must carry this game's serial. Other formats PPSSPP reads (.cso, .chd, .pbp, .elf)
// are compressed or not ISO 9660: they are accepted as they are.
static bool TryDisc(const char *path) {
  if (path && path[0]) fprintf(stderr, "[PortsRoom] testando %s\n", path);
  struct stat st;
  if (!path || !path[0] || stat(path, &st) != 0 || (st.st_mode & S_IFDIR))
    return false;
  if (EndsWithNoCase(path, ".iso")) {
    char serial[32];
    if (!IsoSerial(path, serial, sizeof(serial)))
      return false;
    if (!SerialIsTheGame(serial)) {
      fprintf(stderr, "UMD %s has serial '%s'\n", path, serial);
      return false;
    }
    return true;
  }
  return EndsWithNoCase(path, ".cso") || EndsWithNoCase(path, ".chd") || EndsWithNoCase(path, ".pbp") ||
         EndsWithNoCase(path, ".elf") || EndsWithNoCase(path, ".prx");
}

#ifdef _WIN32
#define WIDE2(s) L##s
#define WIDE(s) WIDE2(s)
static bool Utf16ToUtf8(const wchar_t *in, char *out, int len) {
  return WideCharToMultiByte(CP_UTF8, 0, in, -1, out, len, NULL, NULL) > 0;
}

// An UMD image next to the .exe (or in a folder next to it, one level down).
// Also the folder above, for an .exe kept in a subfolder of the game's folder.
static bool FindDiscNextToGame(void) {
  static const wchar_t *const kPatterns[] = {
    L"*.iso", L"*.cso", L"*.chd", L"*\\*.iso", L"*\\*.cso", L"*\\*.chd", L"..\\*.iso", L"..\\*.cso", L"..\\*.chd",
  };
  for (int i = 0; i < (int)(sizeof(kPatterns) / sizeof(kPatterns[0])); i++) {
    const wchar_t *pat = kPatterns[i];
    if (pat[0] == L'.') {
      WIN32_FIND_DATAW fd;
      HANDLE h = FindFirstFileW(pat, &fd);
      if (h == INVALID_HANDLE_VALUE)
        continue;
      do {
        wchar_t wpath[MAX_PATH * 2];
        char path[1024];
        _snwprintf(wpath, MAX_PATH * 2, L"..\\%ls", fd.cFileName);
        if (Utf16ToUtf8(wpath, path, sizeof(path)) && TryDisc(path)) {
          FindClose(h);
          snprintf(g_cfg.disc_path, sizeof(g_cfg.disc_path), "%s", path);
          return true;
        }
      } while (FindNextFileW(h, &fd));
      FindClose(h);
      continue;
    }
    if (wcschr(pat, L'\\')) {
      WIN32_FIND_DATAW dd;
      HANDLE hd = FindFirstFileW(L"*", &dd);
      if (hd == INVALID_HANDLE_VALUE)
        continue;
      do {
        if (!(dd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || dd.cFileName[0] == L'.' ||
            !_wcsicmp(dd.cFileName, L"saves") || !_wcsicmp(dd.cFileName, L"sistema"))
          continue;
        wchar_t sub[MAX_PATH * 2];
        _snwprintf(sub, MAX_PATH * 2, L"%ls\\%ls", dd.cFileName, pat + 2);
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW(sub, &fd);
        if (h == INVALID_HANDLE_VALUE)
          continue;
        do {
          wchar_t wpath[MAX_PATH * 2];
          char path[1024];
          _snwprintf(wpath, MAX_PATH * 2, L"%ls\\%ls", dd.cFileName, fd.cFileName);
          if (Utf16ToUtf8(wpath, path, sizeof(path)) && TryDisc(path)) {
            FindClose(h);
            FindClose(hd);
            snprintf(g_cfg.disc_path, sizeof(g_cfg.disc_path), "%s", path);
            return true;
          }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
      } while (FindNextFileW(hd, &dd));
      FindClose(hd);
      continue;
    }
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE)
      continue;
    do {
      char path[1024];
      if (Utf16ToUtf8(fd.cFileName, path, sizeof(path)) && TryDisc(path)) {
        FindClose(h);
        snprintf(g_cfg.disc_path, sizeof(g_cfg.disc_path), "%s", path);
        return true;
      }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
  }
  return false;
}

static bool AskForDisc(void) {
  if (MessageBoxW(NULL,
      L"Bem-vindo ao Port's Room!\n\n"
      L"Este jogo não vem com os dados do UMD. Na primeira vez, escolha a sua imagem de "
      L"\"" WIDE(GAME_TITLE) L"\" de PSP (arquivo .iso, .cso ou .chd).\n\n"
      L"Dica: se você colocar a ISO na mesma pasta do .exe, ele acha sozinho.\n"
      L"Isso só é feito uma vez: depois o jogo abre direto.",
      WIDE(GAME_TITLE), MB_OKCANCEL | MB_ICONINFORMATION) != IDOK)
    return false;
  for (;;) {
    wchar_t wpath[MAX_PATH * 2] = { 0 };
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrTitle = L"Escolha a sua ISO de " WIDE(GAME_TITLE);
    ofn.lpstrFilter = L"Imagem de UMD de PSP (*.iso;*.cso;*.chd)\0*.iso;*.cso;*.chd\0Todos os arquivos\0*.*\0";
    ofn.lpstrFile = wpath;
    ofn.nMaxFile = MAX_PATH * 2;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    if (!GetOpenFileNameW(&ofn))
      return false;
    char path[1024];
    if (Utf16ToUtf8(wpath, path, sizeof(path)) && TryDisc(path)) {
      snprintf(g_cfg.disc_path, sizeof(g_cfg.disc_path), "%s", path);
      return true;
    }
    MessageBoxW(NULL, L"Esse arquivo não é o UMD americano de \"" WIDE(GAME_TITLE) L"\" (" WIDE(GAME_DISC_LABEL)
                L"). Escolha outro.", WIDE(GAME_TITLE), MB_ICONWARNING);
  }
}
#endif

// PPSSPP wants a full path; the ones found next to the .exe are relative to it.
static void MakeAbsolute(char *path, size_t size) {
#ifdef _WIN32
  wchar_t wrel[MAX_PATH * 2], wabs[MAX_PATH * 2];
  if (MultiByteToWideChar(CP_UTF8, 0, path, -1, wrel, MAX_PATH * 2) &&
      GetFullPathNameW(wrel, MAX_PATH * 2, wabs, NULL))
    Utf16ToUtf8(wabs, path, (int)size);
#else
  char abs_path[4096];
  if (path[0] != '/' && realpath(path, abs_path))
    snprintf(path, size, "%s", abs_path);
#endif
}

static bool FindDisc(const char *cmdline_disc) {
  if (cmdline_disc && TryDisc(cmdline_disc))
    return true;
  if (g_cfg.disc_path[0] && TryDisc(g_cfg.disc_path))
    return true;
#ifdef _WIN32
  if (FindDiscNextToGame() || AskForDisc()) {
    SaveSettings();
    return true;
  }
#else
  ShowError("Passe a imagem do UMD de " GAME_TITLE " na linha de comando.");
#endif
  return false;
}

static char g_disc_for_core[1024];

// ---------------------------------------------------------------- core options

// The core announces its options (key -> "Description; default|other|...") once; we keep the
// default and override the few we care about.
typedef struct CoreVar { char *key, *value; } CoreVar;
static CoreVar g_vars[256];
static int g_num_vars;
static bool g_vars_changed;

static const char *OverrideFor(const char *key) {
  static char lang[64];
  if (!strcmp(key, "ppsspp_backend")) return "auto";  // = what we prefer: OpenGL core profile
  if (!strcmp(key, "ppsspp_cpu_core")) return "JIT";
  if (!strcmp(key, "ppsspp_internal_resolution")) return kResolutions[g_cfg.res];
  if (!strcmp(key, "ppsspp_language")) return ListItem(GAME_LANGS_CORE, g_cfg.game_lang, lang, sizeof(lang));
  if (!strcmp(key, "ppsspp_button_preference")) return "Cross";
  if (!strcmp(key, "ppsspp_texture_filtering")) return "Auto";
  if (!strcmp(key, "ppsspp_frameskip")) return "Off";
  if (!strcmp(key, "ppsspp_auto_frameskip")) return "disabled";
  if (!strcmp(key, "ppsspp_detect_vsync_swap_interval")) return "disabled";
  if (!strcmp(key, "ppsspp_enable_wlan")) return "disabled";
  if (!strcmp(key, "ppsspp_enable_upnp")) return "disabled";
  if (!strcmp(key, "ppsspp_cheats")) return "disabled";
  if (!strcmp(key, "ppsspp_analog_deadzone")) return "0.15";
  return NULL;
}

static void SetVariables(const struct retro_variable *v) {
  for (; v->key && g_num_vars < 256; v++) {
    const char *semi = strstr(v->value, "; ");
    const char *def = semi ? semi + 2 : v->value;
    size_t n = strcspn(def, "|");
    CoreVar *cv = &g_vars[g_num_vars++];
    cv->key = SDL_strdup(v->key);
    cv->value = (char *)malloc(n + 1);
    memcpy(cv->value, def, n);
    cv->value[n] = 0;
  }
}

static const char *GetVariable(const char *key) {
  const char *ov = OverrideFor(key);
  if (ov)
    return ov;
  for (int i = 0; i < g_num_vars; i++)
    if (!strcmp(g_vars[i].key, key))
      return g_vars[i].value;
  return NULL;
}

// ---------------------------------------------------------------- OpenGL

typedef void (APIENTRY *PFN_GenFramebuffers)(GLsizei, GLuint *);
typedef void (APIENTRY *PFN_BindFramebuffer)(GLenum, GLuint);
typedef void (APIENTRY *PFN_FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
typedef void (APIENTRY *PFN_GenRenderbuffers)(GLsizei, GLuint *);
typedef void (APIENTRY *PFN_BindRenderbuffer)(GLenum, GLuint);
typedef void (APIENTRY *PFN_RenderbufferStorage)(GLenum, GLenum, GLsizei, GLsizei);
typedef void (APIENTRY *PFN_FramebufferRenderbuffer)(GLenum, GLenum, GLenum, GLuint);
typedef void (APIENTRY *PFN_BlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
typedef GLenum (APIENTRY *PFN_CheckFramebufferStatus)(GLenum);

static struct {
  PFN_GenFramebuffers GenFramebuffers;
  PFN_BindFramebuffer BindFramebuffer;
  PFN_FramebufferTexture2D FramebufferTexture2D;
  PFN_GenRenderbuffers GenRenderbuffers;
  PFN_BindRenderbuffer BindRenderbuffer;
  PFN_RenderbufferStorage RenderbufferStorage;
  PFN_FramebufferRenderbuffer FramebufferRenderbuffer;
  PFN_BlitFramebuffer BlitFramebuffer;
  PFN_CheckFramebufferStatus CheckFramebufferStatus;
} gl;

#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER 0x8D40
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#define GL_RENDERBUFFER 0x8D41
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_DEPTH_STENCIL_ATTACHMENT 0x821A
#define GL_DEPTH24_STENCIL8 0x88F0
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#endif

static struct retro_hw_render_callback g_hw;
static SDL_Window *g_window;
static SDL_GLContext g_gl;
static GLuint g_fbo, g_fbo_tex, g_fbo_depth;

static uintptr_t GetCurrentFramebuffer(void) { return g_fbo; }
static retro_proc_address_t CoreGetProcAddress(const char *sym) {
  return (retro_proc_address_t)SDL_GL_GetProcAddress(sym);
}

static bool LoadGl(void) {
#define LOAD(name) gl.name = (void *)SDL_GL_GetProcAddress("gl" #name); if (!gl.name) return false
  LOAD(GenFramebuffers); LOAD(BindFramebuffer); LOAD(FramebufferTexture2D);
  LOAD(GenRenderbuffers); LOAD(BindRenderbuffer); LOAD(RenderbufferStorage);
  LOAD(FramebufferRenderbuffer); LOAD(BlitFramebuffer); LOAD(CheckFramebufferStatus);
#undef LOAD
  return true;
}

// One framebuffer big enough for the largest internal resolution (4x = 1920x1088).
static bool CreateFbo(int w, int h) {
  glGenTextures(1, &g_fbo_tex);
  glBindTexture(GL_TEXTURE_2D, g_fbo_tex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glBindTexture(GL_TEXTURE_2D, 0);
  gl.GenRenderbuffers(1, &g_fbo_depth);
  gl.BindRenderbuffer(GL_RENDERBUFFER, g_fbo_depth);
  gl.RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
  gl.BindRenderbuffer(GL_RENDERBUFFER, 0);
  gl.GenFramebuffers(1, &g_fbo);
  gl.BindFramebuffer(GL_FRAMEBUFFER, g_fbo);
  gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_fbo_tex, 0);
  gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, g_fbo_depth);
  bool ok = gl.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
  glClearColor(0, 0, 0, 1);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
  gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
  return ok;
}

// ---------------------------------------------------------------- libretro glue

static int g_frame_w = 480, g_frame_h = 272;
static bool g_have_frame;
static SDL_AudioDeviceID g_audio_dev;
static char g_save_dir_abs[1100], g_system_dir_abs[1100];
static bool g_quiet_log;

static void LogCallback(enum retro_log_level level, const char *fmt, ...) {
  if (g_quiet_log && level < RETRO_LOG_WARN)
    return;
  va_list ap;
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
}

static SDL_GameController *g_pad;
static bool g_core_shutdown;  // the core gave up (the UMD did not boot)

static bool EnvCallback(unsigned cmd, void *data) {
  switch (cmd) {
  case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
    ((struct retro_log_callback *)data)->log = LogCallback;
    return true;
  case RETRO_ENVIRONMENT_GET_CAN_DUPE:
    *(bool *)data = true;
    return true;
  case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
    return *(const enum retro_pixel_format *)data == RETRO_PIXEL_FORMAT_XRGB8888;
  case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
    *(const char **)data = g_system_dir_abs;
    return true;
  case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
    *(const char **)data = g_save_dir_abs;
    return true;
  case RETRO_ENVIRONMENT_SET_VARIABLES:
    SetVariables((const struct retro_variable *)data);
    return true;
  case RETRO_ENVIRONMENT_GET_VARIABLE: {
    struct retro_variable *v = (struct retro_variable *)data;
    v->value = GetVariable(v->key);
    return v->value != NULL;
  }
  case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
    *(bool *)data = g_vars_changed;
    g_vars_changed = false;
    return true;
  case RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER:
    *(unsigned *)data = RETRO_HW_CONTEXT_OPENGL_CORE;
    return true;
  case RETRO_ENVIRONMENT_SET_HW_RENDER: {
    struct retro_hw_render_callback *cb = (struct retro_hw_render_callback *)data;
    if (cb->context_type != RETRO_HW_CONTEXT_OPENGL_CORE)
      return false;
    cb->get_current_framebuffer = GetCurrentFramebuffer;
    cb->get_proc_address = CoreGetProcAddress;
    g_hw = *cb;
    return true;
  }
  case RETRO_ENVIRONMENT_SHUTDOWN:
    g_core_shutdown = true;
    return true;
  case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
  case RETRO_ENVIRONMENT_SET_GEOMETRY:
    return true;  // the framebuffer is already big enough for every resolution we offer
  case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
  default:
    return false;
  }
}

static void VideoCallback(const void *data, unsigned width, unsigned height, size_t pitch) {
  if (data == RETRO_HW_FRAME_BUFFER_VALID) {
    g_frame_w = (int)width;
    g_frame_h = (int)height;
    g_have_frame = true;
  }
}

static int g_audio_volume_percent = 80;
static size_t AudioBatchCallback(const int16_t *data, size_t frames) {
  if (!g_audio_dev)
    return frames;
  static int16_t buf[8192 * 2];
  size_t n = frames > 8192 ? 8192 : frames;
  int vol = g_audio_volume_percent * 256 / 100;
  for (size_t i = 0; i < n * 2; i++)
    buf[i] = (int16_t)(data[i] * vol >> 8);
  SDL_QueueAudio(g_audio_dev, buf, (Uint32)(n * 4));
  return frames;
}

static void AudioSampleCallback(int16_t left, int16_t right) {
  int16_t s[2] = { left, right };
  AudioBatchCallback(s, 1);
}

static void InputPollCallback(void) {}

// What the core sees: a libretro joypad (PPSSPP: B=Cross, A=Circle, Y=Square, X=Triangle) and
// the left analog stick.
static uint32_t g_joy;      // RETRO_DEVICE_ID_JOYPAD_* bits
static int16_t g_ana[2];    // left stick x/y

static int16_t InputStateCallback(unsigned port, unsigned device, unsigned index, unsigned id) {
  if (port != 0)
    return 0;
  if (device == RETRO_DEVICE_JOYPAD)
    return (g_joy >> id) & 1;
  if (device == RETRO_DEVICE_ANALOG && index == RETRO_DEVICE_INDEX_ANALOG_LEFT && id <= 1)
    return g_ana[id];
  return 0;
}

static void OpenGamepad(void) {
  if (g_pad)
    return;
  for (int i = 0; i < SDL_NumJoysticks(); i++) {
    if (SDL_IsGameController(i) && (g_pad = SDL_GameControllerOpen(i)) != NULL)
      return;
  }
}

static int16_t Axis(SDL_GameControllerAxis a) {
  int v = g_pad ? SDL_GameControllerGetAxis(g_pad, a) : 0;
  return (int16_t)(v < -32767 ? -32767 : v);
}

#define BIT(id) (1u << RETRO_DEVICE_ID_JOYPAD_##id)

static void ReadInput(void) {
  const Uint8 *ks = SDL_GetKeyboardState(NULL);
  bool k[kNumInputs];
  for (int i = 0; i < kNumInputs; i++)
    k[i] = g_cfg.keys[i] != SDLK_UNKNOWN && ks[SDL_GetScancodeFromKey(g_cfg.keys[i])] != 0;
  uint32_t j = 0;
  if (k[kCross]) j |= BIT(B);
  if (k[kCircle]) j |= BIT(A);
  if (k[kSquare]) j |= BIT(Y);
  if (k[kTriangle]) j |= BIT(X);
  if (k[kL]) j |= BIT(L);
  if (k[kR]) j |= BIT(R);
  if (k[kLR]) j |= BIT(L) | BIT(R);
  if (k[kStart]) j |= BIT(START);
  if (k[kSelect]) j |= BIT(SELECT);
  if (k[kDUp]) j |= BIT(UP);
  if (k[kDDown]) j |= BIT(DOWN);
  if (k[kDLeft]) j |= BIT(LEFT);
  if (k[kDRight]) j |= BIT(RIGHT);
  int lx = (k[kStickRight] - k[kStickLeft]), ly = (k[kStickDown] - k[kStickUp]);
  int amp = k[kWalk] ? 12000 : 32767;
  if (lx && ly)
    amp = amp * 7071 / 10000;  // keep diagonals on the circle
  int ax = lx * amp, ay = ly * amp;

  if (g_pad) {
    SDL_GameController *p = g_pad;
#define BTN(b) SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_##b)
    if (BTN(A)) j |= BIT(B);
    if (BTN(B)) j |= BIT(A);
    if (BTN(X)) j |= BIT(Y);
    if (BTN(Y)) j |= BIT(X);
    if (BTN(LEFTSHOULDER)) j |= BIT(L);
    if (BTN(RIGHTSHOULDER)) j |= BIT(R);
    if (BTN(START)) j |= BIT(START);
    if (BTN(BACK)) j |= BIT(SELECT);
    if (BTN(DPAD_UP)) j |= BIT(UP);
    if (BTN(DPAD_DOWN)) j |= BIT(DOWN);
    if (BTN(DPAD_LEFT)) j |= BIT(LEFT);
    if (BTN(DPAD_RIGHT)) j |= BIT(RIGHT);
#undef BTN
    if (Axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 12000) j |= BIT(L);
    if (Axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 12000) j |= BIT(R);
    int px = Axis(SDL_CONTROLLER_AXIS_LEFTX), py = Axis(SDL_CONTROLLER_AXIS_LEFTY);
    if (px * px + py * py > ax * ax + ay * ay) { ax = px; ay = py; }
    // The PSP has one stick: the right stick does L+R + that direction (the dodge of most
    // PSP action games, God of War included).
    int rx = Axis(SDL_CONTROLLER_AXIS_RIGHTX), ry = Axis(SDL_CONTROLLER_AXIS_RIGHTY);
    if (rx * rx + ry * ry > 16000 * 16000) {
      j |= BIT(L) | BIT(R);
      ax = rx;
      ay = ry;
    }
  }
  g_joy = j;
  g_ana[0] = (int16_t)ax;
  g_ana[1] = (int16_t)ay;
}

// ---------------------------------------------------------------- states

static void *ReadWholeFile(const char *path, size_t *size) {
  FILE *f = fopen(path, "rb");
  if (!f)
    return NULL;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  void *buf = n > 0 ? malloc((size_t)n) : NULL;
  if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) {
    free(buf);
    fclose(f);
    return NULL;
  }
  fclose(f);
  *size = (size_t)n;
  return buf;
}

static bool WriteWholeFile(const char *path, const void *data, size_t size) {
  char tmp[512];
  snprintf(tmp, sizeof(tmp), "%s.tmp", path);
  FILE *f = fopen(tmp, "wb");
  if (!f)
    return false;
  bool ok = fwrite(data, 1, size, f) == size;
  ok = (fclose(f) == 0) && ok;
  if (!ok)
    return false;
  remove(path);
  return rename(tmp, path) == 0;
}

static char g_status[96];
static Uint32 g_status_until;
static bool g_paused = true;  // the menu is open (it is the first screen)
static bool g_started;        // false while the start menu is the first screen (core not booted)
enum { kPausedVolumePercent = 35 };
static void *g_pause_state;   // exact game state when the pause menu opened
static size_t g_pause_state_size;

static void UpdateTitle(void) {
  char t[160];
  if (g_status[0] && SDL_GetTicks() < g_status_until)
    snprintf(t, sizeof(t), "%s - %s", GAME_TITLE, g_status);
  else
    snprintf(t, sizeof(t), "%s", GAME_TITLE);
  static char last[160];
  if (strcmp(t, last)) {
    SDL_SetWindowTitle(g_window, t);
    snprintf(last, sizeof(last), "%s", t);
  }
}

static void Status(const char *msg) {
  snprintf(g_status, sizeof(g_status), "%s", msg);
  g_status_until = SDL_GetTicks() + 2500;
}

static bool HaveSavedState(void) {
  struct stat st;
  return stat(STATE_PATH, &st) == 0;
}

static void SaveState(void) {
  bool ok;
  if (g_pause_state) {
    // In the pause menu the game keeps running for the music: save the paused moment.
    ok = WriteWholeFile(STATE_PATH, g_pause_state, g_pause_state_size);
  } else {
    size_t size = retro_serialize_size();
    void *buf = size ? malloc(size) : NULL;
    ok = buf && retro_serialize(buf, size) && WriteWholeFile(STATE_PATH, buf, size);
    free(buf);
  }
  Status(ok ? TR("Estado salvo (F9 carrega)", "State saved (F9 loads)")
            : TR("Não consegui salvar o estado", "Could not save the state"));
}

static bool LoadStateQuiet(bool *had_file) {
  size_t size = 0;
  void *buf = ReadWholeFile(STATE_PATH, &size);
  bool ok = buf && retro_unserialize(buf, size);
  *had_file = buf != NULL;
  free(buf);
  return ok;
}

static bool LoadState(void) {
  bool had;
  bool ok = LoadStateQuiet(&had);
  Status(ok ? TR("Estado carregado", "State loaded")
            : (had ? TR("Não consegui carregar o estado", "Could not load the state")
                   : TR("Nenhum estado salvo ainda (F5 salva)", "No saved state yet (F5 saves)")));
  return ok;
}

// ---------------------------------------------------------------- presentation

static void ApplyFullscreen(void) {
  SDL_SetWindowFullscreen(g_window, g_cfg.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
  SDL_ShowCursor(g_cfg.fullscreen ? SDL_DISABLE : SDL_ENABLE);
}

static void UpdateAudioVolume(void) {
  int v = g_cfg.volume;
  if (g_paused && g_started)
    v = v * kPausedVolumePercent / 100;
  g_audio_volume_percent = v;
}

// ---------------------------------------------------------------- start / pause menu
//
// The start menu and the pause menu (Esc or the gamepad Guide button) are the same menu. It is
// drawn on the CPU into an RGBA image with the PSP screen's shape (8x8 font) and blitted like the game.

enum { kUiW = 424, kUiH = 240, kUiScale = 2, kUiPW = kUiW * kUiScale, kUiPH = kUiH * kUiScale };
static uint32_t g_ui[kUiPW * kUiPH];      // ABGR (RGBA bytes), top row first
static uint32_t g_ui_bg[kUiPW * kUiPH];   // start background, or darkened copy of the paused picture
static GLuint g_ui_tex, g_ui_fbo;

enum { kScreen_Main, kScreen_Controls };
static int g_screen, g_item, g_ctl_item, g_ctl_scroll;
static bool g_waiting_for_key, g_quit;

static uint32_t Rgb(int r, int g, int b) { return 0xff000000u | (uint32_t)b << 16 | (uint32_t)g << 8 | (uint32_t)r; }
#define kWhite Rgb(248, 248, 248)
#define kYellow Rgb(248, 216, 48)
#define kGray Rgb(160, 152, 150)
#define kAccent Rgb(220, 70, 50)

static void UiFillRect(int x, int y, int w, int h, uint32_t c) {
  for (int yy = y * kUiScale; yy < (y + h) * kUiScale; yy++) {
    if (yy < 0 || yy >= kUiPH) continue;
    for (int xx = x * kUiScale; xx < (x + w) * kUiScale; xx++)
      if (xx >= 0 && xx < kUiPW)
        g_ui[yy * kUiPW + xx] = c;
  }
}

static uint32_t NextCodePoint(const char **s) {
  const uint8_t *p = (const uint8_t *)*s;
  uint32_t cp = *p++;
  if (cp >= 0xC0 && cp < 0xE0 && (*p & 0xC0) == 0x80)
    cp = ((cp & 0x1F) << 6) | (*p++ & 0x3F);
  *s = (const char *)p;
  return cp;
}

static const char *GlyphFor(uint32_t cp) {
  // font8x8's "ê" reads like "@": draw our own (e with a circumflex).
  static const char kECirc[8] = { 0x0C, 0x12, 0x1E, 0x33, 0x3F, 0x03, 0x1E, 0x00 };
  if (cp == 0xEA) return kECirc;
  if (cp < 128) return font8x8_basic[cp];
  if (cp >= 0xA0 && cp <= 0xFF) return font8x8_ext_latin[cp - 0xA0];
  return font8x8_basic['?'];
}

static int TextWidthN(const char *s, int size) {
  int n = 0;
  while (*s) { NextCodePoint(&s); n++; }
  return n * 8 * size;
}
static int TextWidth(const char *s) { return TextWidthN(s, 1); }

// size = how many menu pixels each font pixel takes (1 = normal text).
static void UiTextN(int x, int y, const char *s, uint32_t color, int size) {
  int px = kUiScale * size;
  while (*s) {
    const char *g = GlyphFor(NextCodePoint(&s));
    for (int pass = 0; pass < 2; pass++) {
      uint32_t c = pass ? color : 0xff000000u;
      int off = pass ? 0 : size;  // drop shadow
      for (int r = 0; r < 8; r++)
        for (int b = 0; b < 8; b++)
          if ((uint8_t)g[r] & (1 << b))
            for (int dy = 0; dy < px; dy++)
              for (int dx = 0; dx < px; dx++) {
                int xx = x * kUiScale + b * px + dx + off, yy = y * kUiScale + r * px + dy + off;
                if (xx >= 0 && yy >= 0 && xx < kUiPW && yy < kUiPH)
                  g_ui[yy * kUiPW + xx] = c;
              }
    }
    x += 8 * size;
  }
}
static void UiText(int x, int y, const char *s, uint32_t color) { UiTextN(x, y, s, color, 1); }
static void UiCentered(int y, const char *s, uint32_t color) { UiText((kUiW - TextWidth(s)) / 2, y, s, color); }
static void UiCenteredN(int y, const char *s, uint32_t color, int size) {
  UiTextN((kUiW - TextWidthN(s, size)) / 2, y, s, color, size);
}

static void UiBox(int x, int y, int w, int h) {
  UiFillRect(x - 2, y - 2, w + 4, h + 4, kAccent);
  UiFillRect(x, y, w, h, Rgb(30, 12, 10));
}

static const char *const kButtonLabels[2][kSelect - kCross + 1] = { { GAME_LABELS_PT }, { GAME_LABELS_EN } };

static const char *InputLabel(int i) {
  static const char *const kStick[2][5] = {
    { "Analógico cima", "Analógico baixo", "Analógico esquerda", "Analógico direita", "Andar devagar" },
    { "Stick up", "Stick down", "Stick left", "Stick right", "Walk slowly" },
  };
  static const char *const kDpad[2][4] = {
    { "Direcional cima", "Direcional baixo", "Direcional esquerda", "Direcional direita" },
    { "D-pad up", "D-pad down", "D-pad left", "D-pad right" },
  };
  if (i <= kWalk) return kStick[g_cfg.lang][i];
  if (i <= kSelect) return kButtonLabels[g_cfg.lang][i - kCross];
  return kDpad[g_cfg.lang][i - kDUp];
}

static const char *KeyLabel(SDL_Keycode k) {
  static char buf[64];
  switch (k) {
  case SDLK_UNKNOWN: return TR("(nenhuma)", "(none)");
  case SDLK_RETURN: return "Enter";
  case SDLK_KP_ENTER: return TR("Enter (num)", "Keypad Enter");
  case SDLK_SPACE: return TR("Espaço", "Space");
  case SDLK_UP: return TR("Seta cima", "Up");
  case SDLK_DOWN: return TR("Seta baixo", "Down");
  case SDLK_LEFT: return TR("Seta esquerda", "Left");
  case SDLK_RIGHT: return TR("Seta direita", "Right");
  case SDLK_LSHIFT: return TR("Shift esq.", "Left Shift");
  case SDLK_RSHIFT: return TR("Shift dir.", "Right Shift");
  case SDLK_LCTRL: return TR("Ctrl esq.", "Left Ctrl");
  case SDLK_RCTRL: return TR("Ctrl dir.", "Right Ctrl");
  case SDLK_LALT: return TR("Alt esq.", "Left Alt");
  case SDLK_BACKSPACE: return "Backspace";
  }
  const char *name = SDL_GetKeyName(k);
  if (!g_cfg.lang && !strncmp(name, "Keypad ", 7)) {
    snprintf(buf, sizeof(buf), "%s (num)", name + 7);
    return buf;
  }
  return name;
}

enum { kItem_Play, kItem_Save, kItem_Load, kItem_Controls, kItem_Volume, kItem_Language,
       kItem_GameLanguage, kItem_Resolution, kItem_Fullscreen, kItem_Quit, kItem_Max };
enum { kCtlRows = kNumInputs + 2, kCtlVisible = 13 };  // inputs + "Restaurar padrão" + "Voltar"

static int MenuItems(int *items) {
  int n = 0;
  items[n++] = kItem_Play;
  if (g_started)
    items[n++] = kItem_Save;
  if (g_started || HaveSavedState())
    items[n++] = kItem_Load;
  items[n++] = kItem_Controls;
  items[n++] = kItem_Volume;
  items[n++] = kItem_Language;
  if (!g_started && ListCount(GAME_LANGS) > 1)
    items[n++] = kItem_GameLanguage;  // the game reads the PSP language once, when it boots
  items[n++] = kItem_Resolution;
  items[n++] = kItem_Fullscreen;
  items[n++] = kItem_Quit;
  return n;
}

// Background of the start menu: a vertical gradient between the game's two colours.
static void FillStartBackground(void) {
  int r1 = GAME_MENU_BG1 >> 16 & 255, g1 = GAME_MENU_BG1 >> 8 & 255, b1 = GAME_MENU_BG1 & 255;
  int r2 = GAME_MENU_BG2 >> 16 & 255, g2 = GAME_MENU_BG2 >> 8 & 255, b2 = GAME_MENU_BG2 & 255;
  for (int y = 0; y < kUiPH; y++) {
    uint32_t c = Rgb(r1 + (r2 - r1) * y / kUiPH, g1 + (g2 - g1) * y / kUiPH, b1 + (b2 - b1) * y / kUiPH);
    for (int x = 0; x < kUiPW; x++)
      g_ui_bg[y * kUiPW + x] = c;
  }
}

static void DrawMenu(void) {
  memcpy(g_ui, g_ui_bg, sizeof(g_ui));
  bool status = g_status[0] && SDL_GetTicks() < g_status_until;
  if (g_screen == kScreen_Main) {
    int items[kItem_Max], n = MenuItems(items);
    int bw = 264, bh = 12 + n * 14, bx = (kUiW - bw) / 2, by;
    if (g_started) {
      by = (kUiH - bh) / 2 + 6;
      UiCentered(by - 18, TR("PAUSADO", "PAUSED"), kYellow);
    } else {
      UiCentered(12, GAME_MENU_SMALL, kGray);
      int size = TextWidthN(GAME_MENU_BIG, 3) <= kUiW - 8 ? 3 : 2;
      UiCenteredN(24, GAME_MENU_BIG, kYellow, size);
      UiCentered(24 + 8 * size + 6, "Port's Room", kAccent);
      by = 24 + 8 * size + 24;
    }
    UiBox(bx, by, bw, bh);
    for (int i = 0; i < n; i++) {
      char label[80], name[48];
      switch (items[i]) {
      case kItem_Play: snprintf(label, sizeof(label), "%s", g_started ? TR("Continuar", "Continue") : TR("Jogar", "Play")); break;
      case kItem_Save: snprintf(label, sizeof(label), "%s", TR("Salvar estado", "Save state")); break;
      case kItem_Load: snprintf(label, sizeof(label), "%s", TR("Carregar estado", "Load state")); break;
      case kItem_Controls: snprintf(label, sizeof(label), "%s", TR("Controles", "Controls")); break;
      case kItem_Volume: snprintf(label, sizeof(label), "Volume         < %d%% >", g_cfg.volume); break;
      case kItem_Language: snprintf(label, sizeof(label), "%s", TR("Idioma do menu < Português >", "Menu language  < English >")); break;
      case kItem_GameLanguage:
        snprintf(label, sizeof(label), "%s < %s >", TR("Idioma do jogo", "Game language "),
                 ListItem(GAME_LANGS, g_cfg.game_lang, name, sizeof(name)));
        break;
      case kItem_Resolution:
        snprintf(label, sizeof(label), "%s < %dx >", TR("Resolução     ", "Resolution    "), g_cfg.res + 2);
        break;
      case kItem_Fullscreen: snprintf(label, sizeof(label), "%s", g_cfg.fullscreen ? TR("Tela cheia     < Sim >", "Fullscreen     < Yes >") : TR("Tela cheia     < Não >", "Fullscreen     < No >")); break;
      case kItem_Quit: snprintf(label, sizeof(label), "%s", TR("Sair do jogo", "Quit game")); break;
      }
      int y = by + 7 + i * 14;
      bool sel = i == g_item;
      if (sel)
        UiText(bx + 8, y, ">", kYellow);
      UiText(bx + 22, y, label, sel ? kYellow : kWhite);
    }
    int hint_y = kUiH - 14;
    if (status)
      UiCentered(hint_y, g_status, kWhite);
    else if (items[g_item] == kItem_GameLanguage)
      UiCentered(hint_y, TR("Textos e vozes do jogo (o UMD não tem português)", "In-game text and voices"), kGray);
    else if (items[g_item] == kItem_Resolution)
      UiCentered(hint_y, TR("Nitidez do 3D (o PSP original é 1x)", "3D sharpness (the real PSP is 1x)"), kGray);
    else if (g_started)
      UiCentered(hint_y, TR("Esc volta ao jogo", "Esc returns to the game"), kGray);
    else
      UiCentered(hint_y, TR("Esc pausa o jogo", "Esc pauses the game"), kGray);
  } else {
    int bx = (kUiW - 320) / 2;
    UiBox(bx, 8, 320, 226);
    UiCentered(14, TR("CONTROLES (TECLADO)", "CONTROLS (KEYBOARD)"), kYellow);
    if (g_ctl_item < g_ctl_scroll) g_ctl_scroll = g_ctl_item;
    if (g_ctl_item >= g_ctl_scroll + kCtlVisible) g_ctl_scroll = g_ctl_item - kCtlVisible + 1;
    for (int row = 0; row < kCtlVisible; row++) {
      int i = g_ctl_scroll + row, y = 32 + row * 13;
      if (i >= kCtlRows) break;
      bool sel = i == g_ctl_item;
      uint32_t c = sel ? kYellow : kWhite;
      if (i < kNumInputs) {
        UiText(bx + 10, y, InputLabel(i), c);
        const char *k = (sel && g_waiting_for_key) ? TR("aperte uma tecla...", "press a key...") : KeyLabel(g_cfg.keys[i]);
        UiText(bx + 312 - TextWidth(k), y, k, sel ? kYellow : kAccent);
      } else {
        UiText(bx + 10, y, i == kNumInputs ? TR("Restaurar padrão", "Restore defaults") : TR("Voltar", "Back"), c);
      }
    }
    UiCentered(216, g_waiting_for_key ? TR("Esc cancela  -  Delete apaga", "Esc cancels  -  Delete clears")
                                      : TR("Enter troca a tecla  -  Esc volta", "Enter changes the key  -  Esc goes back"), kGray);
  }
}

// Grab the current game picture (bottom-up in GL) as the dimmed menu background.
static void CaptureMenuBackground(void) {
  for (int i = 0; i < kUiPW * kUiPH; i++) g_ui_bg[i] = Rgb(10, 6, 6);
  if (!g_have_frame)
    return;
  int w = g_frame_w, h = g_frame_h;
  uint32_t *px = (uint32_t *)malloc((size_t)w * h * 4);
  GLint pack_buf = 0;
  glGetIntegerv(0x88ED /* GL_PIXEL_PACK_BUFFER_BINDING */, &pack_buf);
  void (APIENTRY *BindBuffer)(GLenum, GLuint) = SDL_GL_GetProcAddress("glBindBuffer");
  if (pack_buf && BindBuffer) BindBuffer(0x88EB /* GL_PIXEL_PACK_BUFFER */, 0);
  glPixelStorei(GL_PACK_ALIGNMENT, 4);
  gl.BindFramebuffer(GL_READ_FRAMEBUFFER, g_fbo);
  glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
  if (pack_buf && BindBuffer) BindBuffer(0x88EB, (GLuint)pack_buf);
  bool flip = g_hw.bottom_left_origin;
  for (int y = 0; y < kUiPH; y++) {
    int sy = y * h / kUiPH;
    const uint32_t *src = px + (size_t)(flip ? h - 1 - sy : sy) * w;
    for (int x = 0; x < kUiPW; x++) {
      uint32_t c = src[x * w / kUiPW];
      g_ui_bg[y * kUiPW + x] = 0xff000000u | ((c >> 2) & 0x3f3f3f);  // 25% brightness
    }
  }
  free(px);
}

// The core caches GL state, so anything we touch is put back exactly as it was.
typedef struct GlSaved {
  GLint read_fb, draw_fb, viewport[4], active_tex, tex2d, unpack_buf, unpack_align, unpack_row;
  GLfloat clear[4];
  GLboolean scissor;
} GlSaved;

static void SaveGl(GlSaved *g) {
  glGetIntegerv(0x8CAA /* GL_READ_FRAMEBUFFER_BINDING */, &g->read_fb);
  glGetIntegerv(0x8CA6 /* GL_DRAW_FRAMEBUFFER_BINDING */, &g->draw_fb);
  glGetIntegerv(GL_VIEWPORT, g->viewport);
  glGetIntegerv(0x84E0 /* GL_ACTIVE_TEXTURE */, &g->active_tex);
  glGetIntegerv(GL_TEXTURE_BINDING_2D, &g->tex2d);
  glGetIntegerv(0x88EF /* GL_PIXEL_UNPACK_BUFFER_BINDING */, &g->unpack_buf);
  glGetIntegerv(GL_UNPACK_ALIGNMENT, &g->unpack_align);
  glGetIntegerv(GL_UNPACK_ROW_LENGTH, &g->unpack_row);
  glGetFloatv(GL_COLOR_CLEAR_VALUE, g->clear);
  g->scissor = glIsEnabled(GL_SCISSOR_TEST);
}

static void RestoreGl(const GlSaved *g) {
  gl.BindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)g->read_fb);
  gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)g->draw_fb);
  glViewport(g->viewport[0], g->viewport[1], g->viewport[2], g->viewport[3]);
  glClearColor(g->clear[0], g->clear[1], g->clear[2], g->clear[3]);
  if (g->scissor) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
  glPixelStorei(GL_UNPACK_ALIGNMENT, g->unpack_align);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, g->unpack_row);
}

static void UploadMenu(const GlSaved *saved) {
  void (APIENTRY *ActiveTexture)(GLenum) = SDL_GL_GetProcAddress("glActiveTexture");
  void (APIENTRY *BindBuffer)(GLenum, GLuint) = SDL_GL_GetProcAddress("glBindBuffer");
  if (saved->unpack_buf && BindBuffer) BindBuffer(0x88EC /* GL_PIXEL_UNPACK_BUFFER */, 0);
  if (ActiveTexture) ActiveTexture(0x84C0 /* GL_TEXTURE0 */);
  GLint tex0 = 0;
  glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex0);
  if (!g_ui_tex) {
    glGenTextures(1, &g_ui_tex);
    glBindTexture(GL_TEXTURE_2D, g_ui_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kUiPW, kUiPH, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    gl.GenFramebuffers(1, &g_ui_fbo);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, g_ui_fbo);
    gl.FramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_ui_tex, 0);
  }
  glBindTexture(GL_TEXTURE_2D, g_ui_tex);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kUiPW, kUiPH, GL_RGBA, GL_UNSIGNED_BYTE, g_ui);
  glBindTexture(GL_TEXTURE_2D, (GLuint)tex0);
  if (ActiveTexture) ActiveTexture((GLenum)saved->active_tex);
  if (saved->unpack_buf && BindBuffer) BindBuffer(0x88EC, (GLuint)saved->unpack_buf);
}

static void Present(void) {
  GlSaved saved;
  SaveGl(&saved);
  int ww, wh;
  SDL_GL_GetDrawableSize(g_window, &ww, &wh);
  gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
  glViewport(0, 0, ww, wh);
  glDisable(GL_SCISSOR_TEST);
  glClearColor(0, 0, 0, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  // The PSP screen's shape (480x272), as big as fits, centred. The menu has the same shape.
  int dw = ww, dh = ww * 272 / 480;
  if (dh > wh) { dh = wh; dw = wh * 480 / 272; }
  int dx = (ww - dw) / 2, dy = (wh - dh) / 2;
  if (g_paused) {
    DrawMenu();
    UploadMenu(&saved);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, g_ui_fbo);
    // The menu image is top row first: flip it while blitting.
    gl.BlitFramebuffer(0, 0, kUiPW, kUiPH, dx, dy + dh, dx + dw, dy, GL_COLOR_BUFFER_BIT, GL_LINEAR);
  } else if (g_have_frame) {
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, g_fbo);
    if (g_hw.bottom_left_origin)
      gl.BlitFramebuffer(0, 0, g_frame_w, g_frame_h, dx, dy, dx + dw, dy + dh, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    else
      gl.BlitFramebuffer(0, 0, g_frame_w, g_frame_h, dx, dy + dh, dx + dw, dy, GL_COLOR_BUFFER_BIT, GL_LINEAR);
  }
  SDL_GL_SwapWindow(g_window);
  RestoreGl(&saved);
}

static void DropPauseState(void) {
  free(g_pause_state);
  g_pause_state = NULL;
}

static bool g_res_pending;  // resolution changed in the pause menu, applied on close
static int g_pending_load;  // "Carregar estado" on the start menu: frames left to retry once booted
static bool StartCore(void);

// Opens (true) or closes (false) the menu. Closing it the first time boots the game.
static void SetPaused(bool paused) {
  if (paused == g_paused)
    return;
  if (paused) {
    GlSaved saved;
    SaveGl(&saved);
    CaptureMenuBackground();
    RestoreGl(&saved);
    g_screen = kScreen_Main;
    g_item = 0;
    g_waiting_for_key = false;
    // Keep the music going (quieter): the game runs with no input behind the menu and is
    // put back to this exact moment when the menu closes.
    DropPauseState();
    g_pause_state_size = retro_serialize_size();
    g_pause_state = g_pause_state_size ? malloc(g_pause_state_size) : NULL;
    if (!g_pause_state || !retro_serialize(g_pause_state, g_pause_state_size))
      DropPauseState();
  } else {
    SaveSettings();
    if (!g_started) {
      if (!StartCore()) {
        g_quit = true;
        return;
      }
      g_started = true;
    } else if (g_pause_state) {
      retro_unserialize(g_pause_state, g_pause_state_size);
    }
    DropPauseState();
    if (g_res_pending) {
      g_res_pending = false;
      g_vars_changed = true;  // the core picks it up on its next frame
    }
  }
  g_paused = paused;
  UpdateAudioVolume();
  if (g_audio_dev) {
    SDL_ClearQueuedAudio(g_audio_dev);
    SDL_PauseAudioDevice(g_audio_dev, paused && !g_pause_state);
  }
}

// True while the game should advance: playing, or paused with the music still running.
static bool GameRuns(void) {
  return g_started && (!g_paused || g_pause_state != NULL);
}

enum { kNav_Up, kNav_Down, kNav_Left, kNav_Right, kNav_Ok, kNav_Back };

static void MenuNavigate(int nav) {
  if (g_screen == kScreen_Main) {
    int items[kItem_Max], n = MenuItems(items);
    if (g_item >= n) g_item = n - 1;
    int item = items[g_item];
    bool change = nav == kNav_Left || nav == kNav_Right || nav == kNav_Ok;
    int step = nav == kNav_Left ? -1 : 1;
    if (nav == kNav_Up) g_item = (g_item + n - 1) % n;
    else if (nav == kNav_Down) g_item = (g_item + 1) % n;
    else if (nav == kNav_Back) { if (g_started) SetPaused(false); }
    else if (item == kItem_Volume && change) {
      int v = g_cfg.volume + step * 10;
      if (nav == kNav_Ok && v > 100) v = 0;
      g_cfg.volume = v < 0 ? 0 : v > 100 ? 100 : v;
      UpdateAudioVolume();
      SaveSettings();
    } else if (item == kItem_Language && change) {
      g_cfg.lang = !g_cfg.lang;
      SaveSettings();
    } else if (item == kItem_GameLanguage && change) {
      int count = ListCount(GAME_LANGS);
      g_cfg.game_lang = (g_cfg.game_lang + step + count) % count;
      SaveSettings();
    } else if (item == kItem_Resolution && change) {
      g_cfg.res = (g_cfg.res + step + kNumResolutions) % kNumResolutions;
      // The core rebuilds its GL context for a new resolution: do it once the menu closes,
      // not under the paused game.
      if (g_started && g_paused) g_res_pending = true;
      else g_vars_changed = true;
      SaveSettings();
    } else if (item == kItem_Fullscreen && change) {
      g_cfg.fullscreen = !g_cfg.fullscreen;
      ApplyFullscreen();
      SaveSettings();
    } else if (nav == kNav_Ok) {
      switch (item) {
      case kItem_Play: SetPaused(false); break;
      case kItem_Controls: g_screen = kScreen_Controls; g_ctl_item = 0; break;
      case kItem_Save: SaveState(); break;
      case kItem_Load:
        if (!g_started) {
          g_pending_load = 600;  // the core needs a moment to boot before a state can go in
        } else if (LoadState()) {
          DropPauseState();  // don't go back to the paused moment, keep the loaded one
        } else {
          break;
        }
        SetPaused(false);
        break;
      case kItem_Quit: g_quit = true; break;
      }
    }
  } else {
    if (nav == kNav_Up) g_ctl_item = (g_ctl_item + kCtlRows - 1) % kCtlRows;
    else if (nav == kNav_Down) g_ctl_item = (g_ctl_item + 1) % kCtlRows;
    else if (nav == kNav_Back) { g_screen = kScreen_Main; SaveSettings(); }
    else if (nav == kNav_Ok) {
      if (g_ctl_item < kNumInputs) g_waiting_for_key = true;
      else if (g_ctl_item == kNumInputs) memcpy(g_cfg.keys, kDefaultKeys, sizeof(kDefaultKeys));
      else { g_screen = kScreen_Main; SaveSettings(); }
    }
  }
}

static void MenuKey(SDL_Keycode key) {
  if (g_waiting_for_key) {
    g_waiting_for_key = false;
    if (key == SDLK_ESCAPE || key == SDLK_F5 || key == SDLK_F9 || key == SDLK_F11)
      return;
    if (key == SDLK_DELETE) {
      g_cfg.keys[g_ctl_item] = SDLK_UNKNOWN;
      SaveSettings();
      return;
    }
    // A key does one thing: whatever used it before takes this input's old key.
    for (int i = 0; i < kNumInputs; i++)
      if (i != g_ctl_item && g_cfg.keys[i] == key)
        g_cfg.keys[i] = g_cfg.keys[g_ctl_item];
    g_cfg.keys[g_ctl_item] = key;
    SaveSettings();
    return;
  }
  switch (key) {
  case SDLK_UP: MenuNavigate(kNav_Up); break;
  case SDLK_DOWN: MenuNavigate(kNav_Down); break;
  case SDLK_LEFT: MenuNavigate(kNav_Left); break;
  case SDLK_RIGHT: MenuNavigate(kNav_Right); break;
  case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: MenuNavigate(kNav_Ok); break;
  case SDLK_ESCAPE: case SDLK_BACKSPACE: MenuNavigate(kNav_Back); break;
  default:
    // The player's own keys drive the menu too (WASD by default).
    if (key == g_cfg.keys[kStickUp]) MenuNavigate(kNav_Up);
    else if (key == g_cfg.keys[kStickDown]) MenuNavigate(kNav_Down);
    else if (key == g_cfg.keys[kStickLeft]) MenuNavigate(kNav_Left);
    else if (key == g_cfg.keys[kStickRight]) MenuNavigate(kNav_Right);
    else if (key == g_cfg.keys[kCross]) MenuNavigate(kNav_Ok);
    else if (key == g_cfg.keys[kCircle]) MenuNavigate(kNav_Back);
  }
}

static void MenuPad(int button) {
  if (g_waiting_for_key)
    return;
  switch (button) {
  case SDL_CONTROLLER_BUTTON_DPAD_UP: MenuNavigate(kNav_Up); break;
  case SDL_CONTROLLER_BUTTON_DPAD_DOWN: MenuNavigate(kNav_Down); break;
  case SDL_CONTROLLER_BUTTON_DPAD_LEFT: MenuNavigate(kNav_Left); break;
  case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: MenuNavigate(kNav_Right); break;
  case SDL_CONTROLLER_BUTTON_A: case SDL_CONTROLLER_BUTTON_START: MenuNavigate(kNav_Ok); break;
  case SDL_CONTROLLER_BUTTON_B: case SDL_CONTROLLER_BUTTON_GUIDE: MenuNavigate(kNav_Back); break;
  }
}

static bool CreateWindowAndGl(bool hidden) {
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
  g_window = SDL_CreateWindow(GAME_TITLE, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1088, 618,
                              SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI |
                              (hidden ? SDL_WINDOW_HIDDEN : 0));
  if (!g_window)
    return false;
  g_gl = SDL_GL_CreateContext(g_window);
  if (!g_gl)
    return false;
  SDL_GL_MakeCurrent(g_window, g_gl);
  SDL_GL_SetSwapInterval(0);
  if (!LoadGl())
    return false;
  return CreateFbo(1920, 1088);
}

// Boots the core on the UMD (on "Jogar": the intro starts here).
static double g_core_fps = 60.0 / 1.001;
static int g_core_rate = 44100;

static bool StartCore(void) {
  LOG_STEP("ligando o nucleo");
  retro_init();
  struct retro_game_info game = { g_disc_for_core, NULL, 0, NULL };
  if (!retro_load_game(&game)) {
    ShowError("Não consegui iniciar o jogo (a imagem do UMD pode estar corrompida).");
    return false;
  }
  retro_set_controller_port_device(0, RETRO_DEVICE_JOYPAD);
  if (!g_hw.context_reset) {
    ShowError("O núcleo do PSP não conseguiu usar o OpenGL.");
    return false;
  }
  g_hw.context_reset();
  struct retro_system_av_info av;
  retro_get_system_av_info(&av);
  if (av.timing.fps > 1) g_core_fps = av.timing.fps;
  if (av.timing.sample_rate > 1000) g_core_rate = (int)(av.timing.sample_rate + 0.5);
  return true;
}

// ---------------------------------------------------------------- self test (Linux)

static void SaveShot(const char *out, int frame) {
  if (!g_have_frame)
    return;
  int w = g_frame_w, h = g_frame_h;
  uint8_t *px = (uint8_t *)malloc((size_t)w * h * 4);
  gl.BindFramebuffer(GL_READ_FRAMEBUFFER, g_fbo);
  glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
  gl.BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
  SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ABGR8888);
  for (int y = 0; y < h; y++) {
    int sy = g_hw.bottom_left_origin ? h - 1 - y : y;
    memcpy((uint8_t *)s->pixels + (size_t)y * s->pitch, px + (size_t)sy * w * 4, (size_t)w * 4);
  }
  char path[600];
  snprintf(path, sizeof(path), "%s_%05d.bmp", out, frame);
  SDL_SaveBMP(s, path);
  SDL_FreeSurface(s);
  free(px);
}

static void SaveMenuShot(const char *out, const char *name) {
  DrawMenu();
  SDL_Surface *sf = SDL_CreateRGBSurfaceWithFormatFrom(g_ui, kUiPW, kUiPH, 32, kUiPW * 4, SDL_PIXELFORMAT_ABGR8888);
  char path[600];
  snprintf(path, sizeof(path), "%s_%s.bmp", out, name);
  SDL_SaveBMP(sf, path);
  SDL_FreeSurface(sf);
}

// Script: "frame:keys,frame:keys" pressing buttons from that frame until the next entry:
// X, Q (square), O (circle), T (triangle), S (Start), E (Select), 1/2 (L/R), U/D/L/R (stick).
static uint32_t ScriptedJoy(const char *script, int frame, int16_t *ax, int16_t *ay) {
  uint32_t j = 0;
  *ax = *ay = 0;
  if (!script)
    return 0;
  const char *p = script, *cur = NULL;
  while (*p) {
    int f = atoi(p);
    const char *colon = strchr(p, ':');
    if (!colon || f > frame)
      break;
    cur = colon + 1;
    p = strchr(colon, ',');
    if (!p)
      break;
    p++;
  }
  for (; cur && *cur && *cur != ','; cur++) {
    switch (*cur) {
    case 'X': j |= BIT(B); break;
    case 'Q': j |= BIT(Y); break;
    case 'O': j |= BIT(A); break;
    case 'T': j |= BIT(X); break;
    case 'S': j |= BIT(START); break;
    case 'E': j |= BIT(SELECT); break;
    case '1': j |= BIT(L); break;
    case '2': j |= BIT(R); break;
    case 'U': *ay = -32767; break;
    case 'D': *ay = 32767; break;
    case 'L': *ax = -32767; break;
    case 'R': *ax = 32767; break;
    }
  }
  return j;
}


// Menu test: every item of the pause menu, driven as the player would.
static void TestFrames(int n) {
  for (int i = 0; i < n && !g_core_shutdown; i++) {
    g_joy = 0;
    SDL_Delay(16);
    if (GameRuns()) retro_run();
  }
}

static bool TestSelect(int want) {
  int items[kItem_Max], n = MenuItems(items);
  for (int i = 0; i < n; i++)
    if (items[i] == want) { g_item = i; return true; }
  fprintf(stderr, "[menu] item %d nao esta no menu\n", want);
  return false;
}

static int RunMenuTest(const char *out) {
  int fails = 0;
#define CHECK(c, what) do { bool ok_ = (c); fprintf(stderr, "[menu] %-44s %s\n", what, ok_ ? "ok" : "FALHOU"); if (!ok_) fails++; } while (0)
  // Resolution: every step, in the pause menu (applied on close) and during play.
  for (int k = 0; k < kNumResolutions + 1; k++) {
    SetPaused(true);
    TestFrames(10);
    TestSelect(kItem_Resolution);
    MenuNavigate(kNav_Right);
    TestFrames(20);
    MenuNavigate(kNav_Back);
    TestFrames(60);
    char what[64];
    snprintf(what, sizeof(what), "resolucao no menu -> %s", kResolutions[g_cfg.res]);
    CHECK(!g_core_shutdown && !g_paused && g_have_frame, what);
  }
  for (int k = 0; k < kNumResolutions; k++) {
    g_cfg.res = (g_cfg.res + 1) % kNumResolutions;
    g_vars_changed = true;
    TestFrames(60);
    CHECK(!g_core_shutdown, "resolucao durante o jogo");
  }
  SetPaused(true);
  TestFrames(10);
  TestSelect(kItem_Resolution);
  MenuNavigate(kNav_Left);
  MenuNavigate(kNav_Left);
  SaveMenuShot(out, "menu-resolucao");
  MenuNavigate(kNav_Back);
  TestFrames(60);
  SaveShot(out, 90001);
  // Save and load a state.
  SetPaused(true);
  TestSelect(kItem_Save);
  MenuNavigate(kNav_Ok);
  CHECK(HaveSavedState(), "salvar estado");
  MenuNavigate(kNav_Back);
  TestFrames(60);
  SetPaused(true);
  TestSelect(kItem_Load);
  MenuNavigate(kNav_Ok);
  CHECK(!g_paused, "carregar estado (fecha o menu)");
  TestFrames(60);
  CHECK(!g_core_shutdown && g_have_frame, "jogo segue depois de carregar");
  // Volume, menu language, fullscreen.
  SetPaused(true);
  int vol = g_cfg.volume;
  TestSelect(kItem_Volume);
  MenuNavigate(kNav_Left);
  MenuNavigate(kNav_Right);
  MenuNavigate(kNav_Right);
  int expect = vol - 10 < 0 ? 0 : vol - 10;
  expect = expect + 20 > 100 ? 100 : expect + 20;
  CHECK(g_cfg.volume == expect, "volume");
  g_cfg.volume = vol;
  UpdateAudioVolume();
  int lang = g_cfg.lang;
  TestSelect(kItem_Language);
  MenuNavigate(kNav_Right);
  CHECK(g_cfg.lang != lang, "idioma do menu");
  SaveMenuShot(out, "menu-idioma");
  MenuNavigate(kNav_Right);
  TestSelect(kItem_Fullscreen);
  MenuNavigate(kNav_Ok);
  TestFrames(10);
  CHECK(g_cfg.fullscreen, "tela cheia liga");
  MenuNavigate(kNav_Ok);
  TestFrames(10);
  CHECK(!g_cfg.fullscreen, "tela cheia desliga");
  // Controls: remap, clear, restore defaults, back.
  TestSelect(kItem_Controls);
  MenuNavigate(kNav_Ok);
  CHECK(g_screen == kScreen_Controls, "abre controles");
  g_ctl_item = 0;
  MenuNavigate(kNav_Ok);
  MenuKey(SDLK_z);
  CHECK(g_cfg.keys[0] == SDLK_z, "trocar tecla");
  MenuNavigate(kNav_Ok);
  MenuKey(SDLK_DELETE);
  CHECK(g_cfg.keys[0] == SDLK_UNKNOWN, "apagar tecla (Delete)");
  g_ctl_item = kNumInputs;
  MenuNavigate(kNav_Ok);
  CHECK(!memcmp(g_cfg.keys, kDefaultKeys, sizeof(kDefaultKeys)), "restaurar padrao");
  SaveMenuShot(out, "menu-controles");
  g_ctl_item = kNumInputs + 1;
  MenuNavigate(kNav_Ok);
  CHECK(g_screen == kScreen_Main, "voltar dos controles");
  // Play closes the menu, Quit ends.
  TestSelect(kItem_Play);
  MenuNavigate(kNav_Ok);
  TestFrames(30);
  CHECK(!g_paused && !g_core_shutdown, "jogar (continuar)");
  SetPaused(true);
  TestSelect(kItem_Quit);
  MenuNavigate(kNav_Ok);
  CHECK(g_quit, "sair");
#undef CHECK
  fprintf(stderr, "[menu] %s\n", fails ? "HA FALHAS" : "tudo ok");
  return fails ? 1 : 0;
}

static int RunSelfTest(int frames, const char *out) {
  const char *every_env = getenv("PORTSROOM_TESTE_A_CADA");
  int every = every_env ? atoi(every_env) : 300;
  const char *script = getenv("PORTSROOM_TESTE_TECLAS");
  Uint32 t0 = SDL_GetTicks();
  SaveMenuShot(out, "inicio");  // the start menu, before the core boots
  g_paused = false;
  if (!StartCore())
    return 1;
  g_started = true;
  for (int i = 1; i <= frames; i++) {
    // Real time pacing: the core boots and emulates on its own threads.
    Uint32 due = t0 + (Uint32)(i * 1000.0 / g_core_fps);
    if ((Sint32)(due - SDL_GetTicks()) > 0)
      SDL_Delay(due - SDL_GetTicks());
    g_joy = ScriptedJoy(script, i, &g_ana[0], &g_ana[1]);
    retro_run();
    if (g_core_shutdown) {
      fprintf(stderr, "[teste] o núcleo não conseguiu iniciar o jogo\n");
      return 1;
    }
    if (every > 0 && i % every == 0) {
      SaveShot(out, i);
      fprintf(stderr, "[teste] frame %d, %.1f s\n", i, (SDL_GetTicks() - t0) / 1000.0);
    }
  }
  SaveShot(out, frames);
  // Pause menu and controls screen over the last frame; the game keeps running for the music
  // and closing the menu must put it back.
  for (int screen = 0; screen < 2; screen++) {
    SetPaused(true);
    fprintf(stderr, "[teste] pausa: estado %s (%zu bytes)\n", g_pause_state ? "guardado" : "FALHOU", g_pause_state_size);
    g_screen = screen;
    g_ctl_item = screen ? 6 : 0;
    for (int i = 0; i < 30 && GameRuns(); i++) {
      g_joy = 0;
      SDL_Delay(16);
      retro_run();
    }
    SaveMenuShot(out, screen ? "menu1" : "menu0");
    SetPaused(false);
  }
  for (int i = 0; i < 5; i++) {
    SDL_Delay(16);
    retro_run();
  }
  SaveShot(out, frames + 5);
  if (getenv("PORTSROOM_TESTE_MENU"))
    return RunMenuTest(out);
  return g_have_frame ? 0 : 1;
}

// ---------------------------------------------------------------- main

static void ChdirToExe(void) {
  char *base = SDL_GetBasePath();
  if (base) {
#ifdef _WIN32
    wchar_t wbase[MAX_PATH * 2];
    if (MultiByteToWideChar(CP_UTF8, 0, base, -1, wbase, MAX_PATH * 2))
      SetCurrentDirectoryW(wbase);
#else
    if (chdir(base) != 0) {}
#endif
    SDL_free(base);
  }
}

#ifdef _WIN32
// A log next to the .exe ("<GAME_TITLE>.log"): what happened, and where it crashed if it did.
static LONG WINAPI CrashFilter(EXCEPTION_POINTERS *e) {
  HMODULE exe = GetModuleHandleW(NULL);
  void *addr = e->ExceptionRecord->ExceptionAddress;
  fprintf(stderr, "\n[PortsRoom] FECHOU COM ERRO: codigo %08lx em %p (exe+0x%llx)\n",
          (unsigned long)e->ExceptionRecord->ExceptionCode, addr,
          (unsigned long long)((uintptr_t)addr - (uintptr_t)exe));
  fflush(stderr);
  return EXCEPTION_CONTINUE_SEARCH;
}

#include <signal.h>
static void AbortHandler(int sig) {
  fprintf(stderr, "\n[PortsRoom] FECHOU: abort (sinal %d), provavelmente uma excecao C++ nao tratada\n", sig);
  fflush(stderr);
}

// Before main, every exception (first chance) is logged: a crash in a constructor of the core
// may never reach the unhandled filter (stack overflow, fast fail).
static volatile LONG g_in_main;
static LONG WINAPI FirstChance(EXCEPTION_POINTERS *e) {
  DWORD code = e->ExceptionRecord->ExceptionCode;
  if (!g_in_main && code != 0x406D1388 && code != 0x40010006 && code != 0x4001000A) {
    void *addr = e->ExceptionRecord->ExceptionAddress;
    fprintf(stderr, "[PortsRoom] excecao antes do main: codigo %08lx em exe+0x%llx\n", (unsigned long)code,
            (unsigned long long)((uintptr_t)addr - (uintptr_t)GetModuleHandleW(NULL)));
    fflush(stderr);
  }
  return EXCEPTION_CONTINUE_SEARCH;
}

static void AtExitLog(void) {
  fprintf(stderr, "[PortsRoom] exit() chamado%s\n", g_in_main ? "" : " ANTES do main");
  fflush(stderr);
}

__attribute__((constructor(65535))) static void ConstructorsDone(void) {
  fprintf(stderr, "[PortsRoom] construtores ok\n");
}

// Runs before the core's C++ global constructors, so a crash there is logged too.
__attribute__((constructor(101))) static void OpenLog(void) {
  static bool done;
  if (done)
    return;
  done = true;
  wchar_t path[MAX_PATH * 2];
  DWORD n = GetModuleFileNameW(NULL, path, MAX_PATH * 2 - 8);
  if (!n || n >= MAX_PATH * 2 - 8)
    return;
  wchar_t *dot = wcsrchr(path, L'.');
  if (dot) wcscpy(dot, L".log");
  if (_wfreopen(path, L"w", stderr))
    setvbuf(stderr, NULL, _IONBF, 0);
  SetUnhandledExceptionFilter(CrashFilter);
  signal(SIGABRT, AbortHandler);
  AddVectoredExceptionHandler(1, FirstChance);
  atexit(AtExitLog);
  fprintf(stderr, "[PortsRoom] processo iniciou (antes dos construtores do nucleo)\n");
}
#else
static void OpenLog(void) {}
#endif

int main(int argc, char **argv) {
  OpenLog();
#ifdef _WIN32
  g_in_main = 1;
#endif
  LOG_STEP("main");
  int test_frames = 0;
  const char *test_out = NULL, *cmdline_disc = NULL;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--embutir") && i + 2 < argc) {
      return EmbedDisc(argv[i + 1], argv[i + 2]);
    } else if (!strcmp(argv[i], "--teste") && i + 2 < argc) {
      test_frames = atoi(argv[i + 1]);
      test_out = argv[i + 2];
      i += 2;
    } else {
      cmdline_disc = argv[i];
    }
  }
  if (test_frames)
    SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
  else
    ChdirToExe();
#ifdef _WIN32
  g_quiet_log = false;  // everything goes to the .log file
#else
  g_quiet_log = !test_frames;
#endif
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
    fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
    return 1;
  }
  LoadSettings();
  LOG_STEP("procurando o UMD");
  if (EmbeddedDisc(g_disc_for_core, sizeof(g_disc_for_core))) {
    // The game is inside the .exe: nothing to look for, nothing to ask.
  } else {
    if (!FindDisc(cmdline_disc))
      return 1;
    snprintf(g_disc_for_core, sizeof(g_disc_for_core), "%s",
             cmdline_disc && TryDisc(cmdline_disc) ? cmdline_disc : g_cfg.disc_path);
    MakeAbsolute(g_disc_for_core, sizeof(g_disc_for_core));
  }
  fprintf(stderr, "[PortsRoom] UMD: %s\n", g_disc_for_core);
  MKDIR(SAVE_DIR);
  MKDIR(SYSTEM_DIR);
  if (!UnpackSystemFiles()) {
    ShowError("Não consegui criar a pasta \"sistema\" ao lado do jogo (falta de espaço ou de permissão?).");
    return 1;
  }
  {
    char *base = test_frames ? NULL : SDL_GetBasePath();
    char cwd[900] = "";
    if (!base) {
#ifndef _WIN32
      if (!getcwd(cwd, sizeof(cwd))) cwd[0] = 0;
      size_t l = strlen(cwd);
      if (l && l + 1 < sizeof(cwd)) { cwd[l] = '/'; cwd[l + 1] = 0; }
#endif
    }
    snprintf(g_save_dir_abs, sizeof(g_save_dir_abs), "%s%s", base ? base : cwd, SAVE_DIR);
    snprintf(g_system_dir_abs, sizeof(g_system_dir_abs), "%s%s", base ? base : cwd, SYSTEM_DIR);
    SDL_free(base);
  }
  LOG_STEP("arquivos do sistema ok");
  g_audio_volume_percent = g_cfg.volume;

  retro_set_environment(EnvCallback);
  retro_set_video_refresh(VideoCallback);
  retro_set_audio_sample(AudioSampleCallback);
  retro_set_audio_sample_batch(AudioBatchCallback);
  retro_set_input_poll(InputPollCallback);
  retro_set_input_state(InputStateCallback);
  if (!CreateWindowAndGl(test_frames != 0)) {
    char msg[512];
    snprintf(msg, sizeof(msg), "Não consegui abrir o OpenGL 3.3 (atualize o driver de vídeo).\n\n%s", SDL_GetError());
    ShowError(msg);
    return 1;
  }
  LOG_STEP("janela e OpenGL ok");
  FillStartBackground();

  if (test_frames) {
    int r = RunSelfTest(test_frames, test_out);
    if (!g_core_shutdown) {
      retro_unload_game();
      retro_deinit();
    }
    SDL_Quit();
    return r;
  }

  ApplyFullscreen();
  SDL_AudioSpec want = { 0 }, have;
  want.freq = g_core_rate;
  want.format = AUDIO_S16SYS;
  want.channels = 2;
  want.samples = 1024;
  g_audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
  UpdateAudioVolume();
  OpenGamepad();

  const Uint32 bytes_per_second = (Uint32)want.freq * 4;
  const Uint64 freq = SDL_GetPerformanceFrequency();
  Uint64 next = SDL_GetPerformanceCounter();

  while (!g_quit) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
      switch (ev.type) {
      case SDL_QUIT: g_quit = true; break;
      case SDL_KEYDOWN: {
        SDL_Keycode key = ev.key.keysym.sym;
        if (ev.key.repeat && !g_paused)
          break;
        if ((key == SDLK_RETURN && (ev.key.keysym.mod & KMOD_ALT)) || key == SDLK_F11) {
          g_cfg.fullscreen = !g_cfg.fullscreen;
          ApplyFullscreen();
          SaveSettings();
        } else if (g_paused) {
          MenuKey(key);
        } else if (key == SDLK_ESCAPE) {
          SetPaused(true);
        } else if (key == SDLK_F5) {
          SaveState();
        } else if (key == SDLK_F9) {
          LoadState();
        }
        break;
      }
      case SDL_CONTROLLERBUTTONDOWN:
        if (g_paused)
          MenuPad(ev.cbutton.button);
        else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE)
          SetPaused(true);
        break;
      case SDL_CONTROLLERDEVICEADDED:
        OpenGamepad();
        break;
      case SDL_CONTROLLERDEVICEREMOVED:
        if (g_pad && !SDL_GameControllerGetAttached(g_pad)) {
          SDL_GameControllerClose(g_pad);
          g_pad = NULL;
          OpenGamepad();
        }
        break;
      }
    }
    if (g_quit)
      break;

    if (GameRuns()) {
      if (g_paused) {
        g_joy = 0;  // paused with the music on: the game gets no input
        memset(g_ana, 0, sizeof(g_ana));
      } else {
        ReadInput();
      }
      retro_run();
      if (g_core_shutdown) {
        ShowError("Não consegui iniciar o jogo. A imagem do UMD pode estar corrompida ou incompleta.");
        break;
      }
      if (g_pending_load > 0) {
        bool had;
        if (LoadStateQuiet(&had)) {
          g_pending_load = 0;
          Status(TR("Estado carregado", "State loaded"));
        } else if (--g_pending_load == 0 || !had) {
          g_pending_load = 0;
          Status(TR("Não consegui carregar o estado", "Could not load the state"));
        }
      }
    }
    Present();
    UpdateTitle();

    // Keep the audio queue short; drop it if it ever piles up.
    if (g_audio_dev && SDL_GetQueuedAudioSize(g_audio_dev) > bytes_per_second / 4)
      SDL_ClearQueuedAudio(g_audio_dev);

    // Pace to the PSP frame rate, letting the audio queue nudge us so sound never starves.
    double frame_seconds = 1.0 / g_core_fps;
    next += (Uint64)(frame_seconds * freq);
    Uint64 now = SDL_GetPerformanceCounter();
    if (g_audio_dev && GameRuns()) {
      Uint32 queued = SDL_GetQueuedAudioSize(g_audio_dev);
      double target = bytes_per_second * frame_seconds * 4;
      if (queued < target * 0.5)
        next -= (Uint64)(freq * frame_seconds * 0.05);
      else if (queued > target * 1.5)
        next += (Uint64)(freq * frame_seconds * 0.05);
    }
    if ((Sint64)(next - now) > 0) {
      Uint64 wait_ms = (next - now) * 1000 / freq;
      if (wait_ms > 1)
        SDL_Delay((Uint32)(wait_ms - 1));
      while ((Sint64)(next - SDL_GetPerformanceCounter()) > 0) {}
    } else if ((Sint64)(now - next) > (Sint64)freq / 4) {
      next = now;
    }
  }

  SaveSettings();
  if (g_pad)
    SDL_GameControllerClose(g_pad);
  if (g_audio_dev)
    SDL_CloseAudioDevice(g_audio_dev);
  if (g_started && !g_core_shutdown) {
    retro_unload_game();
    retro_deinit();
  }
  SDL_Quit();
  return 0;
}
