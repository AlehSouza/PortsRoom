// PortsRoom: shared frontend for PlayStation (PS1) games ported with an embedded core.
// Each game passes its own settings through a header (-include game.h, see GAME_* below).
//
// One executable: a small SDL2 frontend and the PCSX-ReARMed core (libretro API, linked
// statically, software GPU, BIOS emulated in HLE so no BIOS file is needed) running the
// player's own disc image (.cue/.bin, .chd, .pbp, .iso) inside it.
// - PortsRoom standard: the menu is the first screen (Jogar, Controles, Volume, Idioma...). The
//   game (and its intro) only starts on "Jogar".
// - Esc (or the gamepad Guide button) pauses and opens the same menu. The music keeps playing at a
//   lower volume: the game runs with no input behind the frozen picture and is put back exactly
//   where it was when the menu closes (state serialized when the menu opens).
//   F5/F9 save/load a state in game. F11 or Alt+Enter: fullscreen.
// - The memory card (the game's own saves) lives in saves/ next to the .exe and is written a
//   few seconds after every change and on exit.
// - Keys can be changed in the menu or in "<GAME_TITLE>.ini" next to the .exe.
// - A real BIOS is optional: put it in bios/ next to the .exe (scph1001.bin etc.).
// The executable carries no game data: it uses a disc image next to the .exe or asks for one.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <SDL.h>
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
//   GAME_TITLE      window title, .ini/save names and dialog texts
//   GAME_CD_IDS     accepted disc serials, as the core reads them ("SLUS00708"), separated by |
//   GAME_MENU_SMALL / GAME_MENU_BIG (title lines), GAME_MENU_BG1 / GAME_MENU_BG2 (top and bottom
//   colours of the start menu background, 0xRRGGBB)
//   GAME_LABELS_PT / GAME_LABELS_EN (optional) what each PS1 button does in this game
#ifndef GAME_TITLE
#error "Build with -include <game>/src/game.h"
#endif
#define INI_NAME GAME_TITLE ".ini"
#define SAVE_DIR "saves"
#define BIOS_DIR "bios"
#define CARD_PATH SAVE_DIR "/cartao-de-memoria.mcd"
#define STATE_PATH SAVE_DIR "/estado-rapido.st"

extern char CdromId[10];  // the core's serial of the loaded disc (libpcsxcore/misc.h)

// ---------------------------------------------------------------- settings

// PS1 inputs, in the order of the ini. The direction keys drive the left stick and the D-pad.
enum {
  kUp, kDown, kLeft, kRight, kWalk,
  kCross, kSquare, kCircle, kTriangle,
  kL1, kR1, kL2, kR2, kStart, kSelect,
  kNumInputs
};
static const char *const kInputIniKeys[kNumInputs] = {
  "Cima", "Baixo", "Esquerda", "Direita", "Andar_Devagar",
  "X", "Quadrado", "Bola", "Triangulo",
  "L1", "R1", "L2", "R2", "Start", "Select",
};
#ifndef GAME_DEFAULT_KEYS
#define GAME_DEFAULT_KEYS \
  SDLK_w, SDLK_s, SDLK_a, SDLK_d, SDLK_LSHIFT, \
  SDLK_k, SDLK_j, SDLK_l, SDLK_i, \
  SDLK_u, SDLK_o, SDLK_q, SDLK_e, SDLK_RETURN, SDLK_TAB
#endif
static const SDL_Keycode kDefaultKeys[kNumInputs] = { GAME_DEFAULT_KEYS };

// A gamepad binding. "gc" kinds use SDL's game controller layout (Xbox names, works for most
// pads incl. 8BitDo in X-input/Switch mode); "joy" kinds are raw buttons/axes/hats of a pad SDL
// doesn't know, so any controller can be set up from the menu.
enum { kPB_None, kPB_Button, kPB_AxisPos, kPB_AxisNeg, kPB_JButton, kPB_JAxisPos, kPB_JAxisNeg, kPB_JHat };
typedef struct PadBind { int kind, idx, val; } PadBind;

typedef struct Settings {
  int volume;  // 0..100
  int lang;    // menu language: 0 Português, 1 English
  bool fullscreen;
  bool hires;  // 2x internal resolution for the 3D (core "enhanced resolution")
  SDL_Keycode keys[kNumInputs];
  PadBind pad[kNumInputs];
  char disc_path[2048];
} Settings;

static Settings g_cfg;
#define TR(pt, en) (g_cfg.lang ? (en) : (pt))

static char *Trim(char *s) {
  while (*s == ' ' || *s == '\t') s++;
  char *e = s + strlen(s);
  while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) *--e = 0;
  return s;
}

// Default gamepad buttons, PlayStation positions on an Xbox-style pad (8BitDo: same places).
static const PadBind kDefaultPad[kNumInputs] = {
  { kPB_Button, SDL_CONTROLLER_BUTTON_DPAD_UP, 0 }, { kPB_Button, SDL_CONTROLLER_BUTTON_DPAD_DOWN, 0 },
  { kPB_Button, SDL_CONTROLLER_BUTTON_DPAD_LEFT, 0 }, { kPB_Button, SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 0 },
  { kPB_None, 0, 0 },
  { kPB_Button, SDL_CONTROLLER_BUTTON_A, 0 }, { kPB_Button, SDL_CONTROLLER_BUTTON_X, 0 },
  { kPB_Button, SDL_CONTROLLER_BUTTON_B, 0 }, { kPB_Button, SDL_CONTROLLER_BUTTON_Y, 0 },
  { kPB_Button, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, 0 }, { kPB_Button, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, 0 },
  { kPB_AxisPos, SDL_CONTROLLER_AXIS_TRIGGERLEFT, 0 }, { kPB_AxisPos, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 0 },
  { kPB_Button, SDL_CONTROLLER_BUTTON_START, 0 }, { kPB_Button, SDL_CONTROLLER_BUTTON_BACK, 0 },
};
// For a pad SDL doesn't recognise: hat 0 and buttons in the most common DirectInput order.
static const PadBind kDefaultRawPad[kNumInputs] = {
  { kPB_JHat, 0, SDL_HAT_UP }, { kPB_JHat, 0, SDL_HAT_DOWN }, { kPB_JHat, 0, SDL_HAT_LEFT },
  { kPB_JHat, 0, SDL_HAT_RIGHT }, { kPB_None, 0, 0 },
  { kPB_JButton, 1, 0 }, { kPB_JButton, 0, 0 }, { kPB_JButton, 2, 0 }, { kPB_JButton, 3, 0 },
  { kPB_JButton, 4, 0 }, { kPB_JButton, 5, 0 }, { kPB_JButton, 6, 0 }, { kPB_JButton, 7, 0 },
  { kPB_JButton, 9, 0 }, { kPB_JButton, 8, 0 },
};

static void FormatPadBind(const PadBind *b, char *out, size_t n) {
  switch (b->kind) {
  case kPB_Button: snprintf(out, n, "botao:%s", SDL_GameControllerGetStringForButton((SDL_GameControllerButton)b->idx)); break;
  case kPB_AxisPos: case kPB_AxisNeg:
    snprintf(out, n, "eixo:%c%s", b->kind == kPB_AxisPos ? '+' : '-', SDL_GameControllerGetStringForAxis((SDL_GameControllerAxis)b->idx)); break;
  case kPB_JButton: snprintf(out, n, "jbotao:%d", b->idx); break;
  case kPB_JAxisPos: case kPB_JAxisNeg: snprintf(out, n, "jeixo:%c%d", b->kind == kPB_JAxisPos ? '+' : '-', b->idx); break;
  case kPB_JHat: snprintf(out, n, "jhat:%d:%d", b->idx, b->val); break;
  default: snprintf(out, n, "nenhum"); break;
  }
}

static bool ParsePadBind(const char *v, PadBind *b) {
  int a = 0, c = 0;
  if (!strcmp(v, "nenhum")) { *b = (PadBind){ kPB_None, 0, 0 }; return true; }
  if (!strncmp(v, "botao:", 6)) {
    SDL_GameControllerButton x = SDL_GameControllerGetButtonFromString(v + 6);
    if (x == SDL_CONTROLLER_BUTTON_INVALID) return false;
    *b = (PadBind){ kPB_Button, x, 0 };
    return true;
  }
  if (!strncmp(v, "eixo:", 5) && (v[5] == '+' || v[5] == '-')) {
    SDL_GameControllerAxis x = SDL_GameControllerGetAxisFromString(v + 6);
    if (x == SDL_CONTROLLER_AXIS_INVALID) return false;
    *b = (PadBind){ v[5] == '+' ? kPB_AxisPos : kPB_AxisNeg, x, 0 };
    return true;
  }
  if (sscanf(v, "jbotao:%d", &a) == 1) { *b = (PadBind){ kPB_JButton, a, 0 }; return true; }
  if (!strncmp(v, "jeixo:", 6) && (v[6] == '+' || v[6] == '-') && sscanf(v + 7, "%d", &a) == 1) {
    *b = (PadBind){ v[6] == '+' ? kPB_JAxisPos : kPB_JAxisNeg, a, 0 };
    return true;
  }
  if (sscanf(v, "jhat:%d:%d", &a, &c) == 2) { *b = (PadBind){ kPB_JHat, a, c }; return true; }
  return false;
}

static bool g_pad_customized;  // the ini has [Controle] entries (else defaults follow the pad type)

