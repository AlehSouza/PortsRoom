// PortsRoom: shared frontend for Nintendo 64 games ported with an embedded core.
// Each game passes its own settings through a header (-include game.h, see GAME_* below).
//
// One executable: a small SDL2 + OpenGL frontend and the mupen64plus-next core (libretro
// API, linked statically, GLideN64 renderer) running the player's own ROM inside it.
// No start menu (yet): the game boots straight away.
// - Esc (or the gamepad Guide button) pauses and opens a menu: continue, controls (key
//   remapping), volume, fullscreen, save/load state, quit. F5/F9 save/load the state in game.
//   F11 or Alt+Enter: fullscreen.
// - The cartridge save (the game's own save files) lives in saves/ next to the .exe and is
//   written a few seconds after every change and on exit.
// - Keys can be changed in "<GAME_TITLE>.ini" next to the .exe (key names as SDL writes them).
// The public build carries no game data: it uses a ROM next to the .exe or asks for one.
// The private build (PORTSROOM_EMBED_ROM) carries the owner's ROM and must never be published.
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

// Per-game settings (from the game's game.h):
//   GAME_TITLE       window title, .ini/save names and dialog texts
//   GAME_ROM_NAME    start of the internal cartridge name (ROM header, offset 0x20)
#ifndef GAME_TITLE
#error "Build with -include <game>/src/game.h"
#endif
#define INI_NAME GAME_TITLE ".ini"
#define SAVE_DIR "saves"
#define SRAM_PATH SAVE_DIR "/cartucho.sav"
#define STATE_PATH SAVE_DIR "/estado-rapido.st"

#ifdef PORTSROOM_EMBED_ROM
#include "xz.h"
extern const unsigned char portsroom_rom[], portsroom_rom_end[];
#endif

// ---------------------------------------------------------------- settings

// N64 inputs, in the order of the ini. Stick and C buttons are digital on the keyboard.
enum {
  kStickUp, kStickDown, kStickLeft, kStickRight, kWalk,
  kA, kB, kZ, kR, kL, kStart,
  kCUp, kCDown, kCLeft, kCRight,
  kDUp, kDDown, kDLeft, kDRight,
  kNumInputs
};
static const char *const kInputIniKeys[kNumInputs] = {
  "Analogico_Cima", "Analogico_Baixo", "Analogico_Esquerda", "Analogico_Direita", "Andar_Devagar",
  "A", "B", "Z", "R", "L", "Start",
  "C_Cima", "C_Baixo", "C_Esquerda", "C_Direita",
  "Direcional_Cima", "Direcional_Baixo", "Direcional_Esquerda", "Direcional_Direita",
};
static const SDL_Keycode kDefaultKeys[kNumInputs] = {
  SDLK_w, SDLK_s, SDLK_a, SDLK_d, SDLK_LSHIFT,
  SDLK_k, SDLK_j, SDLK_q, SDLK_e, SDLK_TAB, SDLK_RETURN,
  SDLK_UP, SDLK_DOWN, SDLK_LEFT, SDLK_RIGHT,
  SDLK_t, SDLK_g, SDLK_f, SDLK_h,
};

typedef struct Settings {
  int volume;  // 0..100
  bool fullscreen;
  char resolution[16];  // GLideN64 internal 4:3 resolution
  SDL_Keycode keys[kNumInputs];
  char rom_path[1024];
} Settings;

static Settings g_cfg;

static char *Trim(char *s) {
  while (*s == ' ' || *s == '\t') s++;
  char *e = s + strlen(s);
  while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) *--e = 0;
  return s;
}

