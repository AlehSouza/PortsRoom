// PortsRoom: shared frontend for SNES games ported with an embedded core.
// Each game passes its own settings through a header (-include game.h, see GAME_* below).
//
// One executable: an SDL2 frontend with the PortsRoom start/pause menu, and the snes9x
// core (libretro API, linked statically) running the player's own ROM inside it.
// - The menu is the first screen: the game (and its intro) only starts on "Jogar".
// - Esc (or the gamepad Guide button) pauses the game and opens the menu again. The picture
//   freezes behind it and the music keeps playing at a lower volume (only the sound chip runs;
//   the exact paused state is restored before the game continues).
// - Salvar/Carregar: 3 save-state slots. Controles: keyboard for player 1 and player 2.
// - Settings live in "<GAME_TITLE>.ini" next to the .exe; saves in saves/.
// The public build carries no game data: it uses a ROM next to the .exe or asks for one.
// The private build (PORTSROOM_EMBED_ROM) carries the owner's ROM and must never be published.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdarg.h>
#include <time.h>
#include <sys/stat.h>
#include <SDL.h>
#include "libretro.h"
#include "font8x8_basic.h"
#include "font8x8_ext_latin.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#include <unistd.h>
#define MKDIR(p) mkdir(p, 0755)
#endif

// Per-game settings (from the game's game.h):
//   GAME_TITLE       window title, .ini name and dialog texts
//   GAME_ROM_TITLE   start of the internal cartridge name (header at $7FC0 or $FFC0)
//   GAME_MENU_BIG    big line of the start menu; GAME_MENU_SMALL the line under it ("" for none)
//   GAME_ACCENT      menu title colour (ARGB); GAME_BORDER box border colour (ARGB)
#ifndef GAME_TITLE
#error "Build with -include <game>/src/game.h"
#endif
#define INI_NAME GAME_TITLE ".ini"
#define SAVE_DIR "saves"

void portsroom_run_audio_only(void);

#ifdef PORTSROOM_EMBED_ROM
extern const unsigned char portsroom_rom[], portsroom_rom_end[];
#endif

// ---------------------------------------------------------------- settings

enum { kNumButtons = 12, kNumPlayers = 2 };
// Order shown in the menu and stored in the ini.
static const char *const kButtonNames[kNumButtons] = {
  "Cima", "Baixo", "Esquerda", "Direita", "Select", "Start", "A", "B", "X", "Y", "L", "R",
};
static const char *const kButtonIniKeys[kNumButtons] = {
  "Cima", "Baixo", "Esquerda", "Direita", "Select", "Start", "A", "B", "X", "Y", "L", "R",
};
static const int kButtonToRetro[kNumButtons] = {
  RETRO_DEVICE_ID_JOYPAD_UP, RETRO_DEVICE_ID_JOYPAD_DOWN, RETRO_DEVICE_ID_JOYPAD_LEFT,
  RETRO_DEVICE_ID_JOYPAD_RIGHT, RETRO_DEVICE_ID_JOYPAD_SELECT, RETRO_DEVICE_ID_JOYPAD_START,
  RETRO_DEVICE_ID_JOYPAD_A, RETRO_DEVICE_ID_JOYPAD_B, RETRO_DEVICE_ID_JOYPAD_X,
  RETRO_DEVICE_ID_JOYPAD_Y, RETRO_DEVICE_ID_JOYPAD_L, RETRO_DEVICE_ID_JOYPAD_R,
};
// Player 1: WASD + J/K/U/I (fire is Y = J). Player 2: arrows + numeric keypad.
static const SDL_Keycode kDefaultKeys[kNumPlayers][kNumButtons] = {
  { SDLK_w, SDLK_s, SDLK_a, SDLK_d, SDLK_TAB, SDLK_RETURN, SDLK_i, SDLK_k, SDLK_u, SDLK_j, SDLK_q, SDLK_e },
  { SDLK_UP, SDLK_DOWN, SDLK_LEFT, SDLK_RIGHT, SDLK_KP_PLUS, SDLK_KP_ENTER,
    SDLK_KP_5, SDLK_KP_2, SDLK_KP_4, SDLK_KP_1, SDLK_KP_7, SDLK_KP_9 },
};

typedef struct Settings {
  int volume;  // 0..100
  bool fullscreen;
  int window_scale;
  SDL_Keycode keys[kNumPlayers][kNumButtons];
  char rom_path[1024];
} Settings;

static Settings g_cfg;