static void LoadSettings(void) {
  g_cfg.volume = 80;
  g_cfg.fullscreen = false;
  g_cfg.hires = true;
  memcpy(g_cfg.keys, kDefaultKeys, sizeof(kDefaultKeys));
  memcpy(g_cfg.pad, kDefaultPad, sizeof(kDefaultPad));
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
    } else if (!strcmp(key, "TelaCheia")) {
      g_cfg.fullscreen = atoi(val) != 0;
    } else if (!strcmp(key, "AltaResolucao")) {
      g_cfg.hires = atoi(val) != 0;
    } else if (!strcmp(key, "Caminho")) {
      snprintf(g_cfg.disc_path, sizeof(g_cfg.disc_path), "%s", val);
    } else if (!strncmp(key, "Controle_", 9)) {
      for (int i = 0; i < kNumInputs; i++)
        if (!strcmp(key + 9, kInputIniKeys[i]) && ParsePadBind(val, &g_cfg.pad[i]))
          g_pad_customized = true;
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
             "# AltaResolucao = 1 desenha o 3D com o dobro da resolucao do PlayStation.\r\n\r\n");
  fprintf(f, "[Geral]\r\nVolume = %d\r\nIdioma = %s\r\nTelaCheia = %d\r\nAltaResolucao = %d\r\n\r\n[Teclado]\r\n",
          g_cfg.volume, g_cfg.lang ? "en" : "pt", g_cfg.fullscreen ? 1 : 0, g_cfg.hires ? 1 : 0);
  for (int i = 0; i < kNumInputs; i++)
    fprintf(f, "%s = %s\r\n", kInputIniKeys[i], SDL_GetKeyName(g_cfg.keys[i]));
  if (g_pad_customized) {
    fprintf(f, "\r\n[Controle]\r\n");
    for (int i = 0; i < kNumInputs; i++) {
      char b[64];
      FormatPadBind(&g_cfg.pad[i], b, sizeof(b));
      fprintf(f, "Controle_%s = %s\r\n", kInputIniKeys[i], b);
    }
  }
  if (g_cfg.disc_path[0])
    fprintf(f, "\r\n[Disco]\r\nCaminho = %s\r\n", g_cfg.disc_path);
  fclose(f);
}

static void ShowError(const char *msg) {
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, GAME_TITLE, msg, NULL);
}

// ---------------------------------------------------------------- core options

// The core announces its options (key -> "Description; default|other|...") once; we keep the
// default and override the few we care about.
typedef struct CoreVar { char *key, *value; } CoreVar;
static CoreVar g_vars[256];
static int g_num_vars;
static bool g_vars_changed;

static const char *OverrideFor(const char *key) {
  if (!strcmp(key, "pcsx_rearmed_bios")) return "auto";          // real BIOS in bios/, else HLE
  if (!strcmp(key, "pcsx_rearmed_memcard1")) return "libretro";  // we keep the card in saves/
  if (!strcmp(key, "pcsx_rearmed_memcard2")) return "disabled";
  if (!strcmp(key, "pcsx_rearmed_show_bios_bootlogo")) return "disabled";
  if (!strcmp(key, "pcsx_rearmed_neon_enhancement_enable")) return g_cfg.hires ? "enabled" : "disabled";
  if (!strcmp(key, "pcsx_rearmed_neon_enhancement_no_main")) return "disabled";
  if (!strcmp(key, "pcsx_rearmed_vibration")) return "enabled";
  if (!strcmp(key, "pcsx_rearmed_display_fps_v2")) return "disabled";
  if (!strcmp(key, "pcsx_rearmed_display_info")) return "disabled";
  if (!strcmp(key, "pcsx_rearmed_frameskip_type")) return "disabled";
  if (!strcmp(key, "pcsx_rearmed_analog_combo")) return "disabled";
  // Rendering on the main thread: with the GPU thread the first picture after a state load
  // (closing the pause menu) is an old one.
  if (!strcmp(key, "pcsx_rearmed_gpu_thread_rendering")) return "disabled";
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

// ---------------------------------------------------------------- libretro glue

enum { kMaxFrameW = 2048, kMaxFrameH = 1024 };
static uint32_t *g_frame;  // last game picture, ARGB8888
static int g_frame_w = 320, g_frame_h = 240;
static bool g_have_frame;
static enum retro_pixel_format g_pixfmt = RETRO_PIXEL_FORMAT_0RGB1555;
static SDL_AudioDeviceID g_audio_dev;
static const char *g_save_dir_abs, *g_bios_dir_abs;
static bool g_quiet_log;

static void LogCallback(enum retro_log_level level, const char *fmt, ...) {
  if (g_quiet_log && level < RETRO_LOG_WARN)
    return;
  va_list ap;
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
}

static SDL_GameController *g_pad;  // a pad SDL knows (Xbox / PlayStation / 8BitDo / Switch...)
static SDL_Joystick *g_rawpad;     // any other pad: raw buttons/axes/hats
static bool RumbleCallback(unsigned port, enum retro_rumble_effect effect, uint16_t strength) {
  static uint16_t s[2];
  if (port != 0 || effect > RETRO_RUMBLE_WEAK)
    return true;
  s[effect] = strength;
  if (g_pad)
    SDL_GameControllerRumble(g_pad, s[RETRO_RUMBLE_STRONG], s[RETRO_RUMBLE_WEAK], 300);
  else if (g_rawpad)
    SDL_JoystickRumble(g_rawpad, s[RETRO_RUMBLE_STRONG], s[RETRO_RUMBLE_WEAK], 300);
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
  case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
    enum retro_pixel_format f = *(const enum retro_pixel_format *)data;
    if (f != RETRO_PIXEL_FORMAT_RGB565 && f != RETRO_PIXEL_FORMAT_XRGB8888 && f != RETRO_PIXEL_FORMAT_0RGB1555)
      return false;
    g_pixfmt = f;
    return true;
  }
  case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
    *(const char **)data = g_bios_dir_abs;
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
  case RETRO_ENVIRONMENT_GET_RUMBLE_INTERFACE:
    ((struct retro_rumble_interface *)data)->set_rumble_state = RumbleCallback;
    return true;
  default:
    return false;
  }
}