static void LoadSettings(void) {
  g_cfg.volume = 80;
  g_cfg.fullscreen = false;
  snprintf(g_cfg.resolution, sizeof(g_cfg.resolution), "1280x960");
  memcpy(g_cfg.keys, kDefaultKeys, sizeof(kDefaultKeys));
  g_cfg.rom_path[0] = 0;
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
    } else if (!strcmp(key, "TelaCheia")) {
      g_cfg.fullscreen = atoi(val) != 0;
    } else if (!strcmp(key, "Resolucao")) {
      snprintf(g_cfg.resolution, sizeof(g_cfg.resolution), "%s", val);
    } else if (!strcmp(key, "Caminho")) {
      snprintf(g_cfg.rom_path, sizeof(g_cfg.rom_path), "%s", val);
    } else {
      for (int i = 0; i < kNumInputs; i++) {
        if (!strcmp(key, kInputIniKeys[i])) {
          SDL_Keycode k = SDL_GetKeyFromName(val);
          if (k != SDLK_UNKNOWN)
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
  fprintf(f, "# " GAME_TITLE " (Port's Room)\r\n"
             "# Teclas: use os nomes que o SDL usa (ex.: W, Left Shift, Return, Up, Space, Keypad 5).\r\n"
             "# Resolucao interna (4:3): 640x480, 960x720, 1280x960, 1600x1200, 1920x1440...\r\n\r\n");
  fprintf(f, "[Geral]\r\nVolume = %d\r\nTelaCheia = %d\r\nResolucao = %s\r\n\r\n[Teclado]\r\n",
          g_cfg.volume, g_cfg.fullscreen ? 1 : 0, g_cfg.resolution);
  for (int i = 0; i < kNumInputs; i++)
    fprintf(f, "%s = %s\r\n", kInputIniKeys[i], SDL_GetKeyName(g_cfg.keys[i]));
  if (g_cfg.rom_path[0])
    fprintf(f, "\r\n[ROM]\r\nCaminho = %s\r\n", g_cfg.rom_path);
  fclose(f);
}

// ---------------------------------------------------------------- ROM

static uint8_t *g_rom;
static size_t g_rom_size;

static void ShowError(const char *msg) {
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, GAME_TITLE, msg, NULL);
}

// Accepts .z64 (big endian), .v64 (byte-swapped) and .n64 (little endian) dumps.
static bool RomLooksRight(const uint8_t *d, size_t size) {
  if (size < 0x1000)
    return false;
  uint8_t h[0x40];
  uint32_t magic = (uint32_t)d[0] << 24 | d[1] << 16 | d[2] << 8 | d[3];
  for (int i = 0; i < 0x40; i++) {
    if (magic == 0x80371240u) h[i] = d[i];
    else if (magic == 0x37804012u) h[i] = d[i ^ 1];
    else if (magic == 0x40123780u) h[i] = d[i ^ 3];
    else return false;
  }
  return strncmp((const char *)h + 0x20, GAME_ROM_NAME, strlen(GAME_ROM_NAME)) == 0;
}

static bool LoadRomFile(const char *path) {
  SDL_RWops *rw = SDL_RWFromFile(path, "rb");
  if (!rw)
    return false;
  Sint64 size = SDL_RWsize(rw);
  if (size <= 0 || size > 128 * 1024 * 1024) {
    SDL_RWclose(rw);
    return false;
  }
  uint8_t *data = (uint8_t *)malloc((size_t)size);
  bool ok = SDL_RWread(rw, data, 1, (size_t)size) == (size_t)size;
  SDL_RWclose(rw);
  if (!ok || !RomLooksRight(data, (size_t)size)) {
    free(data);
    return false;
  }
  g_rom = data;
  g_rom_size = (size_t)size;
  return true;
}

#if defined(_WIN32) && !defined(PORTSROOM_EMBED_ROM)
#define WIDE2(s) L##s
#define WIDE(s) WIDE2(s)
static bool Utf16ToUtf8(const wchar_t *in, char *out, int len) {
  return WideCharToMultiByte(CP_UTF8, 0, in, -1, out, len, NULL, NULL) > 0;
}

static bool FindRomNextToGame(void) {
  static const wchar_t *const kPatterns[] = { L"*.z64", L"*.n64", L"*.v64" };
  for (int i = 0; i < 3; i++) {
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
      L"\"" WIDE(GAME_TITLE) L"\" de Nintendo 64 (arquivo .z64, .n64 ou .v64).\n\n"
      L"Isso só é feito uma vez: depois o jogo abre direto.",
      WIDE(GAME_TITLE), MB_OKCANCEL | MB_ICONINFORMATION) != IDOK)
    return false;
  for (;;) {
    wchar_t wpath[MAX_PATH * 2] = { 0 };
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrTitle = L"Escolha a sua ROM de " WIDE(GAME_TITLE);
    ofn.lpstrFilter = L"ROM de Nintendo 64 (*.z64;*.n64;*.v64)\0*.z64;*.n64;*.v64\0Todos os arquivos\0*.*\0";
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
    MessageBoxW(NULL, L"Esse arquivo não é a ROM de \"" WIDE(GAME_TITLE) L"\" de Nintendo 64. "
                L"Escolha outro.", WIDE(GAME_TITLE), MB_ICONWARNING);
  }
}
#endif