static void ResetKeys(int player) {
  memcpy(g_cfg.keys[player], kDefaultKeys[player], sizeof(kDefaultKeys[player]));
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
  g_cfg.window_scale = 3;
  ResetKeys(0);
  ResetKeys(1);
  g_cfg.rom_path[0] = 0;
  FILE *f = fopen(INI_NAME, "rb");
  if (!f)
    return;
  char line[1200], section[64] = "";
  while (fgets(line, sizeof(line), f)) {
    char *s = Trim(line);
    if (*s == '#' || *s == ';' || *s == 0)
      continue;
    if (*s == '[') {
      snprintf(section, sizeof(section), "%s", s);
      continue;
    }
    char *eq = strchr(s, '=');
    if (!eq)
      continue;
    *eq = 0;
    char *key = Trim(s), *value = Trim(eq + 1);
    if (!strcmp(section, "[Som]") && !strcmp(key, "Volume")) {
      int v = atoi(value);
      g_cfg.volume = v < 0 ? 0 : v > 100 ? 100 : v;
    } else if (!strcmp(section, "[Video]") && !strcmp(key, "TelaCheia")) {
      g_cfg.fullscreen = atoi(value) != 0;
    } else if (!strcmp(section, "[Video]") && !strcmp(key, "Escala")) {
      int v = atoi(value);
      g_cfg.window_scale = v < 1 ? 1 : v > 8 ? 8 : v;
    } else if (!strcmp(section, "[ROM]") && !strcmp(key, "Caminho")) {
      snprintf(g_cfg.rom_path, sizeof(g_cfg.rom_path), "%s", value);
    } else if (!strcmp(section, "[Jogador1]") || !strcmp(section, "[Jogador2]")) {
      int p = section[8] - '1';
      for (int i = 0; i < kNumButtons; i++) {
        if (!strcmp(key, kButtonIniKeys[i])) {
          SDL_Keycode k = SDL_GetKeyFromName(value);
          if (k != SDLK_UNKNOWN)
            g_cfg.keys[p][i] = k;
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
  fprintf(f, "# " GAME_TITLE " (Port's Room). Tudo aqui também muda pelo menu (Esc).\r\n\r\n");
  fprintf(f, "[Som]\r\nVolume = %d\r\n\r\n", g_cfg.volume);
  fprintf(f, "[Video]\r\nTelaCheia = %d\r\n# Tamanho da janela (1 a 8 vezes a tela do Super Nintendo)\r\nEscala = %d\r\n\r\n",
          g_cfg.fullscreen ? 1 : 0, g_cfg.window_scale);
  for (int p = 0; p < kNumPlayers; p++) {
    fprintf(f, "[Jogador%d]\r\n", p + 1);
    for (int i = 0; i < kNumButtons; i++)
      fprintf(f, "%s = %s\r\n", kButtonIniKeys[i], SDL_GetKeyName(g_cfg.keys[p][i]));
    fprintf(f, "\r\n");
  }
  if (g_cfg.rom_path[0])
    fprintf(f, "[ROM]\r\nCaminho = %s\r\n", g_cfg.rom_path);
  fclose(f);
}

// ---------------------------------------------------------------- ROM

static uint8_t *g_rom;
static size_t g_rom_size;

static void ShowError(const char *msg) {
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, GAME_TITLE, msg, NULL);
}

// Accepts the cartridge (LoROM or HiROM), with or without the 512-byte copier header.
static bool RomLooksRight(const uint8_t *data, size_t size, size_t *offset) {
  *offset = (size % 1024 == 512) ? 512 : 0;
  static const size_t kHeaders[] = { 0x7fc0, 0xffc0 };
  for (int i = 0; i < 2; i++) {
    if (size - *offset < kHeaders[i] + 21)
      continue;
    const char *title = (const char *)data + *offset + kHeaders[i];
    if (strncmp(title, GAME_ROM_TITLE, strlen(GAME_ROM_TITLE)) == 0)
      return true;
  }
  return false;
}

static bool LoadRomFile(const char *path) {
  SDL_RWops *rw = SDL_RWFromFile(path, "rb");
  if (!rw)
    return false;
  Sint64 size = SDL_RWsize(rw);
  if (size <= 0 || size > 8 * 1024 * 1024) {
    SDL_RWclose(rw);
    return false;
  }
  uint8_t *data = (uint8_t *)malloc((size_t)size);
  bool ok = SDL_RWread(rw, data, 1, (size_t)size) == (size_t)size;
  SDL_RWclose(rw);
  size_t offset;
  if (!ok || !RomLooksRight(data, (size_t)size, &offset)) {
    free(data);
    return false;
  }
  g_rom_size = (size_t)size - offset;
  g_rom = (uint8_t *)malloc(g_rom_size);
  memcpy(g_rom, data + offset, g_rom_size);
  free(data);
  return true;
}

#if defined(_WIN32) && !defined(PORTSROOM_EMBED_ROM)
#define WIDE2(s) L##s
#define WIDE(s) WIDE2(s)
static bool Utf16ToUtf8(const wchar_t *in, char *out, int len) {
  return WideCharToMultiByte(CP_UTF8, 0, in, -1, out, len, NULL, NULL) > 0;
}

static bool FindRomNextToGame(void) {
  static const wchar_t *const kPatterns[] = { L"*.sfc", L"*.smc", L"*.swc", L"*.fig" };
  for (int i = 0; i < 4; i++) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(kPatterns[i], &fd);
    if (h == INVALID_HANDLE_VALUE)
      continue;
    do {
      char path[1024];
      if (Utf16ToUtf8(fd.cFileName, path, sizeof(path)) && LoadRomFile(path)) {
        FindClose(h);
        snprintf(g_cfg.rom_path, sizeof(g_cfg.rom_path), "%s", path);
        return true;
      }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
  }
  return false;
}

static bool AskForRom(void) {
  if (MessageBoxW(NULL,
      L"Bem-vindo ao Port's Room!\n\n"
      L"Este jogo não vem com os dados do cartucho. Na primeira vez, escolha a sua ROM de "
      L"\"" WIDE(GAME_TITLE) L"\" de Super Nintendo (arquivo .sfc ou .smc).\n\n"
      L"Isso só é feito uma vez: depois o jogo abre direto.",
      WIDE(GAME_TITLE), MB_OKCANCEL | MB_ICONINFORMATION) != IDOK)
    return false;
  for (;;) {
    wchar_t wpath[MAX_PATH * 2] = { 0 };
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrTitle = L"Escolha a sua ROM de " WIDE(GAME_TITLE);
    ofn.lpstrFilter = L"ROM de Super Nintendo (*.sfc;*.smc)\0*.sfc;*.smc;*.swc;*.fig\0Todos os arquivos\0*.*\0";
    ofn.lpstrFile = wpath;
    ofn.nMaxFile = MAX_PATH * 2;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    if (!GetOpenFileNameW(&ofn))
      return false;
    char path[1024];
    if (Utf16ToUtf8(wpath, path, sizeof(path)) && LoadRomFile(path)) {
      snprintf(g_cfg.rom_path, sizeof(g_cfg.rom_path), "%s", path);
      return true;
    }
    MessageBoxW(NULL, L"Esse arquivo não é a ROM de \"" WIDE(GAME_TITLE) L"\" de Super Nintendo. "
                L"Escolha outro.", WIDE(GAME_TITLE), MB_ICONWARNING);
  }
}
#endif

static bool FindRom(const char *cmdline_rom) {
#ifdef PORTSROOM_EMBED_ROM
  (void)cmdline_rom;
  (void)LoadRomFile;
  g_rom_size = (size_t)(portsroom_rom_end - portsroom_rom);
  g_rom = (uint8_t *)malloc(g_rom_size);
  memcpy(g_rom, portsroom_rom, g_rom_size);
  return true;
#else
  if (cmdline_rom && LoadRomFile(cmdline_rom))
    return true;
  if (g_cfg.rom_path[0] && LoadRomFile(g_cfg.rom_path))
    return true;
#ifdef _WIN32
  if (FindRomNextToGame() || AskForRom()) {
    SaveSettings();
    return true;
  }
  return false;
#else
  ShowError("Passe a ROM de " GAME_TITLE " na linha de comando.");
  return false;
#endif
#endif
}

// ---------------------------------------------------------------- libretro glue

static uint16_t g_frame[512 * 480];  // last frame, RGB565
static int g_frame_w = 256, g_frame_h = 224;
static bool g_frame_dirty;
static uint16_t g_pad_state[kNumPlayers];  // RETRO_DEVICE_ID_JOYPAD_* bits
static SDL_AudioDeviceID g_audio_dev;
static int g_audio_volume_percent = 80;
static const char *g_save_dir_abs;

static void LogCallback(enum retro_log_level level, const char *fmt, ...) {
  if (level < RETRO_LOG_WARN)
    return;
  va_list ap;
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
}

static bool EnvCallback(unsigned cmd, void *data) {
  switch (cmd) {
  case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
    return *(const enum retro_pixel_format *)data == RETRO_PIXEL_FORMAT_RGB565;
  case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
  case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
    *(const char **)data = g_save_dir_abs;
    return true;
  case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
    ((struct retro_log_callback *)data)->log = LogCallback;
    return true;
  case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
    return true;
  case RETRO_ENVIRONMENT_GET_CAN_DUPE:
    *(bool *)data = true;
    return true;
  default:
    return false;
  }
}

static void VideoCallback(const void *data, unsigned width, unsigned height, size_t pitch) {
  if (!data)
    return;  // duplicated frame
  if (width > 512) width = 512;
  if (height > 480) height = 480;
  for (unsigned y = 0; y < height; y++)
    memcpy(g_frame + y * width, (const uint8_t *)data + y * pitch, width * 2);
  g_frame_w = (int)width;
  g_frame_h = (int)height;
  g_frame_dirty = true;
}

static size_t AudioBatchCallback(const int16_t *data, size_t frames) {
  if (!g_audio_dev)
    return frames;
  static int16_t buf[4096 * 2];
  size_t n = frames > 4096 ? 4096 : frames;
  int vol = g_audio_volume_percent;
  for (size_t i = 0; i < n * 2; i++)
    buf[i] = (int16_t)(data[i] * vol / 100);
  SDL_QueueAudio(g_audio_dev, buf, (Uint32)(n * 4));
  return frames;
}

static void AudioSampleCallback(int16_t left, int16_t right) {
  int16_t s[2] = { left, right };
  AudioBatchCallback(s, 1);
}

static void InputPollCallback(void) {}

static int16_t InputStateCallback(unsigned port, unsigned device, unsigned index, unsigned id) {
  (void)index;
  if (port >= kNumPlayers || device != RETRO_DEVICE_JOYPAD)
    return 0;
  if (id == RETRO_DEVICE_ID_JOYPAD_MASK)
    return (int16_t)g_pad_state[port];
  return (g_pad_state[port] >> id) & 1;
}

// ---------------------------------------------------------------- menu state

enum { kScreen_Main, kScreen_Controls, kScreen_Slots };
enum { kItem_Play, kItem_Save, kItem_Load, kItem_Controls, kItem_Volume, kItem_Fullscreen, kItem_Quit, kItem_Max };
enum { kNumSlots = 3, kPausedVolumePercent = 35 };
// Controls screen rows: player selector, 12 buttons, reset, back.
enum { kCtl_Player = 0, kCtl_FirstButton = 1, kCtl_Reset = 1 + kNumButtons, kCtl_Back, kCtl_Count };

static bool g_menu_active = true, g_game_started, g_waiting_for_key, g_quit;
static int g_menu_screen, g_menu_item, g_ctl_item, g_ctl_player, g_slot_item;
static bool g_slot_saving;
static char g_toast[64];
static uint32_t g_toast_until;
static void *g_pause_state;  // exact game state when the pause menu opened
static size_t g_pause_state_size;
static SDL_Window *g_window;

static void ShowToast(const char *fmt, int n) {
  snprintf(g_toast, sizeof(g_toast), fmt, n);
  g_toast_until = SDL_GetTicks() + 2500;
}

static int MenuItems(int *items) {
  int n = 0;
  items[n++] = kItem_Play;
  if (g_game_started)
    items[n++] = kItem_Save;
  items[n++] = kItem_Load;
  items[n++] = kItem_Controls;
  items[n++] = kItem_Volume;
  items[n++] = kItem_Fullscreen;
  items[n++] = kItem_Quit;
  return n;
}

static void SlotPath(int slot, char *buf, size_t size) {
  snprintf(buf, size, SAVE_DIR "/slot%d.sav", slot + 1);
}

static bool SlotInfo(int slot, char *buf, size_t size) {
  char path[64];
  struct stat st;
  SlotPath(slot, path, sizeof(path));
  if (stat(path, &st) != 0)
    return false;
  time_t t = st.st_mtime;
  struct tm *tm = localtime(&t);
  if (tm)
    strftime(buf, size, "%d/%m %H:%M", tm);
  else
    snprintf(buf, size, "?");
  return true;
}

static void UpdateAudioVolume(void) {
  int v = g_cfg.volume;
  if (g_menu_active && g_game_started)
    v = v * kPausedVolumePercent / 100;
  g_audio_volume_percent = v;
}

// Puts the game back exactly where the pause menu froze it.
static void RestorePauseState(void) {
  if (g_pause_state)
    retro_unserialize(g_pause_state, g_pause_state_size);
}

static void DropPauseState(void) {
  free(g_pause_state);
  g_pause_state = NULL;
}

static void OpenPauseMenu(void) {
  g_menu_active = true;
  g_menu_screen = kScreen_Main;
  g_menu_item = 0;
  g_waiting_for_key = false;
  memset(g_pad_state, 0, sizeof(g_pad_state));
  DropPauseState();
  g_pause_state_size = retro_serialize_size();
  g_pause_state = malloc(g_pause_state_size);
  if (!retro_serialize(g_pause_state, g_pause_state_size))
    DropPauseState();
  UpdateAudioVolume();
}

static void CloseMenu(void) {
  if (g_game_started)
    RestorePauseState();
  DropPauseState();
  g_menu_active = false;
  g_game_started = true;
  g_waiting_for_key = false;
  memset(g_pad_state, 0, sizeof(g_pad_state));
  UpdateAudioVolume();
}

static bool WriteWholeFile(const char *path, const void *data, size_t size) {
  FILE *f = fopen(path, "wb");
  if (!f)
    return false;
  bool ok = fwrite(data, 1, size, f) == size;
  return fclose(f) == 0 && ok;
}

static void *ReadWholeFile(const char *path, size_t *size) {
  FILE *f = fopen(path, "rb");
  if (!f)
    return NULL;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  void *data = n > 0 ? malloc((size_t)n) : NULL;
  if (data && fread(data, 1, (size_t)n, f) != (size_t)n) {
    free(data);
    data = NULL;
  }
  fclose(f);
  *size = (size_t)n;
  return data;
}

static void UseSlot(int slot) {
  char path[64], info[32];
  SlotPath(slot, path, sizeof(path));
  if (g_slot_saving) {
    RestorePauseState();  // save the frozen moment, not the music-only frames after it
    size_t size = retro_serialize_size();
    void *data = malloc(size);
    bool ok = retro_serialize(data, size) && WriteWholeFile(path, data, size);
    free(data);
    ShowToast(ok ? "Jogo salvo no slot %d" : "Não deu para salvar no slot %d", slot + 1);
    g_menu_screen = kScreen_Main;
  } else if (!SlotInfo(slot, info, sizeof(info))) {
    ShowToast("O slot %d está vazio", slot + 1);
  } else {
    size_t size = 0;
    void *data = ReadWholeFile(path, &size);
    bool ok = data && retro_unserialize(data, size);
    free(data);
    if (!ok) {
      ShowToast("Não deu para carregar o slot %d", slot + 1);
      return;
    }
    ShowToast("Slot %d carregado", slot + 1);
    DropPauseState();  // the loaded state replaces the paused one
    g_menu_active = false;
    g_game_started = true;
    memset(g_pad_state, 0, sizeof(g_pad_state));
    UpdateAudioVolume();
  }
}

static void ApplyFullscreen(void) {
  SDL_SetWindowFullscreen(g_window, g_cfg.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
  SDL_ShowCursor(g_cfg.fullscreen ? SDL_DISABLE : SDL_ENABLE);
}

enum { kAct_Up, kAct_Down, kAct_Left, kAct_Right, kAct_Ok, kAct_Back };

static void NavigateSlots(int action) {
  switch (action) {
  case kAct_Up: g_slot_item = (g_slot_item + kNumSlots) % (kNumSlots + 1); break;
  case kAct_Down: g_slot_item = (g_slot_item + 1) % (kNumSlots + 1); break;
  case kAct_Back: g_menu_screen = kScreen_Main; break;
  case kAct_Ok:
    if (g_slot_item < kNumSlots)
      UseSlot(g_slot_item);
    else
      g_menu_screen = kScreen_Main;
    break;
  }
}

static void NavigateControls(int action) {
  switch (action) {
  case kAct_Up: g_ctl_item = (g_ctl_item + kCtl_Count - 1) % kCtl_Count; break;
  case kAct_Down: g_ctl_item = (g_ctl_item + 1) % kCtl_Count; break;
  case kAct_Left: case kAct_Right:
    if (g_ctl_item == kCtl_Player)
      g_ctl_player ^= 1;
    break;
  case kAct_Back: g_menu_screen = kScreen_Main; break;
  case kAct_Ok:
    if (g_ctl_item == kCtl_Player) {
      g_ctl_player ^= 1;
    } else if (g_ctl_item < kCtl_Reset) {
      g_waiting_for_key = true;
    } else if (g_ctl_item == kCtl_Reset) {
      ResetKeys(g_ctl_player);
      SaveSettings();
      ShowToast("Teclas do jogador %d restauradas", g_ctl_player + 1);
    } else {
      g_menu_screen = kScreen_Main;
    }
    break;
  }
}

static void Navigate(int action) {
  if (g_menu_screen == kScreen_Controls) {
    NavigateControls(action);
    return;
  }
  if (g_menu_screen == kScreen_Slots) {
    NavigateSlots(action);
    return;
  }
  int items[kItem_Max], n = MenuItems(items);
  if (g_menu_item >= n)
    g_menu_item = 0;
  int item = items[g_menu_item];
  switch (action) {
  case kAct_Up: g_menu_item = (g_menu_item + n - 1) % n; break;
  case kAct_Down: g_menu_item = (g_menu_item + 1) % n; break;
  case kAct_Left: case kAct_Right:
    if (item == kItem_Volume) {
      int v = g_cfg.volume + (action == kAct_Left ? -10 : 10);
      g_cfg.volume = v < 0 ? 0 : v > 100 ? 100 : v;
      UpdateAudioVolume();
      SaveSettings();
    } else if (item == kItem_Fullscreen) {
      g_cfg.fullscreen = !g_cfg.fullscreen;
      ApplyFullscreen();
      SaveSettings();
    }
    break;
  case kAct_Back:
    if (g_game_started)
      CloseMenu();
    break;
  case kAct_Ok:
    switch (item) {
    case kItem_Play: CloseMenu(); break;
    case kItem_Save: case kItem_Load:
      g_slot_saving = (item == kItem_Save);
      g_slot_item = 0;
      g_menu_screen = kScreen_Slots;
      break;
    case kItem_Controls: g_menu_screen = kScreen_Controls; g_ctl_item = 0; break;
    case kItem_Volume: Navigate(kAct_Right); break;
    case kItem_Fullscreen: Navigate(kAct_Right); break;
    case kItem_Quit: g_quit = true; break;
    }
    break;
  }
}

static void MenuHandleKey(SDL_Keycode key) {
  if (g_waiting_for_key) {
    g_waiting_for_key = false;
    if (key != SDLK_ESCAPE) {
      int b = g_ctl_item - kCtl_FirstButton;
      // A key belongs to one button only: take it away from wherever it was before.
      for (int p = 0; p < kNumPlayers; p++)
        for (int i = 0; i < kNumButtons; i++)
          if (g_cfg.keys[p][i] == key)
            g_cfg.keys[p][i] = SDLK_UNKNOWN;
      g_cfg.keys[g_ctl_player][b] = key;
      SaveSettings();
    }
    return;
  }
  switch (key) {
  case SDLK_UP: Navigate(kAct_Up); return;
  case SDLK_DOWN: Navigate(kAct_Down); return;
  case SDLK_LEFT: Navigate(kAct_Left); return;
  case SDLK_RIGHT: Navigate(kAct_Right); return;
  case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: Navigate(kAct_Ok); return;
  case SDLK_ESCAPE: case SDLK_BACKSPACE: Navigate(kAct_Back); return;
  }
  // The keys bound to player 1 also drive the menu (e.g. WASD).
  static const int kButtonToAction[kNumButtons] = {
    kAct_Up, kAct_Down, kAct_Left, kAct_Right, -1, kAct_Ok, kAct_Ok, kAct_Back, -1, kAct_Ok, -1, -1,
  };
  for (int i = 0; i < kNumButtons; i++) {
    if (kButtonToAction[i] >= 0 && key == g_cfg.keys[0][i]) {
      Navigate(kButtonToAction[i]);
      return;
    }
  }
}

static void MenuHandleGamepad(int button) {
  if (g_waiting_for_key) {
    if (button == SDL_CONTROLLER_BUTTON_B || button == SDL_CONTROLLER_BUTTON_BACK)
      g_waiting_for_key = false;
    return;
  }
  switch (button) {
  case SDL_CONTROLLER_BUTTON_DPAD_UP: Navigate(kAct_Up); break;
  case SDL_CONTROLLER_BUTTON_DPAD_DOWN: Navigate(kAct_Down); break;
  case SDL_CONTROLLER_BUTTON_DPAD_LEFT: Navigate(kAct_Left); break;
  case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: Navigate(kAct_Right); break;
  case SDL_CONTROLLER_BUTTON_A: case SDL_CONTROLLER_BUTTON_START: Navigate(kAct_Ok); break;
  case SDL_CONTROLLER_BUTTON_B: case SDL_CONTROLLER_BUTTON_BACK:
  case SDL_CONTROLLER_BUTTON_GUIDE: Navigate(kAct_Back); break;
  }
}

// Key name as shown in the menu (SDL names, a few in Portuguese).
static const char *KeyLabel(SDL_Keycode k) {
  static char buf[64];
  switch (k) {
  case SDLK_UNKNOWN: return "(nenhuma)";
  case SDLK_RETURN: return "Enter";
  case SDLK_KP_ENTER: return "Enter (num)";
  case SDLK_SPACE: return "Espaço";
  case SDLK_UP: return "Seta cima";
  case SDLK_DOWN: return "Seta baixo";
  case SDLK_LEFT: return "Seta esquerda";
  case SDLK_RIGHT: return "Seta direita";
  case SDLK_LSHIFT: return "Shift esq.";
  case SDLK_RSHIFT: return "Shift dir.";
  case SDLK_LCTRL: return "Ctrl esq.";
  case SDLK_RCTRL: return "Ctrl dir.";
  case SDLK_BACKSPACE: return "Backspace";
  }
  const char *name = SDL_GetKeyName(k);
  if (!strncmp(name, "Keypad ", 7)) {
    snprintf(buf, sizeof(buf), "%s (num)", name + 7);
    return buf;
  }
  return name;
}

// ---------------------------------------------------------------- drawing

enum { kUiW = 256, kUiH = 224, kUiScale = 2 };  // menu layout in SNES pixels, drawn at 2x
static uint32_t g_overlay[kUiW * kUiScale * kUiH * kUiScale];

static void UiFillRect(int x, int y, int w, int h, uint32_t argb) {
  for (int yy = y * kUiScale; yy < (y + h) * kUiScale; yy++) {
    if (yy < 0 || yy >= kUiH * kUiScale) continue;
    uint32_t *row = g_overlay + yy * kUiW * kUiScale;
    for (int xx = x * kUiScale; xx < (x + w) * kUiScale; xx++)
      if (xx >= 0 && xx < kUiW * kUiScale)
        row[xx] = argb;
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
  if (cp < 128) return font8x8_basic[cp];
  if (cp >= 0xA0 && cp <= 0xFF) return font8x8_ext_latin[cp - 0xA0];
  return font8x8_basic['?'];
}

static int TextWidth(const char *s, int size) {
  int n = 0;
  while (*s) { NextCodePoint(&s); n++; }
  return n * 8 * size;
}

// size = 1 draws 8x8 glyphs in SNES pixels (16x16 on screen). A dark shadow keeps text readable.
static int UiText(int x, int y, const char *s, uint32_t color, int size) {
  while (*s) {
    const char *g = GlyphFor(NextCodePoint(&s));
    for (int pass = 0; pass < 2; pass++) {
      uint32_t c = pass ? color : 0xff000000;
      int off = pass ? 0 : 1;
      for (int r = 0; r < 8; r++)
        for (int b = 0; b < 8; b++)
          if ((uint8_t)g[r] & (1 << b)) {
            int px = (x + b * size) * kUiScale + off, py = (y + r * size) * kUiScale + off;
            for (int dy = 0; dy < size * kUiScale; dy++)
              for (int dx = 0; dx < size * kUiScale; dx++) {
                int xx = px + dx, yy = py + dy;
                if (xx >= 0 && yy >= 0 && xx < kUiW * kUiScale && yy < kUiH * kUiScale)
                  g_overlay[yy * kUiW * kUiScale + xx] = c;
              }
          }
    }
    x += 8 * size;
  }
  return x;
}

static void DrawCentered(int y, const char *s, uint32_t color, int size) {
  UiText((kUiW - TextWidth(s, size)) / 2, y, s, color, size);
}

static void UiBox(int x, int y, int w, int h) {
  UiFillRect(x - 2, y - 2, w + 4, h + 4, GAME_BORDER);
  UiFillRect(x, y, w, h, 0xf01a0f2a);
}

static const uint32_t kWhite = 0xfff8f8f8, kYellow = 0xfff8d830, kGray = 0xff9890b0;

static void DrawMenu(void) {
  memset(g_overlay, 0, sizeof(g_overlay));
  bool toast = g_toast[0] && !SDL_TICKS_PASSED(SDL_GetTicks(), g_toast_until);
  if (g_menu_active)
    UiFillRect(0, 0, kUiW, kUiH, g_game_started ? 0xa0000000 : 0xff100818);

  if (g_menu_active && g_menu_screen == kScreen_Main) {
    int items[kItem_Max], n = MenuItems(items);
    int bw = 176, bh = 14 + n * 14, bx = (kUiW - bw) / 2;
    int by = g_game_started ? (kUiH - bh) / 2 + 8 : 92;
    if (g_game_started) {
      DrawCentered(by - 24, "Pausado", kYellow, 1);
    } else {
      int size = TextWidth(GAME_MENU_BIG, 3) <= kUiW - 8 ? 3 : 2;
      DrawCentered(size == 3 ? 22 : 30, GAME_MENU_BIG, GAME_ACCENT, size);
      DrawCentered(50, GAME_MENU_SMALL, GAME_ACCENT, 1);
      DrawCentered(66, "Port's Room", kGray, 1);
    }
    UiBox(bx, by, bw, bh);
    for (int i = 0; i < n; i++) {
      char label[48];
      switch (items[i]) {
      case kItem_Play: snprintf(label, sizeof(label), "%s", g_game_started ? "Continuar" : "Jogar"); break;
      case kItem_Save: snprintf(label, sizeof(label), "Salvar"); break;
      case kItem_Load: snprintf(label, sizeof(label), "Carregar"); break;
      case kItem_Controls: snprintf(label, sizeof(label), "Controles"); break;
      case kItem_Volume: snprintf(label, sizeof(label), "Volume    < %d >", g_cfg.volume); break;
      case kItem_Fullscreen: snprintf(label, sizeof(label), "Tela cheia < %s >", g_cfg.fullscreen ? "Sim" : "Não"); break;
      case kItem_Quit: snprintf(label, sizeof(label), "Sair do jogo"); break;
      }
      int y = by + 8 + i * 14;
      bool sel = (i == g_menu_item);
      if (sel)
        UiText(bx + 8, y, ">", kYellow, 1);
      UiText(bx + 22, y, label, sel ? kYellow : kWhite, 1);
    }
    if (!g_game_started)
      DrawCentered(kUiH - 14, "Esc pausa o jogo", kGray, 1);
  } else if (g_menu_active && g_menu_screen == kScreen_Slots) {
    int bw = 200, bh = 24 + (kNumSlots + 1) * 14, bx = (kUiW - bw) / 2, by = (kUiH - bh) / 2;
    UiBox(bx, by, bw, bh);
    DrawCentered(by + 6, g_slot_saving ? "Salvar" : "Carregar", kYellow, 1);
    for (int i = 0; i <= kNumSlots; i++) {
      int y = by + 22 + i * 14;
      bool sel = (i == g_slot_item);
      uint32_t color = sel ? kYellow : kWhite;
      if (sel)
        UiText(bx + 6, y, ">", kYellow, 1);
      if (i < kNumSlots) {
        char label[16], info[32];
        snprintf(label, sizeof(label), "Slot %d", i + 1);
        UiText(bx + 20, y, label, color, 1);
        bool used = SlotInfo(i, info, sizeof(info));
        UiText(bx + 84, y, used ? info : "vazio", used ? color : kGray, 1);
      } else {
        UiText(bx + 20, y, "Voltar", color, 1);
      }
    }
  } else if (g_menu_active && g_menu_screen == kScreen_Controls) {
    int row = 11, bw = 236, bh = 8 + kCtl_Count * row + 4, bx = (kUiW - bw) / 2, by = (kUiH - bh) / 2;
    UiBox(bx, by, bw, bh);
    for (int i = 0; i < kCtl_Count; i++) {
      int y = by + 6 + i * row + (i > 0 ? 3 : 0);
      bool sel = (i == g_ctl_item);
      uint32_t color = sel ? kYellow : kWhite;
      if (sel)
        UiText(bx + 4, y, ">", kYellow, 1);
      if (i == kCtl_Player) {
        char label[40];
        snprintf(label, sizeof(label), "Controles  < Jogador %d >", g_ctl_player + 1);
        UiText(bx + 18, y, label, sel ? kYellow : GAME_ACCENT, 1);
      } else if (i < kCtl_Reset) {
        int b = i - kCtl_FirstButton;
        UiText(bx + 18, y, kButtonNames[b], color, 1);
        SDL_Keycode k = g_cfg.keys[g_ctl_player][b];
        const char *name = (sel && g_waiting_for_key) ? "Aperte uma tecla..." : KeyLabel(k);
        UiText(bx + 100, y, name, (sel && g_waiting_for_key) ? kGray : color, 1);
      } else {
        UiText(bx + 18, y, i == kCtl_Reset ? "Restaurar padrão" : "Voltar", color, 1);
      }
    }
  }
  if (toast) {
    int w = TextWidth(g_toast, 1) + 16, y = kUiH - 26;
    UiBox((kUiW - w) / 2, y, w, 14);
    DrawCentered(y + 3, g_toast, kYellow, 1);
  }
}

// ---------------------------------------------------------------- input

static SDL_GameController *g_pads[kNumPlayers];

static void OpenGamepads(void) {
  int p = 0;
  for (int i = 0; i < SDL_NumJoysticks() && p < kNumPlayers; i++) {
    if (!SDL_IsGameController(i))
      continue;
    SDL_GameController *gc = SDL_GameControllerOpen(i);
    if (gc)
      g_pads[p++] = gc;
  }
}

static void CloseGamepads(void) {
  for (int p = 0; p < kNumPlayers; p++) {
    if (g_pads[p])
      SDL_GameControllerClose(g_pads[p]);
    g_pads[p] = NULL;
  }
}

// Reads keyboard + gamepads into g_pad_state. Gamepad buttons sit where the SNES ones are
// (bottom = B, right = A, left = Y, top = X).
static void ReadInput(void) {
  const Uint8 *ks = SDL_GetKeyboardState(NULL);
  for (int p = 0; p < kNumPlayers; p++) {
    uint16_t bits = 0;
    for (int i = 0; i < kNumButtons; i++) {
      SDL_Keycode k = g_cfg.keys[p][i];
      if (k != SDLK_UNKNOWN && ks[SDL_GetScancodeFromKey(k)])
        bits |= 1 << kButtonToRetro[i];
    }
    SDL_GameController *gc = g_pads[p];
    if (gc) {
      static const struct { int sdl, retro; } kMap[] = {
        { SDL_CONTROLLER_BUTTON_A, RETRO_DEVICE_ID_JOYPAD_B },
        { SDL_CONTROLLER_BUTTON_B, RETRO_DEVICE_ID_JOYPAD_A },
        { SDL_CONTROLLER_BUTTON_X, RETRO_DEVICE_ID_JOYPAD_Y },
        { SDL_CONTROLLER_BUTTON_Y, RETRO_DEVICE_ID_JOYPAD_X },
        { SDL_CONTROLLER_BUTTON_LEFTSHOULDER, RETRO_DEVICE_ID_JOYPAD_L },
        { SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, RETRO_DEVICE_ID_JOYPAD_R },
        { SDL_CONTROLLER_BUTTON_BACK, RETRO_DEVICE_ID_JOYPAD_SELECT },
        { SDL_CONTROLLER_BUTTON_START, RETRO_DEVICE_ID_JOYPAD_START },
        { SDL_CONTROLLER_BUTTON_DPAD_UP, RETRO_DEVICE_ID_JOYPAD_UP },
        { SDL_CONTROLLER_BUTTON_DPAD_DOWN, RETRO_DEVICE_ID_JOYPAD_DOWN },
        { SDL_CONTROLLER_BUTTON_DPAD_LEFT, RETRO_DEVICE_ID_JOYPAD_LEFT },
        { SDL_CONTROLLER_BUTTON_DPAD_RIGHT, RETRO_DEVICE_ID_JOYPAD_RIGHT },
      };
      for (size_t i = 0; i < sizeof(kMap) / sizeof(kMap[0]); i++)
        if (SDL_GameControllerGetButton(gc, (SDL_GameControllerButton)kMap[i].sdl))
          bits |= 1 << kMap[i].retro;
      int ax = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTX);
      int ay = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTY);
      if (ax < -16000) bits |= 1 << RETRO_DEVICE_ID_JOYPAD_LEFT;
      if (ax > 16000) bits |= 1 << RETRO_DEVICE_ID_JOYPAD_RIGHT;
      if (ay < -16000) bits |= 1 << RETRO_DEVICE_ID_JOYPAD_UP;
      if (ay > 16000) bits |= 1 << RETRO_DEVICE_ID_JOYPAD_DOWN;
      if (SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000) bits |= 1 << RETRO_DEVICE_ID_JOYPAD_L;
      if (SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000) bits |= 1 << RETRO_DEVICE_ID_JOYPAD_R;
    }
    g_pad_state[p] = bits;
  }
}

// ---------------------------------------------------------------- self test (headless)

// Saves the menu drawn over the current frame (scaled 2x), like the window shows it.
static void SaveMenuShot(const char *out, const char *suffix) {
  enum { W = kUiW * kUiScale, H = kUiH * kUiScale };
  static uint32_t img[W * H];
  DrawMenu();
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      uint32_t bg = 0;
      if (g_game_started) {
        uint16_t p = g_frame[(y * g_frame_h / H) * g_frame_w + x * g_frame_w / W];
        bg = ((p >> 11) & 31) << 19 | ((p >> 5) & 63) << 10 | (p & 31) << 3;
      }
      uint32_t o = g_overlay[y * W + x], a = o >> 24;
      uint32_t r = (((o >> 16) & 255) * a + ((bg >> 16) & 255) * (255 - a)) / 255;
      uint32_t g = (((o >> 8) & 255) * a + ((bg >> 8) & 255) * (255 - a)) / 255;
      uint32_t b = ((o & 255) * a + (bg & 255) * (255 - a)) / 255;
      img[y * W + x] = 0xff000000 | r << 16 | g << 8 | b;
    }
  char name[1100];
  snprintf(name, sizeof(name), "%s.%s.bmp", out, suffix);
  SDL_Surface *t = SDL_CreateRGBSurfaceWithFormatFrom(img, W, H, 32, W * 4, SDL_PIXELFORMAT_ARGB8888);
  if (t) { SDL_SaveBMP(t, name); SDL_FreeSurface(t); }
}

// --teste <frames> <saida.bmp>: runs the game without a window, pressing Start every
// second to get past the intro, and saves the last frame. Used to check builds.
// PORTSROOM_TESTE_TECLAS="900:1:baixo,960:1:start,1000:2:start" replaces the automatic Start:
// at each frame, that player (1 or 2) holds that button for 4 frames.
static uint16_t ScriptedPads(const char *script, int frame, int player) {
  static const char *const kNames[] = { "b", "y", "select", "start", "cima", "baixo", "esquerda",
                                        "direita", "a", "x", "l", "r" };  // RETRO_DEVICE_ID_JOYPAD_* order
  uint16_t bits = 0;
  for (const char *p = script; p && *p;) {
    int f = 0, pl = 0, n = 0;
    char name[16] = "";
    if (sscanf(p, "%d:%d:%15[a-z]%n", &f, &pl, name, &n) == 3 && pl == player + 1 &&
        frame >= f && frame < f + 4)
      for (int i = 0; i < 12; i++)
        if (!strcmp(name, kNames[i]))
          bits |= 1 << i;
    p = strchr(p, ',');
    if (p) p++;
  }
  return bits;
}

static int RunSelfTest(int frames, const char *out) {
  SaveMenuShot(out, "menu-inicial");
  const char *script = SDL_getenv("PORTSROOM_TESTE_TECLAS");
  for (int f = 0; f < frames; f++) {
    if (script) {
      for (int p = 0; p < kNumPlayers; p++)
        g_pad_state[p] = ScriptedPads(script, f, p);
    } else {
      g_pad_state[0] = (f % 60 < 4) ? (1 << RETRO_DEVICE_ID_JOYPAD_START) : 0;
    }
    retro_run();
    const char *every = SDL_getenv("PORTSROOM_TESTE_A_CADA");  // also save every N frames
    if (every && atoi(every) > 0 && (f + 1) % atoi(every) == 0) {
      char name[1100];
      snprintf(name, sizeof(name), "%s.%05d.bmp", out, f + 1);
      SDL_Surface *t = SDL_CreateRGBSurfaceWithFormatFrom(g_frame, g_frame_w, g_frame_h, 16,
                                                          g_frame_w * 2, SDL_PIXELFORMAT_RGB565);
      if (t) { SDL_SaveBMP(t, name); SDL_FreeSurface(t); }
    }
  }
  SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom(g_frame, g_frame_w, g_frame_h, 16,
                                                      g_frame_w * 2, SDL_PIXELFORMAT_RGB565);
  int r = s ? SDL_SaveBMP(s, out) : -1;
  if (s) SDL_FreeSurface(s);
  g_game_started = true;
  g_menu_active = true;
  SaveMenuShot(out, "menu-pausa");
  g_menu_screen = kScreen_Controls;
  g_ctl_item = 3;
  SaveMenuShot(out, "menu-controles");
  g_menu_screen = kScreen_Slots;
  g_slot_saving = true;
  SaveMenuShot(out, "menu-salvar");
  // Also exercise the pause path: snapshot, sound-only frames, restore.
  size_t size = retro_serialize_size();
  void *a = malloc(size), *b = malloc(size);
  bool ok = retro_serialize(a, size);
  for (int i = 0; i < 120; i++)
    portsroom_run_audio_only();
  ok = ok && retro_unserialize(a, size) && retro_serialize(b, size) && memcmp(a, b, size) == 0;
  printf("teste: %d quadros, %dx%d, imagem %s, pausa/restauracao %s\n", frames, g_frame_w, g_frame_h,
         r == 0 ? "salva" : "falhou", ok ? "ok" : "FALHOU");
  free(a);
  free(b);
  return (r == 0 && ok) ? 0 : 1;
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

int main(int argc, char **argv) {
  int test_frames = 0;
  const char *test_out = NULL, *cmdline_rom = NULL;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--teste") && i + 2 < argc) {
      test_frames = atoi(argv[i + 1]);
      test_out = argv[i + 2];
      i += 2;
    } else {
      cmdline_rom = argv[i];
    }
  }
  if (test_frames) {
    SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
    SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
  } else {
    ChdirToExe();
  }
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
    fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
    return 1;
  }
  LoadSettings();
  if (!FindRom(cmdline_rom))
    return 1;
  MKDIR(SAVE_DIR);
  static char save_dir[1100];
  {
    char *base = test_frames ? NULL : SDL_GetBasePath();
    snprintf(save_dir, sizeof(save_dir), "%s%s", base ? base : "", SAVE_DIR);
    SDL_free(base);
    g_save_dir_abs = save_dir;
  }

  retro_set_environment(EnvCallback);
  retro_set_video_refresh(VideoCallback);
  retro_set_audio_sample(AudioSampleCallback);
  retro_set_audio_sample_batch(AudioBatchCallback);
  retro_set_input_poll(InputPollCallback);
  retro_set_input_state(InputStateCallback);
  retro_init();
  struct retro_game_info game = { "game.sfc", g_rom, g_rom_size, NULL };
  if (!retro_load_game(&game)) {
    ShowError("Não consegui iniciar a ROM.");
    return 1;
  }
  retro_set_controller_port_device(0, RETRO_DEVICE_JOYPAD);
  retro_set_controller_port_device(1, RETRO_DEVICE_JOYPAD);
  struct retro_system_av_info av;
  retro_get_system_av_info(&av);

  if (test_frames) {
    int r = RunSelfTest(test_frames, test_out);
    retro_unload_game();
    retro_deinit();
    SDL_Quit();
    return r;
  }

  g_window = SDL_CreateWindow(GAME_TITLE, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                              256 * g_cfg.window_scale, 224 * g_cfg.window_scale,
                              SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
  if (!g_window) {
    ShowError(SDL_GetError());
    return 1;
  }
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
  SDL_Renderer *renderer = SDL_CreateRenderer(g_window, -1, SDL_RENDERER_ACCELERATED);
  if (!renderer)
    renderer = SDL_CreateRenderer(g_window, -1, 0);
  SDL_RenderSetLogicalSize(renderer, 256 * 4, 224 * 4);
  SDL_Texture *game_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, 512, 480);
  SDL_Texture *ui_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                          kUiW * kUiScale, kUiH * kUiScale);
  SDL_SetTextureBlendMode(ui_tex, SDL_BLENDMODE_BLEND);
  ApplyFullscreen();

  SDL_AudioSpec want = { 0 }, have;
  want.freq = (int)(av.timing.sample_rate + 0.5);
  want.format = AUDIO_S16SYS;
  want.channels = 2;
  want.samples = 512;
  g_audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
  if (g_audio_dev)
    SDL_PauseAudioDevice(g_audio_dev, 0);
  UpdateAudioVolume();
  OpenGamepads();

  const double frame_seconds = 1.0 / (av.timing.fps > 1 ? av.timing.fps : 60.0988);
  const Uint32 bytes_per_second = (Uint32)want.freq * 4;
  const Uint64 freq = SDL_GetPerformanceFrequency();
  Uint64 next = SDL_GetPerformanceCounter();
  memset(g_frame, 0, sizeof(g_frame));

  while (!g_quit) {
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
      switch (ev.type) {
      case SDL_QUIT: g_quit = true; break;
      case SDL_KEYDOWN:
        if ((ev.key.keysym.sym == SDLK_RETURN && (ev.key.keysym.mod & KMOD_ALT)) || ev.key.keysym.sym == SDLK_F11) {
          g_cfg.fullscreen = !g_cfg.fullscreen;
          ApplyFullscreen();
          SaveSettings();
        } else if (g_menu_active) {
          MenuHandleKey(ev.key.keysym.sym);
        } else if (ev.key.keysym.sym == SDLK_ESCAPE) {
          OpenPauseMenu();
        }
        break;
      case SDL_CONTROLLERBUTTONDOWN:
        if (g_menu_active)
          MenuHandleGamepad(ev.cbutton.button);
        else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE)
          OpenPauseMenu();
        break;
      case SDL_CONTROLLERDEVICEADDED: case SDL_CONTROLLERDEVICEREMOVED:
        CloseGamepads();
        OpenGamepads();
        break;
      case SDL_WINDOWEVENT:
        if (ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST && !g_menu_active && g_game_started)
          OpenPauseMenu();
        break;
      }
    }
    if (g_quit)
      break;

    if (!g_menu_active) {
      ReadInput();
      retro_run();
    } else if (g_game_started) {
      portsroom_run_audio_only();  // music keeps going (quieter) while paused
    }

    // Keep the audio queue short (about 3 frames); drop it if it ever piles up.
    if (g_audio_dev && SDL_GetQueuedAudioSize(g_audio_dev) > bytes_per_second / 4)
      SDL_ClearQueuedAudio(g_audio_dev);

    if (g_frame_dirty) {
      SDL_UpdateTexture(game_tex, NULL, g_frame, g_frame_w * 2);
      g_frame_dirty = false;
    }
    DrawMenu();
    SDL_UpdateTexture(ui_tex, NULL, g_overlay, kUiW * kUiScale * 4);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);
    if (g_game_started) {
      SDL_Rect src = { 0, 0, g_frame_w, g_frame_h };
      SDL_RenderCopy(renderer, game_tex, &src, NULL);
    }
    SDL_RenderCopy(renderer, ui_tex, NULL, NULL);
    SDL_RenderPresent(renderer);

    // Pace to the SNES frame rate, letting the audio queue nudge us so sound never starves.
    next += (Uint64)(frame_seconds * freq);
    Uint64 now = SDL_GetPerformanceCounter();
    if (g_audio_dev && !g_menu_active) {
      Uint32 queued = SDL_GetQueuedAudioSize(g_audio_dev);
      double target = bytes_per_second * frame_seconds * 3;
      if (queued < target * 0.5)
        next -= (Uint64)(freq * frame_seconds * 0.05);  // running dry: hurry a little
      else if (queued > target * 1.5)
        next += (Uint64)(freq * frame_seconds * 0.05);
    }
    if ((Sint64)(next - now) > 0) {
      Uint64 wait_ms = (next - now) * 1000 / freq;
      if (wait_ms > 1)
        SDL_Delay((Uint32)(wait_ms - 1));
      while ((Sint64)(next - SDL_GetPerformanceCounter()) > 0) {}
    } else if ((Sint64)(now - next) > (Sint64)freq / 4) {
      next = now;  // fell far behind (window dragged, etc.): don't try to catch up
    }
  }

  SaveSettings();
  CloseGamepads();
  if (g_audio_dev)
    SDL_CloseAudioDevice(g_audio_dev);
  retro_unload_game();
  retro_deinit();
  SDL_Quit();
  return 0;
}