static void VideoCallback(const void *data, unsigned width, unsigned height, size_t pitch) {
  if (!data || width == 0 || height == 0 || width > kMaxFrameW || height > kMaxFrameH)
    return;  // dupe: keep the last picture
  for (unsigned y = 0; y < height; y++) {
    const uint8_t *row = (const uint8_t *)data + y * pitch;
    uint32_t *dst = g_frame + (size_t)y * width;
    if (g_pixfmt == RETRO_PIXEL_FORMAT_XRGB8888) {
      memcpy(dst, row, width * 4);
    } else if (g_pixfmt == RETRO_PIXEL_FORMAT_RGB565) {
      const uint16_t *src = (const uint16_t *)row;
      for (unsigned x = 0; x < width; x++) {
        uint32_t c = src[x];
        uint32_t r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
        dst[x] = 0xff000000u | (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
      }
    } else {
      const uint16_t *src = (const uint16_t *)row;
      for (unsigned x = 0; x < width; x++) {
        uint32_t c = src[x];
        uint32_t r = (c >> 10) & 31, g = (c >> 5) & 31, b = c & 31;
        dst[x] = 0xff000000u | (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
      }
    }
  }
  g_frame_w = (int)width;
  g_frame_h = (int)height;
  g_have_frame = true;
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

// What the core sees: a DualShock on port 1 (libretro joypad bits + two analog sticks).
static uint32_t g_joy;        // RETRO_DEVICE_ID_JOYPAD_* bits
static int16_t g_ana[2][2];   // [left/right][x/y]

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
    if (SDL_IsGameController(i) && (g_pad = SDL_GameControllerOpen(i)) != NULL) {
      if (g_rawpad) { SDL_JoystickClose(g_rawpad); g_rawpad = NULL; }
      if (!g_pad_customized) memcpy(g_cfg.pad, kDefaultPad, sizeof(kDefaultPad));
      return;
    }
  }
  if (g_rawpad)
    return;
  for (int i = 0; i < SDL_NumJoysticks(); i++) {
    if ((g_rawpad = SDL_JoystickOpen(i)) != NULL) {
      if (!g_pad_customized) memcpy(g_cfg.pad, kDefaultRawPad, sizeof(kDefaultRawPad));
      return;
    }
  }
}

static void CloseGamepadIfGone(void) {
  if (g_pad && !SDL_GameControllerGetAttached(g_pad)) {
    SDL_GameControllerClose(g_pad);
    g_pad = NULL;
  }
  if (g_rawpad && !SDL_JoystickGetAttached(g_rawpad)) {
    SDL_JoystickClose(g_rawpad);
    g_rawpad = NULL;
  }
  OpenGamepad();
}

static const char *PadName(void) {
  const char *n = g_pad ? SDL_GameControllerName(g_pad) : g_rawpad ? SDL_JoystickName(g_rawpad) : NULL;
  return n ? n : "";
}

enum { kAxisPress = 16000 };

static bool PadPressed(const PadBind *b) {
  switch (b->kind) {
  case kPB_Button: return g_pad && SDL_GameControllerGetButton(g_pad, (SDL_GameControllerButton)b->idx);
  case kPB_AxisPos: return g_pad && SDL_GameControllerGetAxis(g_pad, (SDL_GameControllerAxis)b->idx) > kAxisPress;
  case kPB_AxisNeg: return g_pad && SDL_GameControllerGetAxis(g_pad, (SDL_GameControllerAxis)b->idx) < -kAxisPress;
  case kPB_JButton: return g_rawpad && SDL_JoystickGetButton(g_rawpad, b->idx);
  case kPB_JAxisPos: return g_rawpad && SDL_JoystickGetAxis(g_rawpad, b->idx) > kAxisPress;
  case kPB_JAxisNeg: return g_rawpad && SDL_JoystickGetAxis(g_rawpad, b->idx) < -kAxisPress;
  case kPB_JHat: return g_rawpad && (SDL_JoystickGetHat(g_rawpad, b->idx) & b->val);
  }
  return false;
}

static int16_t Axis(SDL_GameControllerAxis a) {
  int v = g_pad ? SDL_GameControllerGetAxis(g_pad, a) : 0;
  return (int16_t)(v < -32767 ? -32767 : v);
}

static void ReadInput(void) {
  const Uint8 *ks = SDL_GetKeyboardState(NULL);
  bool k[kNumInputs];
  for (int i = 0; i < kNumInputs; i++)
    k[i] = (g_cfg.keys[i] != SDLK_UNKNOWN && ks[SDL_GetScancodeFromKey(g_cfg.keys[i])] != 0) ||
           PadPressed(&g_cfg.pad[i]);
  uint32_t j = 0;
  // libretro -> PS1: B = X (cross), A = circle, Y = square, X = triangle.
  if (k[kCross]) j |= 1u << RETRO_DEVICE_ID_JOYPAD_B;
  if (k[kCircle]) j |= 1u << RETRO_DEVICE_ID_JOYPAD_A;
  if (k[kSquare]) j |= 1u << RETRO_DEVICE_ID_JOYPAD_Y;
  if (k[kTriangle]) j |= 1u << RETRO_DEVICE_ID_JOYPAD_X;
  if (k[kL1]) j |= 1u << RETRO_DEVICE_ID_JOYPAD_L;
  if (k[kR1]) j |= 1u << RETRO_DEVICE_ID_JOYPAD_R;
  if (k[kL2]) j |= 1u << RETRO_DEVICE_ID_JOYPAD_L2;
  if (k[kR2]) j |= 1u << RETRO_DEVICE_ID_JOYPAD_R2;
  if (k[kStart]) j |= 1u << RETRO_DEVICE_ID_JOYPAD_START;
  if (k[kSelect]) j |= 1u << RETRO_DEVICE_ID_JOYPAD_SELECT;
  int lx = k[kRight] - k[kLeft], ly = k[kDown] - k[kUp];
  // Direction keys: the left stick (analog games) and, unless walking slowly, the D-pad too
  // (games that only read the digital pad).
  if (!k[kWalk]) {
    if (ly < 0) j |= 1u << RETRO_DEVICE_ID_JOYPAD_UP;
    if (ly > 0) j |= 1u << RETRO_DEVICE_ID_JOYPAD_DOWN;
    if (lx < 0) j |= 1u << RETRO_DEVICE_ID_JOYPAD_LEFT;
    if (lx > 0) j |= 1u << RETRO_DEVICE_ID_JOYPAD_RIGHT;
  }
  int amp = k[kWalk] ? 14000 : 32767;
  if (lx && ly)
    amp = amp * 7071 / 10000;  // keep diagonals on the circle
  int ax = lx * amp, ay = ly * amp, rx = 0, ry = 0;

  // The analog sticks are always the pad's own sticks (the buttons come from the bindings above).
  int px = 0, py = 0;
  if (g_pad) {
    px = Axis(SDL_CONTROLLER_AXIS_LEFTX);
    py = Axis(SDL_CONTROLLER_AXIS_LEFTY);
    rx = Axis(SDL_CONTROLLER_AXIS_RIGHTX);
    ry = Axis(SDL_CONTROLLER_AXIS_RIGHTY);
    if (SDL_GameControllerGetButton(g_pad, SDL_CONTROLLER_BUTTON_LEFTSTICK)) j |= 1u << RETRO_DEVICE_ID_JOYPAD_L3;
    if (SDL_GameControllerGetButton(g_pad, SDL_CONTROLLER_BUTTON_RIGHTSTICK)) j |= 1u << RETRO_DEVICE_ID_JOYPAD_R3;
  } else if (g_rawpad && SDL_JoystickNumAxes(g_rawpad) >= 2) {
    px = SDL_JoystickGetAxis(g_rawpad, 0);
    py = SDL_JoystickGetAxis(g_rawpad, 1);
  }
  if (px * px + py * py < 6000 * 6000) px = py = 0;  // dead zone
  if (px * px + py * py > ax * ax + ay * ay) { ax = px; ay = py; }
  if (ax < -32767) ax = -32767;
  if (ay < -32767) ay = -32767;
  g_joy = j;
  g_ana[0][0] = (int16_t)ax; g_ana[0][1] = (int16_t)ay;
  g_ana[1][0] = (int16_t)rx; g_ana[1][1] = (int16_t)ry;
}

// ---------------------------------------------------------------- disc

static bool DiscIsTheGame(void) {
  const char *ids = GAME_CD_IDS;
  size_t n = strlen(CdromId);
  if (!n)
    return false;
  for (const char *p = ids; *p;) {
    size_t len = strcspn(p, "|");
    if (len == n && !strncmp(p, CdromId, n))
      return true;
    p += len;
    if (*p == '|') p++;
  }
  return false;
}

static bool g_game_loaded;

// Loads the disc image into the core and checks that it is this game.
static bool TryDisc(const char *path) {
  struct stat st;
  if (!path || !path[0] || stat(path, &st) != 0)
    return false;
  if (g_game_loaded) {
    retro_unload_game();
    g_game_loaded = false;
  }
  struct retro_game_info game = { path, NULL, 0, NULL };
  if (!retro_load_game(&game))
    return false;
  g_game_loaded = true;
  if (!DiscIsTheGame()) {
    fprintf(stderr, "disc %s has serial '%s'\n", path, CdromId);
    retro_unload_game();
    g_game_loaded = false;
    return false;
  }
  return true;
}

#ifdef _WIN32
#define WIDE2(s) L##s
#define WIDE(s) WIDE2(s)
static bool Utf16ToUtf8(const wchar_t *in, char *out, int len) {
  return WideCharToMultiByte(CP_UTF8, 0, in, -1, out, len, NULL, NULL) > 0;
}

// A disc image next to the .exe (or in a folder next to it, one level down).
static bool FindDiscNextToGame(void) {
  static const wchar_t *const kPatterns[] = {
    L"*.cue", L"*.chd", L"*.pbp", L"*.m3u", L"*.bin", L"*.iso", L"*.img",
    L"*\\*.cue", L"*\\*.chd", L"*\\*.pbp", L"*\\*.bin",
  };
  for (int i = 0; i < (int)(sizeof(kPatterns) / sizeof(kPatterns[0])); i++) {
    const wchar_t *pat = kPatterns[i];
    wchar_t dir[MAX_PATH] = L"";
    if (wcschr(pat, L'\\')) {
      // one level down: look in every subfolder
      WIN32_FIND_DATAW dd;
      HANDLE hd = FindFirstFileW(L"*", &dd);
      if (hd == INVALID_HANDLE_VALUE)
        continue;
      do {
        if (!(dd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || dd.cFileName[0] == L'.' ||
            !_wcsicmp(dd.cFileName, L"saves") || !_wcsicmp(dd.cFileName, L"bios"))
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
    (void)dir;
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
      L"Este jogo não vem com os dados do disco. Na primeira vez, escolha a sua imagem do CD de "
      L"\"" WIDE(GAME_TITLE) L"\" de PlayStation (arquivo .cue, .bin, .chd ou .pbp).\n\n"
      L"Dica: se você colocar o jogo na mesma pasta do .exe, ele acha sozinho.\n"
      L"Isso só é feito uma vez: depois o jogo abre direto.",
      WIDE(GAME_TITLE), MB_OKCANCEL | MB_ICONINFORMATION) != IDOK)
    return false;
  for (;;) {
    wchar_t wpath[MAX_PATH * 2] = { 0 };
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrTitle = L"Escolha o seu CD de " WIDE(GAME_TITLE);
    ofn.lpstrFilter = L"Imagem de CD de PlayStation (*.cue;*.bin;*.chd;*.pbp;*.iso;*.img;*.m3u)\0"
                      L"*.cue;*.bin;*.chd;*.pbp;*.iso;*.img;*.m3u\0Todos os arquivos\0*.*\0";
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
    MessageBoxW(NULL, L"Esse arquivo não é o CD americano de \"" WIDE(GAME_TITLE) L"\" (" WIDE(GAME_CD_LABEL)
                L"). Escolha outro.\n\nSe você tem .bin e .cue, escolha o .cue.", WIDE(GAME_TITLE), MB_ICONWARNING);
  }
}

#else  // macOS / Linux
#include <dirent.h>
#include <strings.h>

static char g_app_dir[1024];  // folder with the game (on macOS: the folder holding the .app)
static char g_res_dir[1024];  // macOS: the app's Contents/Resources (the disc can live in jogo/)

static bool HasExt(const char *name, const char *const *exts) {
  const char *dot = strrchr(name, '.');
  if (!dot)
    return false;
  for (; *exts; exts++)
    if (!strcasecmp(dot + 1, *exts))
      return true;
  return false;
}

// A disc image in dir (or one folder down). Descriptor files (.cue...) before raw images.
static bool FindDiscInDir(const char *dir, int depth) {
  static const char *const kFirst[] = { "cue", "chd", "pbp", "m3u", NULL };
  static const char *const kThen[] = { "bin", "iso", "img", NULL };
  const char *const *passes[2] = { kFirst, kThen };
  for (int pass = 0; pass < 2; pass++) {
    DIR *d = opendir(dir);
    if (!d)
      return false;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
      if (e->d_name[0] == '.' || !HasExt(e->d_name, passes[pass]))
        continue;
      char path[2048];
      snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
      if (TryDisc(path)) {
        closedir(d);
        snprintf(g_cfg.disc_path, sizeof(g_cfg.disc_path), "%s", path);
        return true;
      }
    }
    closedir(d);
  }
  if (depth > 0) {
    DIR *d = opendir(dir);
    if (!d)
      return false;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
      if (e->d_name[0] == '.' || !strcmp(e->d_name, "saves") || !strcmp(e->d_name, "bios") ||
          HasExt(e->d_name, (const char *const[]){ "app", NULL }))
        continue;
      char sub[2048];
      struct stat st;
      snprintf(sub, sizeof(sub), "%s/%s", dir, e->d_name);
      if (stat(sub, &st) == 0 && S_ISDIR(st.st_mode) && FindDiscInDir(sub, depth - 1)) {
        closedir(d);
        return true;
      }
    }
    closedir(d);
  }
  return false;
}

#ifdef __APPLE__
static int AskButtons(const char *msg, SDL_MessageBoxFlags flags, const char *ok, const char *cancel) {
  SDL_MessageBoxButtonData buttons[2] = {
    { SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, cancel },
    { SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, ok },
  };
  SDL_MessageBoxData data = { flags, NULL, GAME_TITLE, msg, cancel ? 2 : 1, cancel ? buttons : buttons + 1, NULL };
  int pressed = 0;
  if (SDL_ShowMessageBox(&data, &pressed) != 0)
    return 0;
  return pressed;
}

// The macOS file picker, through AppleScript (no Objective-C needed).
static bool PickFileMac(char *out, size_t size) {
  FILE *p = popen("/usr/bin/osascript -e 'POSIX path of (choose file with prompt \"Escolha o seu CD de "
                  GAME_TITLE " (.cue, .chd ou .pbp)\")' 2>/dev/null", "r");
  if (!p)
    return false;
  bool ok = fgets(out, (int)size, p) != NULL;
  pclose(p);
  if (!ok)
    return false;
  out[strcspn(out, "\r\n")] = 0;
  return out[0] != 0;
}

static bool AskForDisc(void) {
  if (!AskButtons("Bem-vindo ao Port's Room!\n\n"
                  "Este jogo não vem com os dados do disco. Na primeira vez, escolha a sua imagem do CD de \""
                  GAME_TITLE "\" de PlayStation (arquivo .cue com o .bin, .chd ou .pbp).\n\n"
                  "Dica: se você colocar o jogo na mesma pasta do app, ele acha sozinho.\n"
                  "Isso só é feito uma vez: depois o jogo abre direto.",
                  SDL_MESSAGEBOX_INFORMATION, "Escolher...", "Cancelar"))
    return false;
  for (;;) {
    char path[1024];
    if (!PickFileMac(path, sizeof(path)))
      return false;
    if (TryDisc(path)) {
      snprintf(g_cfg.disc_path, sizeof(g_cfg.disc_path), "%s", path);
      return true;
    }
    if (!AskButtons("Esse arquivo não é o CD americano de \"" GAME_TITLE "\" (" GAME_CD_LABEL
                    "). Escolha outro.\n\nSe você tem .bin e .cue, escolha o .cue.",
                    SDL_MESSAGEBOX_WARNING, "Escolher outro...", "Cancelar"))
      return false;
  }
}
#endif
#endif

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
  return false;
#else
  // macOS: a disc packed inside the app (Contents/Resources/jogo) wins: nothing to ask.
  if (g_res_dir[0] && FindDiscInDir(g_res_dir, 0)) {
    SaveSettings();
    return true;
  }
  if (g_app_dir[0] && FindDiscInDir(g_app_dir, 1)) {
    SaveSettings();
    return true;
  }
#ifdef __APPLE__
  if (FindDiscInDir(".", 1) || AskForDisc()) {
    SaveSettings();
    return true;
  }
#else
  ShowError("Coloque a imagem do CD de " GAME_TITLE " ao lado do jogo ou passe na linha de comando.");
#endif
  return false;
#endif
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

static uint8_t *g_card_copy;

static void LoadCard(void) {
  uint8_t *mem = (uint8_t *)retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
  size_t size = retro_get_memory_size(RETRO_MEMORY_SAVE_RAM), n = 0;
  if (!mem || !size)
    return;
  uint8_t *d = (uint8_t *)ReadWholeFile(CARD_PATH, &n);
  if (d && n == size)
    memcpy(mem, d, size);
  free(d);
  g_card_copy = (uint8_t *)malloc(size);
  memcpy(g_card_copy, mem, size);
}

static void FlushCard(bool force) {
  uint8_t *mem = (uint8_t *)retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
  size_t size = retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
  if (!mem || !g_card_copy || (!force && !memcmp(mem, g_card_copy, size)))
    return;
  if (WriteWholeFile(CARD_PATH, mem, size))
    memcpy(g_card_copy, mem, size);
}

static SDL_Window *g_window;
static SDL_Renderer *g_renderer;
static char g_status[96];
static Uint32 g_status_until;
static bool g_paused;   // the menu is open
static bool g_started;  // false while the start menu is the first screen
enum { kPausedVolumePercent = 35 };
static void *g_pause_state;  // exact game state when the pause menu opened
static size_t g_pause_state_size;
static uint32_t *g_pause_frame;  // the picture at that moment (the core may repeat its last
static int g_pause_frame_w, g_pause_frame_h;  // picture on the first frame after a state load)

static void UpdateTitle(void) {
  if (!g_window)
    return;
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
    void *buf = malloc(size);
    ok = buf && retro_serialize(buf, size) && WriteWholeFile(STATE_PATH, buf, size);
    free(buf);
  }
  Status(ok ? TR("Estado salvo (F9 carrega)", "State saved (F9 loads)")
            : TR("Não consegui salvar o estado", "Could not save the state"));
}