static bool FindRom(const char *cmdline_rom) {
#ifdef PORTSROOM_EMBED_ROM
  // The embedded ROM is .xz (tools/preparar_rom_privada.py): unpack it into memory.
  (void)cmdline_rom;
  (void)LoadRomFile;
  xz_crc32_init();
  struct xz_dec *dec = xz_dec_init(XZ_DYNALLOC, 1u << 26);
  size_t cap = 64u << 20;
  g_rom = (uint8_t *)malloc(cap);
  struct xz_buf b = { portsroom_rom, 0, (size_t)(portsroom_rom_end - portsroom_rom), g_rom, 0, cap };
  enum xz_ret r;
  while ((r = xz_dec_run(dec, &b)) == XZ_OK) {
    if (b.out_pos == b.out_size) {
      cap *= 2;
      g_rom = (uint8_t *)realloc(g_rom, cap);
      b.out = g_rom;
      b.out_size = cap;
    }
  }
  xz_dec_end(dec);
  g_rom_size = b.out_pos;
  if (r != XZ_STREAM_END || !RomLooksRight(g_rom, g_rom_size)) {
    ShowError("A ROM embutida neste .exe está corrompida.");
    return false;
  }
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

// ---------------------------------------------------------------- core options

// The core announces its options (key -> "Description; default|other|...") once; we keep the
// default and override the few we care about.
typedef struct CoreVar { char *key, *value; } CoreVar;
static CoreVar g_vars[256];
static int g_num_vars;

static const char *OverrideFor(const char *key) {
  if (!strcmp(key, "mupen64plus-rdp-plugin")) return "gliden64";
  if (!strcmp(key, "mupen64plus-rsp-plugin")) return "hle";
  if (!strcmp(key, "mupen64plus-cpucore")) return "dynamic_recompiler";
  if (!strcmp(key, "mupen64plus-ThreadedRenderer")) return "False";
  if (!strcmp(key, "mupen64plus-43screensize")) return g_cfg.resolution;
  if (!strcmp(key, "mupen64plus-aspect")) return "4:3";
  if (!strcmp(key, "mupen64plus-alt-map")) return "False";
  if (!strcmp(key, "mupen64plus-pak1")) return "none";  // OoT saves on the cartridge (SRAM)
  if (!strcmp(key, "mupen64plus-astick-deadzone")) return "15";
  if (!strcmp(key, "mupen64plus-astick-sensitivity")) return "100";
  return NULL;
}

static void SetVariables(const struct retro_variable *v) {
  for (; v->key && g_num_vars < 256; v++) {
    const char *semi = strstr(v->value, "; ");
    const char *def = semi ? semi + 2 : v->value;
    size_t n = strcspn(def, "|");
    CoreVar *cv = &g_vars[g_num_vars++];
    cv->key = SDL_strdup(v->key);
    const char *ov = OverrideFor(v->key);
    if (ov) {
      cv->value = SDL_strdup(ov);
    } else {
      cv->value = (char *)malloc(n + 1);
      memcpy(cv->value, def, n);
      cv->value[n] = 0;
    }
  }
}

static const char *GetVariable(const char *key) {
  for (int i = 0; i < g_num_vars; i++)
    if (!strcmp(g_vars[i].key, key))
      return g_vars[i].value;
  return OverrideFor(key);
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
typedef void (APIENTRY *PFN_DeleteFramebuffers)(GLsizei, const GLuint *);
typedef void (APIENTRY *PFN_DeleteRenderbuffers)(GLsizei, const GLuint *);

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
  PFN_DeleteFramebuffers DeleteFramebuffers;
  PFN_DeleteRenderbuffers DeleteRenderbuffers;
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
static int g_fbo_w, g_fbo_h;

static uintptr_t GetCurrentFramebuffer(void) { return g_fbo; }
static retro_proc_address_t CoreGetProcAddress(const char *sym) {
  return (retro_proc_address_t)SDL_GL_GetProcAddress(sym);
}

static bool LoadGl(void) {
#define LOAD(name) gl.name = (void *)SDL_GL_GetProcAddress("gl" #name); if (!gl.name) return false
  LOAD(GenFramebuffers); LOAD(BindFramebuffer); LOAD(FramebufferTexture2D);
  LOAD(GenRenderbuffers); LOAD(BindRenderbuffer); LOAD(RenderbufferStorage);
  LOAD(FramebufferRenderbuffer); LOAD(BlitFramebuffer); LOAD(CheckFramebufferStatus);
  LOAD(DeleteFramebuffers); LOAD(DeleteRenderbuffers);
#undef LOAD
  return true;
}

static bool CreateFbo(int w, int h) {
  if (g_fbo) {
    gl.DeleteFramebuffers(1, &g_fbo);
    gl.DeleteRenderbuffers(1, &g_fbo_depth);
    glDeleteTextures(1, &g_fbo_tex);
  }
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
  g_fbo_w = w;
  g_fbo_h = h;
  return ok;
}

// ---------------------------------------------------------------- libretro glue

static int g_frame_w = 640, g_frame_h = 480;
static bool g_have_frame;
static SDL_AudioDeviceID g_audio_dev;
static const char *g_save_dir_abs;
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
static bool RumbleCallback(unsigned port, enum retro_rumble_effect effect, uint16_t strength) {
  if (g_pad && port == 0)
    SDL_GameControllerRumble(g_pad, strength, strength, strength ? 200 : 0);
  return true;
}

static bool EnvCallback(unsigned cmd, void *data) {
  switch (cmd) {
  case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
    ((struct retro_log_callback *)data)->log = LogCallback;
    return true;
  case RETRO_ENVIRONMENT_GET_CAN_DUPE:
    *(bool *)data = true;
    return true;
  case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
    return true;
  case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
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
    *(bool *)data = false;
    return true;
  case RETRO_ENVIRONMENT_SET_HW_RENDER: {
    struct retro_hw_render_callback *cb = (struct retro_hw_render_callback *)data;
    if (cb->context_type != RETRO_HW_CONTEXT_OPENGL_CORE && cb->context_type != RETRO_HW_CONTEXT_OPENGL)
      return false;
    cb->get_current_framebuffer = GetCurrentFramebuffer;
    cb->get_proc_address = CoreGetProcAddress;
    g_hw = *cb;
    return true;
  }
  case RETRO_ENVIRONMENT_GET_RUMBLE_INTERFACE:
    ((struct retro_rumble_interface *)data)->set_rumble_state = RumbleCallback;
    return true;
  case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
    return false;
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

// What the core sees: a libretro joypad (non-alternate mupen mapping) + two analog sticks.
static uint32_t g_joy;           // RETRO_DEVICE_ID_JOYPAD_* bits
static int16_t g_ana[2][2];      // [left/right][x/y]

static int16_t InputStateCallback(unsigned port, unsigned device, unsigned index, unsigned id) {
  if (port != 0)
    return 0;
  if (device == RETRO_DEVICE_JOYPAD)
    return (g_joy >> id) & 1;
  if (device == RETRO_DEVICE_ANALOG && index <= RETRO_DEVICE_INDEX_ANALOG_RIGHT && id <= 1)
    return g_ana[index][id];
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

static void ReadInput(void) {
  const Uint8 *ks = SDL_GetKeyboardState(NULL);
  bool k[kNumInputs];
  for (int i = 0; i < kNumInputs; i++)
    k[i] = ks[SDL_GetScancodeFromKey(g_cfg.keys[i])] != 0;
  uint32_t j = 0;
  // mupen64plus-next default mapping: B->N64 A, Y->N64 B, L2->Z, R->R, L->L.
  if (k[kA]) j |= 1u << RETRO_DEVICE_ID_JOYPAD_B;
  if (k[kB]) j |= 1u << RETRO_DEVICE_ID_JOYPAD_Y;
  if (k[kZ]) j |= 1u << RETRO_DEVICE_ID_JOYPAD_L2;
  if (k[kR]) j |= 1u << RETRO_DEVICE_ID_JOYPAD_R;
  if (k[kL]) j |= 1u << RETRO_DEVICE_ID_JOYPAD_L;
  if (k[kStart]) j |= 1u << RETRO_DEVICE_ID_JOYPAD_START;
  if (k[kDUp]) j |= 1u << RETRO_DEVICE_ID_JOYPAD_UP;
  if (k[kDDown]) j |= 1u << RETRO_DEVICE_ID_JOYPAD_DOWN;
  if (k[kDLeft]) j |= 1u << RETRO_DEVICE_ID_JOYPAD_LEFT;
  if (k[kDRight]) j |= 1u << RETRO_DEVICE_ID_JOYPAD_RIGHT;
  int lx = (k[kStickRight] - k[kStickLeft]), ly = (k[kStickDown] - k[kStickUp]);
  int amp = k[kWalk] ? 12000 : 32767;
  if (lx && ly)
    amp = amp * 7071 / 10000;  // keep diagonals on the circle
  int cx = (k[kCLeft] - k[kCRight]) * 32767;  // mupen: negative X = C-right
  int cy = (k[kCUp] - k[kCDown]) * -32767;    // negative Y = C-up
  int ax = lx * amp, ay = ly * amp;

  if (g_pad) {
    SDL_GameController *p = g_pad;
#define BTN(b) SDL_GameControllerGetButton(p, SDL_CONTROLLER_BUTTON_##b)
    if (BTN(A)) j |= 1u << RETRO_DEVICE_ID_JOYPAD_B;
    if (BTN(X)) j |= 1u << RETRO_DEVICE_ID_JOYPAD_Y;
    if (BTN(START)) j |= 1u << RETRO_DEVICE_ID_JOYPAD_START;
    if (BTN(RIGHTSHOULDER)) j |= 1u << RETRO_DEVICE_ID_JOYPAD_R;
    if (BTN(LEFTSHOULDER)) j |= 1u << RETRO_DEVICE_ID_JOYPAD_L;
    if (BTN(DPAD_UP)) j |= 1u << RETRO_DEVICE_ID_JOYPAD_UP;
    if (BTN(DPAD_DOWN)) j |= 1u << RETRO_DEVICE_ID_JOYPAD_DOWN;
    if (BTN(DPAD_LEFT)) j |= 1u << RETRO_DEVICE_ID_JOYPAD_LEFT;
    if (BTN(DPAD_RIGHT)) j |= 1u << RETRO_DEVICE_ID_JOYPAD_RIGHT;
    if (BTN(B)) cy = 32767;    // C-down
    if (BTN(Y)) cx = 32767;    // C-left
    if (BTN(BACK)) cy = -32767; // C-up (Navi / first person)
#undef BTN
    if (Axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 12000) j |= 1u << RETRO_DEVICE_ID_JOYPAD_L2;
    if (Axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 12000) j |= 1u << RETRO_DEVICE_ID_JOYPAD_R;
    int px = Axis(SDL_CONTROLLER_AXIS_LEFTX), py = Axis(SDL_CONTROLLER_AXIS_LEFTY);
    if (px * px + py * py > ax * ax + ay * ay) { ax = px; ay = py; }
    int rx = Axis(SDL_CONTROLLER_AXIS_RIGHTX), ry = Axis(SDL_CONTROLLER_AXIS_RIGHTY);
    if (abs(rx) > abs(cx)) cx = -rx;
    if (abs(ry) > abs(cy)) cy = ry;
  }
  g_joy = j;
  g_ana[0][0] = (int16_t)ax; g_ana[0][1] = (int16_t)ay;
  g_ana[1][0] = (int16_t)cx; g_ana[1][1] = (int16_t)cy;
}

// ---------------------------------------------------------------- saves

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

static uint8_t *g_sram_copy;

static void LoadSram(void) {
  uint8_t *mem = (uint8_t *)retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
  size_t size = retro_get_memory_size(RETRO_MEMORY_SAVE_RAM), n = 0;
  if (!mem || !size)
    return;
  uint8_t *d = (uint8_t *)ReadWholeFile(SRAM_PATH, &n);
  if (d && n == size)
    memcpy(mem, d, size);
  free(d);
  g_sram_copy = (uint8_t *)malloc(size);
  memcpy(g_sram_copy, mem, size);
}

static void FlushSram(bool force) {
  uint8_t *mem = (uint8_t *)retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
  size_t size = retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
  if (!mem || !g_sram_copy || (!force && !memcmp(mem, g_sram_copy, size)))
    return;
  if (WriteWholeFile(SRAM_PATH, mem, size))
    memcpy(g_sram_copy, mem, size);
}

static char g_status[96];
static Uint32 g_status_until;
static bool g_paused;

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

static void SaveState(void) {
  size_t size = retro_serialize_size();
  void *buf = malloc(size);
  bool ok = buf && retro_serialize(buf, size) && WriteWholeFile(STATE_PATH, buf, size);
  free(buf);
  Status(ok ? "Estado salvo (F9 carrega)" : "Não consegui salvar o estado");
}

static void LoadState(void) {
  size_t size = 0;
  void *buf = ReadWholeFile(STATE_PATH, &size);
  bool ok = buf && retro_unserialize(buf, size);
  free(buf);
  Status(ok ? "Estado carregado" : (buf ? "Não consegui carregar o estado" : "Nenhum estado salvo ainda (F5 salva)"));
}

// ---------------------------------------------------------------- presentation

static void ApplyFullscreen(void) {
  SDL_SetWindowFullscreen(g_window, g_cfg.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
  SDL_ShowCursor(g_cfg.fullscreen ? SDL_DISABLE : SDL_ENABLE);
}

// ---------------------------------------------------------------- pause menu
//
// Esc (or the gamepad Guide button) pauses and opens this menu over the frozen picture.
// It is drawn on the CPU into a 640x480 RGBA image (8x8 font at 2x) and blitted like the game.

enum { kUiW = 320, kUiH = 240, kUiScale = 2, kUiPW = kUiW * kUiScale, kUiPH = kUiH * kUiScale };
static uint32_t g_ui[kUiPW * kUiPH];      // ABGR (RGBA bytes), top row first
static uint32_t g_ui_bg[kUiPW * kUiPH];   // darkened copy of the paused game picture
static GLuint g_ui_tex, g_ui_fbo;

enum { kScreen_Main, kScreen_Controls };
static int g_screen, g_item, g_ctl_item, g_ctl_scroll;
static bool g_waiting_for_key, g_quit;

static uint32_t Rgb(int r, int g, int b) { return 0xff000000u | (uint32_t)b << 16 | (uint32_t)g << 8 | (uint32_t)r; }
#define kWhite Rgb(248, 248, 248)
#define kYellow Rgb(248, 216, 48)
#define kGray Rgb(152, 160, 184)
#define kAccent Rgb(120, 170, 255)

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
  if (cp < 128) return font8x8_basic[cp];
  if (cp >= 0xA0 && cp <= 0xFF) return font8x8_ext_latin[cp - 0xA0];
  return font8x8_basic['?'];
}

static int TextWidth(const char *s) {
  int n = 0;
  while (*s) { NextCodePoint(&s); n++; }
  return n * 8;
}

static void UiText(int x, int y, const char *s, uint32_t color) {
  while (*s) {
    const char *g = GlyphFor(NextCodePoint(&s));
    for (int pass = 0; pass < 2; pass++) {
      uint32_t c = pass ? color : 0xff000000u;
      int off = pass ? 0 : 1;
      for (int r = 0; r < 8; r++)
        for (int b = 0; b < 8; b++)
          if ((uint8_t)g[r] & (1 << b))
            for (int dy = 0; dy < kUiScale; dy++)
              for (int dx = 0; dx < kUiScale; dx++) {
                int xx = (x + b) * kUiScale + dx + off, yy = (y + r) * kUiScale + dy + off;
                if (xx >= 0 && yy >= 0 && xx < kUiPW && yy < kUiPH)
                  g_ui[yy * kUiPW + xx] = c;
              }
    }
    x += 8;
  }
}

static void UiCentered(int y, const char *s, uint32_t color) { UiText((kUiW - TextWidth(s)) / 2, y, s, color); }

static void UiBox(int x, int y, int w, int h) {
  UiFillRect(x - 2, y - 2, w + 4, h + 4, kAccent);
  UiFillRect(x, y, w, h, Rgb(16, 22, 48));
}

static const char *const kInputLabels[kNumInputs] = {
  "Analógico cima", "Analógico baixo", "Analógico esquerda", "Analógico direita", "Andar devagar",
  "A (ação)", "B (espada)", "Z (mirar)", "R (escudo)", "L (mapa)", "Start",
  "C cima", "C baixo", "C esquerda", "C direita",
  "Direcional cima", "Direcional baixo", "Direcional esquerda", "Direcional direita",
};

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
  case SDLK_LALT: return "Alt esq.";
  case SDLK_BACKSPACE: return "Backspace";
  }
  const char *name = SDL_GetKeyName(k);
  if (!strncmp(name, "Keypad ", 7)) {
    snprintf(buf, sizeof(buf), "%s (num)", name + 7);
    return buf;
  }
  return name;
}

enum { kMain_Continue, kMain_Controls, kMain_Volume, kMain_Fullscreen, kMain_Save, kMain_Load, kMain_Quit, kMainItems };
enum { kCtlRows = kNumInputs + 2, kCtlVisible = 13 };  // inputs + "Restaurar padrão" + "Voltar"

static void DrawMenu(void) {
  memcpy(g_ui, g_ui_bg, sizeof(g_ui));
  if (g_screen == kScreen_Main) {
    UiBox(90, 40, 140, 160);
    UiCentered(50, "PAUSADO", kYellow);
    char vol[32], fs[32];
    snprintf(vol, sizeof(vol), "Volume: < %d%% >", g_cfg.volume);
    snprintf(fs, sizeof(fs), "Tela cheia: %s", g_cfg.fullscreen ? "Sim" : "Não");
    const char *items[kMainItems] = { "Continuar", "Controles", vol, fs, "Salvar estado", "Carregar estado", "Sair do jogo" };
    for (int i = 0; i < kMainItems; i++)
      UiCentered(72 + i * 16, items[i], i == g_item ? kYellow : kWhite);
    if (g_status[0] && SDL_GetTicks() < g_status_until)
      UiCentered(210, g_status, kWhite);
    else
      UiCentered(210, "Esc volta ao jogo", kGray);
  } else {
    UiBox(14, 10, 292, 222);
    UiCentered(16, "CONTROLES (TECLADO)", kYellow);
    if (g_ctl_item < g_ctl_scroll) g_ctl_scroll = g_ctl_item;
    if (g_ctl_item >= g_ctl_scroll + kCtlVisible) g_ctl_scroll = g_ctl_item - kCtlVisible + 1;
    for (int row = 0; row < kCtlVisible; row++) {
      int i = g_ctl_scroll + row, y = 34 + row * 13;
      if (i >= kCtlRows) break;
      bool sel = i == g_ctl_item;
      uint32_t c = sel ? kYellow : kWhite;
      if (i < kNumInputs) {
        UiText(24, y, kInputLabels[i], c);
        const char *k = (sel && g_waiting_for_key) ? "aperte uma tecla..." : KeyLabel(g_cfg.keys[i]);
        UiText(298 - TextWidth(k), y, k, sel ? kYellow : kAccent);
      } else {
        UiText(24, y, i == kNumInputs ? "Restaurar padrão" : "Voltar", c);
      }
    }
    UiCentered(214, g_waiting_for_key ? "Esc cancela" : "Enter troca a tecla  -  Esc volta", kGray);
  }
}

// Grab the current game picture (bottom-up in GL) as the dimmed menu background.
static void CaptureMenuBackground(void) {
  for (int i = 0; i < kUiPW * kUiPH; i++) g_ui_bg[i] = Rgb(8, 10, 24);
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
  for (int y = 0; y < kUiPH; y++) {
    const uint32_t *src = px + (size_t)(h - 1 - y * h / kUiPH) * w;
    for (int x = 0; x < kUiPW; x++) {
      uint32_t c = src[x * w / kUiPW];
      g_ui_bg[y * kUiPW + x] = 0xff000000u | ((c >> 2) & 0x3f3f3f);  // 25% brightness
    }
  }
  free(px);
}

// GLideN64 caches GL state, so anything we touch is put back exactly as it was.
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
  // 4:3 picture, as big as fits, centred.
  int dw = ww, dh = ww * 3 / 4;
  if (dh > wh) { dh = wh; dw = wh * 4 / 3; }
  int dx = (ww - dw) / 2, dy = (wh - dh) / 2;
  if (g_paused) {
    DrawMenu();
    UploadMenu(&saved);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, g_ui_fbo);
    // The menu image is top row first: flip it while blitting.
    gl.BlitFramebuffer(0, 0, kUiPW, kUiPH, dx, dy + dh, dx + dw, dy, GL_COLOR_BUFFER_BIT, GL_LINEAR);
  } else if (g_have_frame) {
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, g_fbo);
    gl.BlitFramebuffer(0, 0, g_frame_w, g_frame_h, dx, dy, dx + dw, dy + dh, GL_COLOR_BUFFER_BIT, GL_LINEAR);
  }
  SDL_GL_SwapWindow(g_window);
  RestoreGl(&saved);
}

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
  } else {
    SaveSettings();
  }
  g_paused = paused;
  if (g_audio_dev) {
    SDL_ClearQueuedAudio(g_audio_dev);
    SDL_PauseAudioDevice(g_audio_dev, paused);
  }
}

enum { kNav_Up, kNav_Down, kNav_Left, kNav_Right, kNav_Ok, kNav_Back };

static void MenuNavigate(int nav) {
  if (g_screen == kScreen_Main) {
    if (nav == kNav_Up) g_item = (g_item + kMainItems - 1) % kMainItems;
    else if (nav == kNav_Down) g_item = (g_item + 1) % kMainItems;
    else if (nav == kNav_Back) SetPaused(false);
    else if (g_item == kMain_Volume && (nav == kNav_Left || nav == kNav_Right || nav == kNav_Ok)) {
      int v = g_cfg.volume + (nav == kNav_Left ? -10 : 10);
      if (nav == kNav_Ok && v > 100) v = 0;
      g_cfg.volume = v < 0 ? 0 : v > 100 ? 100 : v;
      g_audio_volume_percent = g_cfg.volume;
    } else if (g_item == kMain_Fullscreen && nav != kNav_Up && nav != kNav_Down) {
      g_cfg.fullscreen = !g_cfg.fullscreen;
      ApplyFullscreen();
    } else if (nav == kNav_Ok) {
      switch (g_item) {
      case kMain_Continue: SetPaused(false); break;
      case kMain_Controls: g_screen = kScreen_Controls; g_ctl_item = 0; break;
      case kMain_Save: SaveState(); break;
      case kMain_Load: LoadState(); SetPaused(false); break;
      case kMain_Quit: g_quit = true; break;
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
    // A key does one thing: whatever used it before takes this input's old key.
    for (int i = 0; i < kNumInputs; i++)
      if (i != g_ctl_item && g_cfg.keys[i] == key)
        g_cfg.keys[i] = g_cfg.keys[g_ctl_item];
    g_cfg.keys[g_ctl_item] = key;
    SaveSettings();
    return;
  }
  switch (key) {
  case SDLK_UP: case SDLK_w: MenuNavigate(kNav_Up); break;
  case SDLK_DOWN: case SDLK_s: MenuNavigate(kNav_Down); break;
  case SDLK_LEFT: case SDLK_a: MenuNavigate(kNav_Left); break;
  case SDLK_RIGHT: case SDLK_d: MenuNavigate(kNav_Right); break;
  case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: MenuNavigate(kNav_Ok); break;
  case SDLK_ESCAPE: case SDLK_BACKSPACE: MenuNavigate(kNav_Back); break;
  default:
    if (key == g_cfg.keys[kStickUp]) MenuNavigate(kNav_Up);
    else if (key == g_cfg.keys[kStickDown]) MenuNavigate(kNav_Down);
    else if (key == g_cfg.keys[kStickLeft]) MenuNavigate(kNav_Left);
    else if (key == g_cfg.keys[kStickRight]) MenuNavigate(kNav_Right);
    else if (key == g_cfg.keys[kA]) MenuNavigate(kNav_Ok);
    else if (key == g_cfg.keys[kB]) MenuNavigate(kNav_Back);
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
  case SDL_CONTROLLER_BUTTON_A: MenuNavigate(kNav_Ok); break;
  case SDL_CONTROLLER_BUTTON_B: case SDL_CONTROLLER_BUTTON_GUIDE: MenuNavigate(kNav_Back); break;
  }
}

static bool CreateWindowAndGl(bool hidden) {
  bool core = g_hw.context_type == RETRO_HW_CONTEXT_OPENGL_CORE;
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, core ? SDL_GL_CONTEXT_PROFILE_CORE : SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, core ? (int)g_hw.version_major : 2);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, core ? (int)g_hw.version_minor : 1);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
  g_window = SDL_CreateWindow(GAME_TITLE, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 960, 720,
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
  int w = 640, h = 480;
  if (sscanf(g_cfg.resolution, "%dx%d", &w, &h) != 2 || w < 320 || h < 240) { w = 640; h = 480; }
  return CreateFbo(w < 640 ? 640 : w, h < 480 ? 480 : h);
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
  for (int y = 0; y < h; y++)  // GL rows are bottom-up
    memcpy((uint8_t *)s->pixels + (size_t)y * s->pitch, px + (size_t)(h - 1 - y) * w * 4, (size_t)w * 4);
  char path[600];
  snprintf(path, sizeof(path), "%s_%05d.bmp", out, frame);
  SDL_SaveBMP(s, path);
  SDL_FreeSurface(s);
  free(px);
}

// Script: "frame:keys,frame:keys" pressing named inputs (A,B,S=Start,U/D/L/R=stick) from that
// frame until the next entry. Env PORTSROOM_TESTE_TECLAS. Screens every PORTSROOM_TESTE_A_CADA.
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
    case 'A': j |= 1u << RETRO_DEVICE_ID_JOYPAD_B; break;
    case 'B': j |= 1u << RETRO_DEVICE_ID_JOYPAD_Y; break;
    case 'S': j |= 1u << RETRO_DEVICE_ID_JOYPAD_START; break;
    case 'Z': j |= 1u << RETRO_DEVICE_ID_JOYPAD_L2; break;
    case 'U': *ay = -32767; break;
    case 'D': *ay = 32767; break;
    case 'L': *ax = -32767; break;
    case 'R': *ax = 32767; break;
    }
  }
  return j;
}