static bool LoadState(void) {
  size_t size = 0;
  void *buf = ReadWholeFile(STATE_PATH, &size);
  bool ok = buf && retro_unserialize(buf, size);
  free(buf);
  Status(ok ? TR("Estado carregado", "State loaded")
            : (buf ? TR("Não consegui carregar o estado", "Could not load the state")
                   : TR("Nenhum estado salvo ainda (F5 salva)", "No saved state yet (F5 saves)")));
  return ok;
}

// ---------------------------------------------------------------- presentation

static void ApplyFullscreen(void) {
  if (!g_window)
    return;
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
// drawn on the CPU into a 640x480 image (8x8 font) and shown like the game.

enum { kUiW = 320, kUiH = 240, kUiScale = 2, kUiPW = kUiW * kUiScale, kUiPH = kUiH * kUiScale };
static uint32_t g_ui[kUiPW * kUiPH];      // ABGR (RGBA bytes), top row first
static uint32_t g_ui_bg[kUiPW * kUiPH];   // darkened copy of the paused game picture

enum { kScreen_Main, kScreen_Controls, kScreen_Pad };
static int g_screen, g_item, g_ctl_item, g_ctl_scroll;
static bool g_waiting_for_key, g_quit;
static int16_t g_axis_rest[32];  // raw pad axes when "press a button" started (triggers rest at -32768)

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
  UiFillRect(x, y, w, h, Rgb(16, 22, 48));
}

// What each button does in the game (X, square, circle, triangle, L1, R1, L2, R2, Start, Select).
#ifndef GAME_LABELS_PT
#define GAME_LABELS_PT "X", "Quadrado", "Bola", "Triângulo", "L1", "R1", "L2", "R2", "Start", "Select"
#define GAME_LABELS_EN "Cross", "Square", "Circle", "Triangle", "L1", "R1", "L2", "R2", "Start", "Select"
#endif
static const char *const kInputLabels[2][kNumInputs] = {
  { "Cima", "Baixo", "Esquerda", "Direita", "Andar devagar", GAME_LABELS_PT },
  { "Up", "Down", "Left", "Right", "Walk slowly", GAME_LABELS_EN },
};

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

static const char *PadBindLabel(const PadBind *b) {
  static char buf[48];
  switch (b->kind) {
  case kPB_Button:
    switch (b->idx) {
    case SDL_CONTROLLER_BUTTON_A: return "A";
    case SDL_CONTROLLER_BUTTON_B: return "B";
    case SDL_CONTROLLER_BUTTON_X: return "X";
    case SDL_CONTROLLER_BUTTON_Y: return "Y";
    case SDL_CONTROLLER_BUTTON_BACK: return "Select";
    case SDL_CONTROLLER_BUTTON_GUIDE: return "Home";
    case SDL_CONTROLLER_BUTTON_START: return "Start";
    case SDL_CONTROLLER_BUTTON_LEFTSTICK: return "L3";
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return "R3";
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return "LB";
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return "RB";
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return TR("Direc. cima", "D-pad up");
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return TR("Direc. baixo", "D-pad down");
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return TR("Direc. esq.", "D-pad left");
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return TR("Direc. dir.", "D-pad right");
    }
    snprintf(buf, sizeof(buf), "%s %d", TR("Botão", "Button"), b->idx);
    return buf;
  case kPB_AxisPos: case kPB_AxisNeg:
    if (b->idx == SDL_CONTROLLER_AXIS_TRIGGERLEFT) return "LT";
    if (b->idx == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) return "RT";
    snprintf(buf, sizeof(buf), "%s %s%s", b->idx <= SDL_CONTROLLER_AXIS_LEFTY ? TR("Anal. E", "L stick") : TR("Anal. D", "R stick"),
             (b->idx == SDL_CONTROLLER_AXIS_LEFTX || b->idx == SDL_CONTROLLER_AXIS_RIGHTX) ? "X" : "Y", b->kind == kPB_AxisPos ? "+" : "-");
    return buf;
  case kPB_JButton: snprintf(buf, sizeof(buf), "%s %d", TR("Botão", "Button"), b->idx); return buf;
  case kPB_JAxisPos: case kPB_JAxisNeg: snprintf(buf, sizeof(buf), "%s %d%s", TR("Eixo", "Axis"), b->idx, b->kind == kPB_JAxisPos ? "+" : "-"); return buf;
  case kPB_JHat:
    snprintf(buf, sizeof(buf), "%s", b->val == SDL_HAT_UP ? TR("Direc. cima", "D-pad up") : b->val == SDL_HAT_DOWN ? TR("Direc. baixo", "D-pad down")
             : b->val == SDL_HAT_LEFT ? TR("Direc. esq.", "D-pad left") : TR("Direc. dir.", "D-pad right"));
    return buf;
  }
  return TR("(nenhum)", "(none)");
}