static int RunSelfTest(int frames, const char *out) {
  const char *every_env = getenv("PORTSROOM_TESTE_A_CADA");
  int every = every_env ? atoi(every_env) : 300;
  const char *script = getenv("PORTSROOM_TESTE_TECLAS");
  Uint32 t0 = SDL_GetTicks();
  for (int i = 1; i <= frames; i++) {
    g_joy = ScriptedJoy(script, i, &g_ana[0][0], &g_ana[0][1]);
    retro_run();
    if (every > 0 && i % every == 0) {
      SaveShot(out, i);
      fprintf(stderr, "[teste] frame %d, %.1f s\n", i, (SDL_GetTicks() - t0) / 1000.0);
    }
  }
  SaveShot(out, frames);
  // Menu screenshots: the pause menu and the controls screen, over the last frame.
  for (int screen = 0; screen < 2; screen++) {
    SetPaused(true);
    g_screen = screen;
    g_ctl_item = screen ? 6 : 0;
    DrawMenu();
    SDL_Surface *sf = SDL_CreateRGBSurfaceWithFormatFrom(g_ui, kUiPW, kUiPH, 32, kUiPW * 4, SDL_PIXELFORMAT_ABGR8888);
    char path[600];
    snprintf(path, sizeof(path), "%s_menu%d.bmp", out, screen);
    SDL_SaveBMP(sf, path);
    SDL_FreeSurface(sf);
    g_paused = false;
  }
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
  if (test_frames)
    SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
  else
    ChdirToExe();
  g_quiet_log = !test_frames;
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
  g_audio_volume_percent = g_cfg.volume;

  retro_set_environment(EnvCallback);
  retro_set_video_refresh(VideoCallback);
  retro_set_audio_sample(AudioSampleCallback);
  retro_set_audio_sample_batch(AudioBatchCallback);
  retro_set_input_poll(InputPollCallback);
  retro_set_input_state(InputStateCallback);
  retro_init();
  struct retro_game_info game = { "game.z64", g_rom, g_rom_size, NULL };
  if (!retro_load_game(&game)) {
    ShowError("Não consegui iniciar a ROM.");
    return 1;
  }
  retro_set_controller_port_device(0, RETRO_DEVICE_JOYPAD);
  if (!g_hw.context_reset || !CreateWindowAndGl(test_frames != 0)) {
    char msg[512];
    snprintf(msg, sizeof(msg), "Não consegui abrir o OpenGL 3.3 (atualize o driver de vídeo).\n\n%s", SDL_GetError());
    ShowError(msg);
    return 1;
  }
  g_hw.context_reset();
  LoadSram();
  struct retro_system_av_info av;
  retro_get_system_av_info(&av);

  if (test_frames) {
    int r = RunSelfTest(test_frames, test_out);
    FlushSram(false);
    retro_unload_game();
    retro_deinit();
    SDL_Quit();
    return r;
  }

  ApplyFullscreen();
  SDL_AudioSpec want = { 0 }, have;
  want.freq = (int)(av.timing.sample_rate + 0.5);
  want.format = AUDIO_S16SYS;
  want.channels = 2;
  want.samples = 1024;
  g_audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
  if (g_audio_dev)
    SDL_PauseAudioDevice(g_audio_dev, 0);
  OpenGamepad();

  const double frame_seconds = 1.0 / (av.timing.fps > 1 ? av.timing.fps : 60.0);
  const Uint32 bytes_per_second = (Uint32)want.freq * 4;
  const Uint64 freq = SDL_GetPerformanceFrequency();
  Uint64 next = SDL_GetPerformanceCounter();
  Uint32 last_sram_check = SDL_GetTicks();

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

    if (!g_paused) {
      ReadInput();
      retro_run();
    }
    Present();
    UpdateTitle();

    if (SDL_GetTicks() - last_sram_check > 3000) {
      FlushSram(false);
      last_sram_check = SDL_GetTicks();
    }

    // Keep the audio queue short; drop it if it ever piles up.
    if (g_audio_dev && SDL_GetQueuedAudioSize(g_audio_dev) > bytes_per_second / 4)
      SDL_ClearQueuedAudio(g_audio_dev);

    // Pace to the N64 frame rate, letting the audio queue nudge us so sound never starves.
    next += (Uint64)(frame_seconds * freq);
    Uint64 now = SDL_GetPerformanceCounter();
    if (g_audio_dev && !g_paused) {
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

  FlushSram(true);
  SaveSettings();
  if (g_pad)
    SDL_GameControllerClose(g_pad);
  if (g_audio_dev)
    SDL_CloseAudioDevice(g_audio_dev);
  retro_unload_game();
  retro_deinit();
  SDL_Quit();
  return 0;
}