enum { kItem_Play, kItem_Save, kItem_Load, kItem_Controls, kItem_Pad, kItem_Volume, kItem_Language,
       kItem_Graphics, kItem_Fullscreen, kItem_Quit, kItem_Max };
enum { kCtlRows = kNumInputs + 2, kCtlVisible = 13 };  // inputs + "Restaurar padrão" + "Voltar"

static int MenuItems(int *items) {
  int n = 0;
  items[n++] = kItem_Play;
  if (g_started)
    items[n++] = kItem_Save;
  if (g_started || HaveSavedState())
    items[n++] = kItem_Load;
  items[n++] = kItem_Controls;
  items[n++] = kItem_Pad;
  items[n++] = kItem_Volume;
  items[n++] = kItem_Language;
  items[n++] = kItem_Graphics;
  items[n++] = kItem_Fullscreen;
  items[n++] = kItem_Quit;
  return n;
}

#ifndef GAME_MENU_BG1
#define GAME_MENU_BG1 0x101830
#define GAME_MENU_BG2 0x040408
#endif
#ifndef GAME_MENU_BIG
#define GAME_MENU_BIG GAME_TITLE
#define GAME_MENU_SMALL ""
#endif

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
    int bw = 240, bh = 12 + n * 14, bx = (kUiW - bw) / 2, by;
    if (g_started) {
      by = (kUiH - bh) / 2 + 6;
      UiCentered(by - 18, TR("PAUSADO", "PAUSED"), kYellow);
    } else {
      UiCentered(14, GAME_MENU_SMALL, kGray);
      int size = TextWidthN(GAME_MENU_BIG, 3) <= kUiW - 8 ? 3 : 2;
      UiCenteredN(28, GAME_MENU_BIG, kYellow, size);
      UiCentered(28 + 8 * size + 8, "Port's Room", kAccent);
      by = 84;
    }
    UiBox(bx, by, bw, bh);
    for (int i = 0; i < n; i++) {
      char label[64];
      switch (items[i]) {
      case kItem_Play: snprintf(label, sizeof(label), "%s", g_started ? TR("Continuar", "Continue") : TR("Jogar", "Play")); break;
      case kItem_Save: snprintf(label, sizeof(label), "%s", TR("Salvar estado", "Save state")); break;
      case kItem_Load: snprintf(label, sizeof(label), "%s", TR("Carregar estado", "Load state")); break;
      case kItem_Controls: snprintf(label, sizeof(label), "%s", TR("Teclado", "Keyboard")); break;
      case kItem_Pad: snprintf(label, sizeof(label), "%s", TR("Controle", "Gamepad")); break;
      case kItem_Volume: snprintf(label, sizeof(label), "Volume     < %d%% >", g_cfg.volume); break;
      case kItem_Language: snprintf(label, sizeof(label), "%s", TR("Idioma     < Português >", "Language   < English >")); break;
      case kItem_Graphics: snprintf(label, sizeof(label), "%s", g_cfg.hires ? TR("Gráficos   < Nítidos >", "Graphics   < Sharp >") : TR("Gráficos   < Originais >", "Graphics   < Original >")); break;
      case kItem_Fullscreen: snprintf(label, sizeof(label), "%s", g_cfg.fullscreen ? TR("Tela cheia < Sim >", "Fullscreen < Yes >") : TR("Tela cheia < Não >", "Fullscreen < No >")); break;
      case kItem_Quit: snprintf(label, sizeof(label), "%s", TR("Sair do jogo", "Quit game")); break;
      }
      int y = by + 7 + i * 14;
      bool sel = i == g_item;
      if (sel)
        UiText(bx + 8, y, ">", kYellow);
      UiText(bx + 22, y, label, sel ? kYellow : kWhite);
    }
    if (status)
      UiCentered(kUiH - 18, g_status, kWhite);
    else if (items[g_item] == kItem_Language)
      UiCentered(kUiH - 18, TR("Os textos do jogo seguem o CD (aqui, inglês)", "In-game text follows the disc"), kGray);
    else if (items[g_item] == kItem_Pad)
      UiCentered(kUiH - 18, (g_pad || g_rawpad) ? PadName() : TR("Nenhum controle conectado", "No gamepad connected"), kGray);
    else if (items[g_item] == kItem_Graphics)
      UiCentered(kUiH - 18, TR("Nítidos: 3D com o dobro da resolução", "Sharp: 3D at twice the resolution"), kGray);
    else if (g_started)
      UiCentered(kUiH - 18, TR("Esc volta ao jogo", "Esc returns to the game"), kGray);
    else
      UiCentered(kUiH - 18, TR("Esc pausa o jogo", "Esc pauses the game"), kGray);
  } else {
    bool pad = g_screen == kScreen_Pad;
    UiBox(14, 10, 292, 222);
    if (pad) {
      char t[64];
      const char *name = PadName();
      if (!name[0])
        snprintf(t, sizeof(t), "%s", TR("CONTROLE (nenhum conectado)", "GAMEPAD (none connected)"));
      else
        snprintf(t, sizeof(t), "%s: %.24s", TR("CONTROLE", "GAMEPAD"), name);
      UiCentered(16, t, kYellow);
    } else {
      UiCentered(16, TR("CONTROLES (TECLADO)", "CONTROLS (KEYBOARD)"), kYellow);
    }
    if (g_ctl_item < g_ctl_scroll) g_ctl_scroll = g_ctl_item;
    if (g_ctl_item >= g_ctl_scroll + kCtlVisible) g_ctl_scroll = g_ctl_item - kCtlVisible + 1;
    for (int row = 0; row < kCtlVisible; row++) {
      int i = g_ctl_scroll + row, y = 34 + row * 13;
      if (i >= kCtlRows) break;
      bool sel = i == g_ctl_item;
      uint32_t c = sel ? kYellow : kWhite;
      if (i < kNumInputs) {
        UiText(24, y, kInputLabels[g_cfg.lang][i], c);
        const char *k = (sel && g_waiting_for_key) ? "..." : pad ? PadBindLabel(&g_cfg.pad[i]) : KeyLabel(g_cfg.keys[i]);
        UiText(298 - TextWidth(k), y, k, sel ? kYellow : kAccent);
      } else {
        UiText(24, y, i == kNumInputs ? TR("Restaurar padrão", "Restore defaults") : TR("Voltar", "Back"), c);
      }
    }
    UiCentered(214, g_waiting_for_key ? (pad ? TR("Aperte o botão (Esc cancela)", "Press the button (Esc cancels)")
                                             : TR("Aperte a nova tecla (Esc cancela)", "Press the new key (Esc cancels)"))
                : pad ? TR("A/Enter troca  -  B/Esc volta", "A/Enter changes  -  B/Esc back")
                      : TR("Enter troca a tecla  -  Esc volta", "Enter changes the key  -  Esc goes back"), kGray);
  }
}

// Grab the current game picture as the dimmed menu background.
static void CaptureMenuBackground(void) {
  for (int i = 0; i < kUiPW * kUiPH; i++) g_ui_bg[i] = Rgb(8, 10, 24);
  if (!g_have_frame)
    return;
  int w = g_frame_w, h = g_frame_h;
  for (int y = 0; y < kUiPH; y++) {
    const uint32_t *src = g_frame + (size_t)(y * h / kUiPH) * w;
    for (int x = 0; x < kUiPW; x++) {
      uint32_t c = src[x * w / kUiPW];  // ARGB
      int r = (c >> 16 & 255) >> 2, g = (c >> 8 & 255) >> 2, b = (c & 255) >> 2;  // 25% brightness
      g_ui_bg[y * kUiPW + x] = Rgb(r, g, b);
    }
  }
}

static SDL_Texture *g_game_tex, *g_ui_tex;
static int g_tex_w, g_tex_h;

static void Present(void) {
  if (!g_renderer)
    return;
  int ww, wh;
  SDL_GetRendererOutputSize(g_renderer, &ww, &wh);
  SDL_SetRenderDrawColor(g_renderer, 0, 0, 0, 255);
  SDL_RenderClear(g_renderer);
  // 4:3 picture, as big as fits, centred.
  int dw = ww, dh = ww * 3 / 4;
  if (dh > wh) { dh = wh; dw = wh * 4 / 3; }
  SDL_Rect dst = { (ww - dw) / 2, (wh - dh) / 2, dw, dh };
  if (g_paused) {
    DrawMenu();
    if (!g_ui_tex)
      g_ui_tex = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, kUiPW, kUiPH);
    SDL_UpdateTexture(g_ui_tex, NULL, g_ui, kUiPW * 4);
    SDL_RenderCopy(g_renderer, g_ui_tex, NULL, &dst);
  } else if (g_have_frame) {
    if (!g_game_tex || g_tex_w != g_frame_w || g_tex_h != g_frame_h) {
      if (g_game_tex)
        SDL_DestroyTexture(g_game_tex);
      g_game_tex = SDL_CreateTexture(g_renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, g_frame_w, g_frame_h);
      g_tex_w = g_frame_w;
      g_tex_h = g_frame_h;
    }
    SDL_UpdateTexture(g_game_tex, NULL, g_frame, g_frame_w * 4);
    SDL_RenderCopy(g_renderer, g_game_tex, NULL, &dst);
  }
  SDL_RenderPresent(g_renderer);
}

static void DropPauseState(void) {
  free(g_pause_state);
  g_pause_state = NULL;
}

static bool g_pending_load;  // "Carregar estado" on the start menu: load once the game runs

// Opens (true) or closes (false) the menu. Closing it the first time starts the game.
static void SetPaused(bool paused) {
  if (paused == g_paused)
    return;
  if (paused) {
    CaptureMenuBackground();
    g_screen = kScreen_Main;
    g_item = 0;
    g_waiting_for_key = false;
    // Keep the music going (quieter): the game runs with no input behind the menu and is put
    // back to this exact moment when the menu closes.
    DropPauseState();
    g_pause_state_size = retro_serialize_size();
    g_pause_state = malloc(g_pause_state_size);
    if (!g_pause_state || !retro_serialize(g_pause_state, g_pause_state_size))
      DropPauseState();
    if (!g_pause_frame)
      g_pause_frame = (uint32_t *)malloc((size_t)kMaxFrameW * kMaxFrameH * 4);
    if (g_pause_frame) {
      memcpy(g_pause_frame, g_frame, (size_t)g_frame_w * g_frame_h * 4);
      g_pause_frame_w = g_frame_w;
      g_pause_frame_h = g_frame_h;
    }
  } else {
    SaveSettings();
    if (!g_started)
      g_started = true;
    else if (g_pause_state && retro_unserialize(g_pause_state, g_pause_state_size) && g_pause_frame) {
      memcpy(g_frame, g_pause_frame, (size_t)g_pause_frame_w * g_pause_frame_h * 4);
      g_frame_w = g_pause_frame_w;
      g_frame_h = g_pause_frame_h;
    }
    DropPauseState();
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
  return !g_paused || (g_started && g_pause_state != NULL);
}

enum { kNav_Up, kNav_Down, kNav_Left, kNav_Right, kNav_Ok, kNav_Back };

static void MenuNavigate(int nav) {
  if (g_screen == kScreen_Main) {
    int items[kItem_Max], n = MenuItems(items);
    if (g_item >= n) g_item = n - 1;
    int item = items[g_item];
    bool change = nav == kNav_Left || nav == kNav_Right || nav == kNav_Ok;
    if (nav == kNav_Up) g_item = (g_item + n - 1) % n;
    else if (nav == kNav_Down) g_item = (g_item + 1) % n;
    else if (nav == kNav_Back) { if (g_started) SetPaused(false); }
    else if (item == kItem_Volume && change) {
      int v = g_cfg.volume + (nav == kNav_Left ? -10 : 10);
      if (nav == kNav_Ok && v > 100) v = 0;
      g_cfg.volume = v < 0 ? 0 : v > 100 ? 100 : v;
      UpdateAudioVolume();
      SaveSettings();
    } else if (item == kItem_Language && change) {
      g_cfg.lang = !g_cfg.lang;
      SaveSettings();
    } else if (item == kItem_Graphics && change) {
      g_cfg.hires = !g_cfg.hires;
      g_vars_changed = true;  // the core re-reads its options on the next frame
      SaveSettings();
    } else if (item == kItem_Fullscreen && change) {
      g_cfg.fullscreen = !g_cfg.fullscreen;
      ApplyFullscreen();
      SaveSettings();
    } else if (nav == kNav_Ok) {
      switch (item) {
      case kItem_Play: SetPaused(false); break;
      case kItem_Controls: g_screen = kScreen_Controls; g_ctl_item = 0; break;
      case kItem_Pad: g_screen = kScreen_Pad; g_ctl_item = 0; break;
      case kItem_Save: SaveState(); break;
      case kItem_Load:
        if (!g_started) {
          g_pending_load = true;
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
      if (g_ctl_item < kNumInputs) {
        g_waiting_for_key = true;
        for (int a = 0; a < 32; a++)
          g_axis_rest[a] = (g_rawpad && a < SDL_JoystickNumAxes(g_rawpad)) ? SDL_JoystickGetAxis(g_rawpad, a) : 0;
      } else if (g_ctl_item == kNumInputs) {
        if (g_screen == kScreen_Pad) {
          g_pad_customized = false;
          memcpy(g_cfg.pad, g_rawpad && !g_pad ? kDefaultRawPad : kDefaultPad, sizeof(kDefaultPad));
        } else {
          memcpy(g_cfg.keys, kDefaultKeys, sizeof(kDefaultKeys));
        }
        SaveSettings();
      } else { g_screen = kScreen_Main; SaveSettings(); }
    }
  }
}

static void MenuKey(SDL_Keycode key) {
  if (g_waiting_for_key && g_screen == kScreen_Pad) {
    if (key == SDLK_ESCAPE || key == SDLK_BACKSPACE)
      g_waiting_for_key = false;
    return;
  }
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
  case SDLK_UP: MenuNavigate(kNav_Up); break;
  case SDLK_DOWN: MenuNavigate(kNav_Down); break;
  case SDLK_LEFT: MenuNavigate(kNav_Left); break;
  case SDLK_RIGHT: MenuNavigate(kNav_Right); break;
  case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: MenuNavigate(kNav_Ok); break;
  case SDLK_ESCAPE: case SDLK_BACKSPACE: MenuNavigate(kNav_Back); break;
  default:
    // The player's own keys drive the menu too (WASD by default).
    if (key == g_cfg.keys[kUp]) MenuNavigate(kNav_Up);
    else if (key == g_cfg.keys[kDown]) MenuNavigate(kNav_Down);
    else if (key == g_cfg.keys[kLeft]) MenuNavigate(kNav_Left);
    else if (key == g_cfg.keys[kRight]) MenuNavigate(kNav_Right);
    else if (key == g_cfg.keys[kCross]) MenuNavigate(kNav_Ok);
    else if (key == g_cfg.keys[kTriangle]) MenuNavigate(kNav_Back);
  }
}

// "Press on the pad": the next button/trigger/stick push becomes this input's binding.
static void PadCapture(PadBind b) {
  if (!g_waiting_for_key || g_screen != kScreen_Pad)
    return;
  g_waiting_for_key = false;
  for (int i = 0; i < kNumInputs; i++)
    if (i != g_ctl_item && !memcmp(&g_cfg.pad[i], &b, sizeof(b)))
      g_cfg.pad[i] = g_cfg.pad[g_ctl_item];  // a button does one thing: swap
  g_cfg.pad[g_ctl_item] = b;
  g_pad_customized = true;
  SaveSettings();
}

// Menu navigation with a pad SDL doesn't know: hat/stick to move, the buttons bound to X and
// Start to confirm, triangle/circle to go back.
static void MenuRawPad(const SDL_Event *ev) {
  if (g_waiting_for_key)
    return;
  if (ev->type == SDL_JOYHATMOTION) {
    int v = ev->jhat.value;
    if (v & SDL_HAT_UP) MenuNavigate(kNav_Up);
    else if (v & SDL_HAT_DOWN) MenuNavigate(kNav_Down);
    else if (v & SDL_HAT_LEFT) MenuNavigate(kNav_Left);
    else if (v & SDL_HAT_RIGHT) MenuNavigate(kNav_Right);
  } else if (ev->type == SDL_JOYBUTTONDOWN) {
    PadBind b = { kPB_JButton, ev->jbutton.button, 0 };
    if (!memcmp(&b, &g_cfg.pad[kCross], sizeof(b)) || !memcmp(&b, &g_cfg.pad[kStart], sizeof(b))) MenuNavigate(kNav_Ok);
    else if (!memcmp(&b, &g_cfg.pad[kTriangle], sizeof(b)) || !memcmp(&b, &g_cfg.pad[kCircle], sizeof(b))) MenuNavigate(kNav_Back);
    else if (!memcmp(&b, &g_cfg.pad[kUp], sizeof(b))) MenuNavigate(kNav_Up);
    else if (!memcmp(&b, &g_cfg.pad[kDown], sizeof(b))) MenuNavigate(kNav_Down);
    else if (!memcmp(&b, &g_cfg.pad[kLeft], sizeof(b))) MenuNavigate(kNav_Left);
    else if (!memcmp(&b, &g_cfg.pad[kRight], sizeof(b))) MenuNavigate(kNav_Right);
  } else if (ev->type == SDL_JOYAXISMOTION && ev->jaxis.axis < 2) {
    static int last[2];
    int dir = ev->jaxis.value > 24000 ? 1 : ev->jaxis.value < -24000 ? -1 : 0;
    if (dir && dir != last[ev->jaxis.axis])
      MenuNavigate(ev->jaxis.axis ? (dir < 0 ? kNav_Up : kNav_Down) : (dir < 0 ? kNav_Left : kNav_Right));
    last[ev->jaxis.axis] = dir;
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

// ---------------------------------------------------------------- self test (Linux)

static void SaveBmp(const uint32_t *px, int w, int h, uint32_t fmt, const char *path) {
  SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom((void *)px, w, h, 32, w * 4, fmt);
  SDL_SaveBMP(s, path);
  SDL_FreeSurface(s);
}

static void SaveShot(const char *out, int frame) {
  if (!g_have_frame)
    return;
  char path[600];
  snprintf(path, sizeof(path), "%s_%05d.bmp", out, frame);
  SaveBmp(g_frame, g_frame_w, g_frame_h, SDL_PIXELFORMAT_ARGB8888, path);
}

// Script: "frame:keys,frame:keys" pressing named inputs (X,Q=square,O=circle,T=triangle,
// S=Start,E=Select,1/2=L1/R1,3/4=L2/R2, U/D/L/R = stick+D-pad) from that frame until the next
// entry. Env PORTSROOM_TESTE_TECLAS. Screens every PORTSROOM_TESTE_A_CADA frames.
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
    case 'X': j |= 1u << RETRO_DEVICE_ID_JOYPAD_B; break;
    case 'O': j |= 1u << RETRO_DEVICE_ID_JOYPAD_A; break;
    case 'Q': j |= 1u << RETRO_DEVICE_ID_JOYPAD_Y; break;
    case 'T': j |= 1u << RETRO_DEVICE_ID_JOYPAD_X; break;
    case 'S': j |= 1u << RETRO_DEVICE_ID_JOYPAD_START; break;
    case 'E': j |= 1u << RETRO_DEVICE_ID_JOYPAD_SELECT; break;
    case '1': j |= 1u << RETRO_DEVICE_ID_JOYPAD_L; break;
    case '2': j |= 1u << RETRO_DEVICE_ID_JOYPAD_R; break;
    case '3': j |= 1u << RETRO_DEVICE_ID_JOYPAD_L2; break;
    case '4': j |= 1u << RETRO_DEVICE_ID_JOYPAD_R2; break;
    case 'U': *ay = -32767; j |= 1u << RETRO_DEVICE_ID_JOYPAD_UP; break;
    case 'D': *ay = 32767; j |= 1u << RETRO_DEVICE_ID_JOYPAD_DOWN; break;
    case 'L': *ax = -32767; j |= 1u << RETRO_DEVICE_ID_JOYPAD_LEFT; break;
    case 'R': *ax = 32767; j |= 1u << RETRO_DEVICE_ID_JOYPAD_RIGHT; break;
    }
  }
  return j;
}

// Gamepad check with SDL virtual joysticks (env PORTSROOM_TESTE_CONTROLE): default buttons,
// remapping from the menu, and a pad SDL doesn't know (raw buttons + hat).
static int TestGamepad(void) {
  int fails = 0;
#define CHECK(cond, what) do { bool ok_ = (cond); fprintf(stderr, "[controle] %s: %s\n", what, ok_ ? "ok" : "FALHOU"); fails += !ok_; } while (0)
  for (int type = 0; type < 2; type++) {
    int dev = SDL_JoystickAttachVirtual(type ? SDL_JOYSTICK_TYPE_UNKNOWN : SDL_JOYSTICK_TYPE_GAMECONTROLLER,
                                        6, type ? 12 : SDL_CONTROLLER_BUTTON_MAX, 1);
    SDL_PumpEvents();
    OpenGamepad();
    fprintf(stderr, "[controle] virtual %s: gc=%d raw=%d nome=%s\n", type ? "desconhecido" : "conhecido", g_pad != NULL, g_rawpad != NULL, PadName());
    SDL_Joystick *vj = g_pad ? SDL_GameControllerGetJoystick(g_pad) : g_rawpad;
    if (!vj) { fails++; continue; }
    if (!type) {
      SDL_JoystickSetVirtualButton(vj, SDL_CONTROLLER_BUTTON_A, 1);
      SDL_JoystickUpdate(); SDL_GameControllerUpdate();
      ReadInput();
      CHECK(g_joy & (1u << RETRO_DEVICE_ID_JOYPAD_B), "A = X do PS1");
      SDL_JoystickSetVirtualButton(vj, SDL_CONTROLLER_BUTTON_A, 0);
      SDL_JoystickSetVirtualAxis(vj, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767);
      SDL_JoystickUpdate(); SDL_GameControllerUpdate();
      ReadInput();
      CHECK(g_joy & (1u << RETRO_DEVICE_ID_JOYPAD_R2), "RT = R2");
      SDL_JoystickSetVirtualAxis(vj, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 0);
      SDL_JoystickSetVirtualAxis(vj, SDL_CONTROLLER_AXIS_LEFTX, 32767);
      SDL_JoystickUpdate(); SDL_GameControllerUpdate();
      ReadInput();
      CHECK(g_ana[0][0] > 30000, "analógico esquerdo");
      SDL_JoystickSetVirtualAxis(vj, SDL_CONTROLLER_AXIS_LEFTX, 0);
      // remap: X (cross) -> B button, via the menu
      g_paused = true; g_screen = kScreen_Pad; g_ctl_item = kCross;
      MenuNavigate(kNav_Ok);
      PadCapture((PadBind){ kPB_Button, SDL_CONTROLLER_BUTTON_B, 0 });
      SDL_JoystickSetVirtualButton(vj, SDL_CONTROLLER_BUTTON_B, 1);
      SDL_JoystickUpdate(); SDL_GameControllerUpdate();
      ReadInput();
      CHECK((g_joy & (1u << RETRO_DEVICE_ID_JOYPAD_B)) && (g_joy & (1u << RETRO_DEVICE_ID_JOYPAD_A)) == 0,
            "remapeado: B = X do PS1 (e Bola foi para A)");
      CHECK(g_cfg.pad[kCircle].kind == kPB_Button && g_cfg.pad[kCircle].idx == SDL_CONTROLLER_BUTTON_A, "troca automática");
      SDL_JoystickSetVirtualButton(vj, SDL_CONTROLLER_BUTTON_B, 0);
      SDL_GameControllerClose(g_pad); g_pad = NULL;
    } else {
      SDL_JoystickSetVirtualButton(vj, 1, 1);
      SDL_JoystickSetVirtualHat(vj, 0, SDL_HAT_LEFT);
      SDL_JoystickUpdate();
      ReadInput();
      CHECK(g_joy & (1u << RETRO_DEVICE_ID_JOYPAD_B), "desconhecido: botão 1 = X do PS1");
      CHECK(g_joy & (1u << RETRO_DEVICE_ID_JOYPAD_LEFT), "desconhecido: direcional (hat)");
      SDL_JoystickSetVirtualButton(vj, 1, 0);
      SDL_JoystickSetVirtualHat(vj, 0, 0);
      SDL_JoystickClose(g_rawpad); g_rawpad = NULL;
    }
    SDL_JoystickDetachVirtual(dev);
    g_pad_customized = false;
  }
  g_paused = false; g_screen = kScreen_Main;
#undef CHECK
  fprintf(stderr, "[controle] %s\n", fails ? "COM FALHAS" : "tudo certo");
  return fails;
}

static int RunSelfTest(int frames, const char *out) {
  if (getenv("PORTSROOM_TESTE_CONTROLE") && TestGamepad())
    return 2;
  const char *every_env = getenv("PORTSROOM_TESTE_A_CADA");
  int every = every_env ? atoi(every_env) : 300;
  const char *script = getenv("PORTSROOM_TESTE_TECLAS");
  const char *state_at_env = getenv("PORTSROOM_TESTE_SALVAR_EM");  // frame: write a state file
  int state_at = state_at_env ? atoi(state_at_env) : 0;
  if (getenv("PORTSROOM_TESTE_CARREGAR"))
    LoadState();
  Uint32 t0 = SDL_GetTicks();
  char path[600];
  // Start menu screenshot (the game starts right after it in the test).
  g_paused = true;
  g_started = false;
  g_screen = kScreen_Main;
  DrawMenu();
  snprintf(path, sizeof(path), "%s_inicio.bmp", out);
  SaveBmp(g_ui, kUiPW, kUiPH, SDL_PIXELFORMAT_ABGR8888, path);
  g_paused = false;
  g_started = true;
  for (int i = 1; i <= frames; i++) {
    g_joy = ScriptedJoy(script, i, &g_ana[0][0], &g_ana[0][1]);
    retro_run();
    if (i == state_at)
      SaveState();
    if (every > 0 && i % every == 0) {
      SaveShot(out, i);
      fprintf(stderr, "[teste] frame %d, %.1f s\n", i, (SDL_GetTicks() - t0) / 1000.0);
    }
  }
  SaveShot(out, frames);
  if (getenv("PORTSROOM_TESTE_DET")) {
    size_t sz = retro_serialize_size();
    void *a = malloc(sz);
    bool sok = retro_serialize(a, sz);
    for (int runs = 1; runs <= 120; runs *= 2) {
      for (int i = 0; i < runs; i++) retro_run();
      size_t n = (size_t)g_frame_w * g_frame_h;
      uint32_t *f1 = malloc(n * 4);
      memcpy(f1, g_frame, n * 4);
      bool uok = retro_unserialize(a, sz);
      for (int i = 0; i < runs; i++) retro_run();
      size_t diff = 0;
      for (size_t i = 0; i < n; i++) diff += f1[i] != g_frame[i];
      fprintf(stderr, "[det] runs=%d ser=%d unser=%d diff=%zu/%zu\n", runs, sok, uok, diff, n);
      free(f1);
      retro_unserialize(a, sz);
    }
    free(a);
  }
  // Pause check: the game keeps running behind the menu, then closing the menu must put it
  // back exactly (same picture a few frames later as a run that never paused).
  size_t size = retro_serialize_size();
  void *ref = malloc(size);
  retro_serialize(ref, size);
  g_joy = 0;
  memset(g_ana, 0, sizeof(g_ana));
  // (4 frames: right after a state load the core repeats the previous picture once)
  for (int i = 0; i < 4; i++)
    retro_run();
  size_t fsz = (size_t)g_frame_w * g_frame_h * 4;
  uint32_t *expect = (uint32_t *)malloc(fsz);
  memcpy(expect, g_frame, fsz);
  retro_unserialize(ref, size);
  free(ref);
  for (int screen = 0; screen < 3; screen++) {
    SetPaused(true);
    g_screen = screen;
    g_ctl_item = screen ? 5 : 0;
    for (int i = 0; i < 60 && GameRuns(); i++) {
      g_joy = 0;
      retro_run();
    }
    DrawMenu();
    snprintf(path, sizeof(path), "%s_menu%d.bmp", out, screen);
    SaveBmp(g_ui, kUiPW, kUiPH, SDL_PIXELFORMAT_ABGR8888, path);
    SetPaused(false);
  }
  for (int i = 0; i < 4; i++)
    retro_run();
  bool same = (size_t)g_frame_w * g_frame_h * 4 == fsz && !memcmp(expect, g_frame, fsz);
  if (!same && (size_t)g_frame_w * g_frame_h * 4 == fsz) {
    size_t diff = 0;
    for (size_t i = 0; i < fsz / 4; i++) diff += expect[i] != g_frame[i];
    fprintf(stderr, "[teste] %zu de %zu pixels diferentes\n", diff, fsz / 4);
    snprintf(path, sizeof(path), "%s_pausa_esperado.bmp", out);
    SaveBmp(expect, g_frame_w, g_frame_h, SDL_PIXELFORMAT_ARGB8888, path);
    snprintf(path, sizeof(path), "%s_pausa_obtido.bmp", out);
    SaveBmp(g_frame, g_frame_w, g_frame_h, SDL_PIXELFORMAT_ARGB8888, path);
  }
  fprintf(stderr, "[teste] pausa volta ao mesmo quadro: %s\n", same ? "sim" : "NAO");
  free(expect);
  fprintf(stderr, "[teste] disco: %s\n", CdromId);
  return g_have_frame ? 0 : 1;
}

// ---------------------------------------------------------------- main

// Where the ini, saves/ and bios/ live: next to the .exe (Windows/Linux). On macOS an .app is
// read-only in spirit, so they go to ~/Library/Application Support/PortsRoom/<GAME_TITLE>/ and the
// disc is also looked for next to the .app.
static char g_data_dir[1100];

static void ChdirToExe(void) {
#ifdef __APPLE__
  char *base = SDL_GetBasePath();  // .../Game.app/Contents/Resources/
  if (base) {
    snprintf(g_res_dir, sizeof(g_res_dir), "%sjogo", base);
    snprintf(g_app_dir, sizeof(g_app_dir), "%s", base);
    char *app = strstr(g_app_dir, ".app/");
    if (app) {
      *app = 0;
      char *slash = strrchr(g_app_dir, '/');
      if (slash) *slash = 0;
    }
    SDL_free(base);
  }
  char *pref = SDL_GetPrefPath("PortsRoom", GAME_TITLE);
  if (pref) {
    snprintf(g_data_dir, sizeof(g_data_dir), "%s", pref);
    if (chdir(pref) != 0) {}
    SDL_free(pref);
  }
#else
  char *base = SDL_GetBasePath();
  if (base) {
    snprintf(g_data_dir, sizeof(g_data_dir), "%s", base);
#if !defined(_WIN32) && !defined(__APPLE__)
    snprintf(g_app_dir, sizeof(g_app_dir), "%s", base);
#endif
#ifdef _WIN32
    wchar_t wbase[MAX_PATH * 2];
    if (MultiByteToWideChar(CP_UTF8, 0, base, -1, wbase, MAX_PATH * 2))
      SetCurrentDirectoryW(wbase);
#else
    if (chdir(base) != 0) {}
#endif
    SDL_free(base);
  }
#endif
}

int main(int argc, char **argv) {
  int test_frames = 0;
  const char *test_out = NULL, *cmdline_disc = NULL;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--teste") && i + 2 < argc) {
      test_frames = atoi(argv[i + 1]);
      test_out = argv[i + 2];
      i += 2;
    } else {
      cmdline_disc = argv[i];
    }
  }
  if (test_frames) {
    SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
  } else {
    ChdirToExe();
  }
  g_quiet_log = !test_frames;
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
    fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
    return 1;
  }
  LoadSettings();
  MKDIR(SAVE_DIR);
  MKDIR(BIOS_DIR);
  static char save_dir[1300], bios_dir[1300];
  {
    snprintf(save_dir, sizeof(save_dir), "%s%s", g_data_dir, SAVE_DIR);
    snprintf(bios_dir, sizeof(bios_dir), "%s%s", g_data_dir, BIOS_DIR);
    g_save_dir_abs = save_dir;
    g_bios_dir_abs = bios_dir;
  }
  g_frame = (uint32_t *)calloc((size_t)kMaxFrameW * kMaxFrameH, 4);
  g_audio_volume_percent = g_cfg.volume;

  retro_set_environment(EnvCallback);
  retro_set_video_refresh(VideoCallback);
  retro_set_audio_sample(AudioSampleCallback);
  retro_set_audio_sample_batch(AudioBatchCallback);
  retro_set_input_poll(InputPollCallback);
  retro_set_input_state(InputStateCallback);
  retro_init();
  if (!FindDisc(cmdline_disc)) {
    retro_deinit();
    SDL_Quit();
    return 1;
  }
  retro_set_controller_port_device(0, RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_ANALOG, 1));  // DualShock
  retro_set_controller_port_device(1, RETRO_DEVICE_NONE);
  LoadCard();
  FillStartBackground();
  struct retro_system_av_info av;
  retro_get_system_av_info(&av);

  if (test_frames) {
    int r = RunSelfTest(test_frames, test_out);
    FlushCard(false);
    retro_unload_game();
    retro_deinit();
    SDL_Quit();
    return r;
  }

  g_window = SDL_CreateWindow(GAME_TITLE, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 960, 720,
                              SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
  if (g_window)
    g_renderer = SDL_CreateRenderer(g_window, -1, SDL_RENDERER_ACCELERATED);
  if (g_window && !g_renderer)
    g_renderer = SDL_CreateRenderer(g_window, -1, SDL_RENDERER_SOFTWARE);
  if (!g_renderer) {
    char msg[512];
    snprintf(msg, sizeof(msg), "Não consegui abrir a janela do jogo.\n\n%s", SDL_GetError());
    ShowError(msg);
    return 1;
  }
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
  ApplyFullscreen();
  g_paused = true;  // the start menu is the first screen
  SDL_AudioSpec want = { 0 }, have;
  want.freq = (int)(av.timing.sample_rate + 0.5);
  want.format = AUDIO_S16SYS;
  want.channels = 2;
  want.samples = 1024;
  g_audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
  if (g_audio_dev)
    SDL_PauseAudioDevice(g_audio_dev, 1);  // silent until "Jogar"
  UpdateAudioVolume();
  OpenGamepad();

  const Uint32 bytes_per_second = (Uint32)want.freq * 4;
  const Uint64 freq = SDL_GetPerformanceFrequency();
  Uint64 next = SDL_GetPerformanceCounter();
  Uint32 last_card_check = SDL_GetTicks();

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
        if (g_paused && g_waiting_for_key)
          PadCapture((PadBind){ kPB_Button, ev.cbutton.button, 0 });
        else if (g_paused)
          MenuPad(ev.cbutton.button);
        else if (ev.cbutton.button == SDL_CONTROLLER_BUTTON_GUIDE)
          SetPaused(true);
        break;
      case SDL_CONTROLLERAXISMOTION:
        if (g_paused && g_waiting_for_key && (ev.caxis.value > 24000 || ev.caxis.value < -24000))
          PadCapture((PadBind){ ev.caxis.value > 0 ? kPB_AxisPos : kPB_AxisNeg, ev.caxis.axis, 0 });
        break;
      case SDL_JOYBUTTONDOWN:
      case SDL_JOYHATMOTION:
      case SDL_JOYAXISMOTION:
        if (g_pad || !g_rawpad || !g_paused)
          break;  // a known pad uses the controller events above
        if (g_waiting_for_key) {
          if (ev.type == SDL_JOYBUTTONDOWN) {
            PadCapture((PadBind){ kPB_JButton, ev.jbutton.button, 0 });
          } else if (ev.type == SDL_JOYHATMOTION) {
            int v = ev.jhat.value;
            int d = v & SDL_HAT_UP ? SDL_HAT_UP : v & SDL_HAT_DOWN ? SDL_HAT_DOWN : v & SDL_HAT_LEFT ? SDL_HAT_LEFT : v & SDL_HAT_RIGHT ? SDL_HAT_RIGHT : 0;
            if (d) PadCapture((PadBind){ kPB_JHat, ev.jhat.hat, d });
          } else {
            int a = ev.jaxis.axis, v = ev.jaxis.value, rest = a < 32 ? g_axis_rest[a] : 0;
            if ((v > 24000 || v < -24000) && abs(v - rest) > 20000)
              PadCapture((PadBind){ v > 0 ? kPB_JAxisPos : kPB_JAxisNeg, a, 0 });
          }
        } else {
          MenuRawPad(&ev);
        }
        break;
      case SDL_CONTROLLERDEVICEADDED:
      case SDL_JOYDEVICEADDED:
        OpenGamepad();
        break;
      case SDL_CONTROLLERDEVICEREMOVED:
      case SDL_JOYDEVICEREMOVED:
        CloseGamepadIfGone();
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
      if (g_pending_load) {
        g_pending_load = false;
        LoadState();
      }
    }
    Present();
    UpdateTitle();

    if (!g_paused && SDL_GetTicks() - last_card_check > 3000) {
      FlushCard(false);
      last_card_check = SDL_GetTicks();
    }

    // Keep the audio queue short; drop it if it ever piles up.
    if (g_audio_dev && SDL_GetQueuedAudioSize(g_audio_dev) > bytes_per_second / 4)
      SDL_ClearQueuedAudio(g_audio_dev);

    // Pace to the PlayStation frame rate, letting the audio queue nudge us so sound never starves.
    double fps = av.timing.fps > 1 ? av.timing.fps : 60.0;
    double frame_seconds = 1.0 / fps;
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

  FlushCard(true);
  SaveSettings();
  if (g_pad)
    SDL_GameControllerClose(g_pad);
  if (g_rawpad)
    SDL_JoystickClose(g_rawpad);
  if (g_audio_dev)
    SDL_CloseAudioDevice(g_audio_dev);
  retro_unload_game();
  retro_deinit();
  SDL_Quit();
  return 0;
}
