// PortsRoom: the start/pause menu.
// - It is the first screen: the game (and its opening cutscene) only starts on "Jogar".
// - Esc (or the gamepad Guide button) pauses the game and opens it again; the game picture
//   freezes behind it and the music plays at a lower volume.
// - Items: Jogar/Continuar, Salvar and Carregar (3 save-state slots, anywhere in the game),
//   Controles (rebind the keyboard) and Volume (0-100).
//   Volume and controls are saved to the ini (PORTSROOM_INI_NAME). The menu is in Portuguese only.
// Text is drawn with the game's own dialogue font, so it matches the game's look and has
// the accented letters when the PT-BR base ROM was used.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include <sys/stat.h>
#include <time.h>
#include "types.h"
#include "variables.h"
#include "zelda_rtl.h"
#include "config.h"
#include "util.h"
#include "assets.h"
#include "portsroom_menu.h"

enum { kScreen_Main, kScreen_Controls, kScreen_Slots };
enum { kItem_Play, kItem_Save, kItem_Load, kItem_Controls, kItem_Volume, kItem_Max };
enum { kNumSlots = 3 };  // stored as saves/save0.sav .. save2.sav (same files as F1-F3)
enum { kNumControls = 12, kCtl_Reset = kNumControls, kCtl_Back, kCtl_Count };
enum { kPausedVolumePercent = 35 };

static bool g_menu_active, g_game_started, g_waiting_for_key;
static int g_menu_screen, g_menu_item, g_ctl_item, g_slot_item;
static bool g_slot_saving;  // slots screen: true = Salvar, false = Carregar
static char g_toast[48];
static uint32 g_toast_until;

typedef struct UiText {
  const char *play, *resume, *save, *load, *controls, *volume, *back, *reset, *press_key, *paused;
  const char *slot, *empty, *saved, *loaded, *no_save;
  const char *control_names[kNumControls];
} UiText;

static const UiText kUiText = {
  "Jogar", "Continuar", "Salvar", "Carregar", "Controles", "Volume", "Voltar",
  "Restaurar padrão", "Aperte uma tecla...", "Pausado",
  "Slot", "vazio", "Jogo salvo no slot %d", "Slot %d carregado", "Slot %d está vazio",
  { "Cima", "Baixo", "Esquerda", "Direita", "Select", "Start",
    "A", "B", "X", "Y", "L", "R" },
};

// The items shown depend on whether the game is running (Salvar only makes sense in game).
static int MenuItems(int *items) {
  int n = 0;
  items[n++] = kItem_Play;
  if (g_game_started)
    items[n++] = kItem_Save;
  items[n++] = kItem_Load;
  items[n++] = kItem_Controls;
  items[n++] = kItem_Volume;
  return n;
}

static void ShowToast(const char *fmt, int slot) {
  snprintf(g_toast, sizeof(g_toast), fmt, slot);
  g_toast_until = SDL_GetTicks() + 2500;
}

static void SlotPath(int slot, char *buf, size_t size) {
  snprintf(buf, size, "saves/save%d.sav", slot);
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
    strftime(buf, size, "%d-%m  %Hh%M", tm);  // the game font has no / or :
  else
    snprintf(buf, size, "?");
  return true;
}

void PortsMenu_Init(void) {
  g_menu_active = true;
  g_game_started = false;
  g_menu_screen = kScreen_Main;
  g_menu_item = kItem_Play;
}

bool PortsMenu_IsActive(void) {
  return g_menu_active;
}

bool PortsMenu_GameRunning(void) {
  return !g_menu_active;
}

static void OpenPauseMenu(void) {
  g_menu_active = true;
  g_menu_screen = kScreen_Main;
  g_menu_item = kItem_Play;
  g_waiting_for_key = false;
}

static void CloseMenu(void) {
  g_menu_active = false;
  g_game_started = true;
  g_waiting_for_key = false;
}

// ---------------------------------------------------------------- settings

int PortsMenu_MixerVolume(void) {
  int v = g_config.volume * SDL_MIX_MAXVOLUME / 100;
  if (g_menu_active && g_game_started)
    v = v * kPausedVolumePercent / 100;  // paused: keep the music, but quieter
  return v;
}

// Rewrites "key = value" in the given section of the ini, or adds it at the end of the
// section. A commented-out "# key = ..." line is reused only if there is no active one.
static void SaveIniValue(const char *section, const char *key, const char *value) {
  size_t length = 0;
  char *text = (char *)ReadWholeFile(PORTSROOM_INI_NAME, &length);
  if (!text)
    return;
  char line[160];
  snprintf(line, sizeof(line), "%s = %s", key, value);
  size_t section_len = strlen(section), key_len = strlen(key);

  // Pass 0 looks for an active line, pass 1 writes the file.
  bool has_active = false;
  for (int pass = 0; pass < 2; pass++) {
    FILE *f = NULL;
    if (pass == 1 && !(f = fopen(PORTSROOM_INI_NAME, "wb")))
      break;
    bool done = false, in_section = false;
    const char *nl = "\n";
    char *p = text, *end = text + length;
    while (p < end) {
      char *eol = memchr(p, '\n', end - p);
      char *next = eol ? eol + 1 : end;
      size_t n = next - p;
      nl = (n >= 2 && p[n - 2] == '\r') ? "\r\n" : "\n";
      if (p[0] == '[') {
        if (in_section && !done && f) {
          fprintf(f, "%s%s%s", line, nl, nl);
          done = true;
        }
        in_section = (strncmp(p, section, section_len) == 0);
      }
      const char *q = p;
      bool commented = (q[0] == '#');
      if (commented) for (q++; *q == ' '; q++) {}
      bool match = in_section && !done && strncmp(q, key, key_len) == 0 &&
                   (q[key_len] == ' ' || q[key_len] == '=') && (!commented || !has_active);
      if (pass == 0 && match && !commented)
        has_active = true;
      if (f) {
        if (match) {
          fprintf(f, "%s%s", line, nl);
          done = true;
        } else {
          fwrite(p, 1, n, f);
        }
      }
      p = next;
    }
    if (f) {
      if (!done && in_section)
        fprintf(f, "%s%s", line, nl);
      else if (!done)
        fprintf(f, "%s%s%s%s%s", nl, section, nl, line, nl);
      fclose(f);
    }
  }
  free(text);
}

static void ChangeVolume(int delta) {
  int v = g_config.volume + delta;
  g_config.volume = v < 0 ? 0 : v > 100 ? 100 : v;
  char buf[8];
  snprintf(buf, sizeof(buf), "%d", g_config.volume);
  SaveIniValue("[Sound]", "Volume", buf);
}

static void SaveControls(void) {
  char buf[160] = { 0 };
  for (int i = 0; i < kNumControls; i++) {
    const char *name = SDL_GetKeyName(Config_GetControlKey(i));
    if (strlen(buf) + strlen(name) + 3 >= sizeof(buf))
      break;
    if (i) strcat(buf, ", ");
    strcat(buf, name);
  }
  SaveIniValue("[KeyMap]", "Controls", buf);
}

// ---------------------------------------------------------------- input

static void UseSlot(int slot) {
  char info[32];
  if (g_slot_saving) {
    ZeldaApuLock();
    SaveLoadSlot(kSaveLoad_Save, slot);
    ZeldaApuUnlock();
    ShowToast(kUiText.saved, slot + 1);
    g_menu_screen = kScreen_Main;
  } else if (!SlotInfo(slot, info, sizeof(info))) {
    ShowToast(kUiText.no_save, slot + 1);
  } else {
    ZeldaApuLock();
    SaveLoadSlot(kSaveLoad_Load, slot);
    ZeldaApuUnlock();
    ShowToast(kUiText.loaded, slot + 1);
    CloseMenu();
  }
}

static void NavigateSlots(int action) {
  switch (action) {
  case kMenuAction_Up: g_slot_item = (g_slot_item + kNumSlots) % (kNumSlots + 1); break;
  case kMenuAction_Down: g_slot_item = (g_slot_item + 1) % (kNumSlots + 1); break;
  case kMenuAction_Back: g_menu_screen = kScreen_Main; break;
  case kMenuAction_Ok:
    if (g_slot_item < kNumSlots)
      UseSlot(g_slot_item);
    else
      g_menu_screen = kScreen_Main;
    break;
  }
}

static void NavigateControls(int action) {
  switch (action) {
  case kMenuAction_Up: g_ctl_item = (g_ctl_item + kCtl_Count - 1) % kCtl_Count; break;
  case kMenuAction_Down: g_ctl_item = (g_ctl_item + 1) % kCtl_Count; break;
  case kMenuAction_Back: g_menu_screen = kScreen_Main; break;
  case kMenuAction_Ok:
    if (g_ctl_item < kNumControls) {
      g_waiting_for_key = true;
    } else if (g_ctl_item == kCtl_Reset) {
      Config_ResetControlKeys();
      SaveControls();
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
  case kMenuAction_Up: g_menu_item = (g_menu_item + n - 1) % n; break;
  case kMenuAction_Down: g_menu_item = (g_menu_item + 1) % n; break;
  case kMenuAction_Left:
    if (item == kItem_Volume) ChangeVolume(-10);
    break;
  case kMenuAction_Right:
    if (item == kItem_Volume) ChangeVolume(+10);
    break;
  case kMenuAction_Back:
    if (g_game_started)
      CloseMenu();
    break;
  case kMenuAction_Ok:
    switch (item) {
    case kItem_Play: CloseMenu(); break;
    case kItem_Save: case kItem_Load:
      g_slot_saving = (item == kItem_Save);
      g_slot_item = 0;
      g_menu_screen = kScreen_Slots;
      break;
    case kItem_Controls: g_menu_screen = kScreen_Controls; g_ctl_item = 0; break;
    case kItem_Volume: ChangeVolume(+10); break;
    }
    break;
  }
}

bool PortsMenu_HandleKey(int key) {
  if (!g_menu_active) {
    if (key == SDLK_ESCAPE) {
      OpenPauseMenu();
      return true;
    }
    return false;
  }
  if (g_waiting_for_key) {
    g_waiting_for_key = false;
    if (key != SDLK_ESCAPE) {
      Config_SetControlKey(g_ctl_item, key);
      SaveControls();
    }
    return true;
  }
  // The keys the player bound to the SNES controls also drive the menu (e.g. WASD).
  static const int8 kControlToAction[kNumControls] = {
    kMenuAction_Up, kMenuAction_Down, kMenuAction_Left, kMenuAction_Right, -1, kMenuAction_Ok,
    kMenuAction_Ok, kMenuAction_Back, -1, -1, -1, -1,
  };
  for (int i = 0; i < kNumControls; i++) {
    if (kControlToAction[i] >= 0 && key == Config_GetControlKey(i)) {
      Navigate(kControlToAction[i]);
      return true;
    }
  }
  switch (key) {
  case SDLK_UP: Navigate(kMenuAction_Up); break;
  case SDLK_DOWN: Navigate(kMenuAction_Down); break;
  case SDLK_LEFT: Navigate(kMenuAction_Left); break;
  case SDLK_RIGHT: Navigate(kMenuAction_Right); break;
  case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: Navigate(kMenuAction_Ok); break;
  case SDLK_ESCAPE: case SDLK_BACKSPACE: Navigate(kMenuAction_Back); break;
  default: return false;
  }
  return true;
}

bool PortsMenu_HandleGamepadButton(int button) {
  if (!g_menu_active) {
    if (button == SDL_CONTROLLER_BUTTON_GUIDE) {
      OpenPauseMenu();
      return true;
    }
    return false;
  }
  if (g_waiting_for_key) {
    if (button == SDL_CONTROLLER_BUTTON_B || button == SDL_CONTROLLER_BUTTON_BACK)
      g_waiting_for_key = false;  // cancel; gamepad buttons are set in the ini
    return true;
  }
  switch (button) {
  case SDL_CONTROLLER_BUTTON_DPAD_UP: Navigate(kMenuAction_Up); break;
  case SDL_CONTROLLER_BUTTON_DPAD_DOWN: Navigate(kMenuAction_Down); break;
  case SDL_CONTROLLER_BUTTON_DPAD_LEFT: Navigate(kMenuAction_Left); break;
  case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: Navigate(kMenuAction_Right); break;
  case SDL_CONTROLLER_BUTTON_A: case SDL_CONTROLLER_BUTTON_START: Navigate(kMenuAction_Ok); break;
  case SDL_CONTROLLER_BUTTON_B: case SDL_CONTROLLER_BUTTON_BACK:
  case SDL_CONTROLLER_BUTTON_GUIDE: Navigate(kMenuAction_Back); break;
  default: break;
  }
  return true;  // swallow every button while the menu is open
}

// ---------------------------------------------------------------- drawing


typedef struct DrawCtx {
  uint8 *pixels;
  int pitch, scale, width, height;  // width/height in SNES pixels
  const uint8 *font, *widths;
  int num_chars;
} DrawCtx;

static void FillRect(DrawCtx *c, int x, int y, int w, int h, uint32 color) {
  for (int yy = y * c->scale; yy < (y + h) * c->scale; yy++) {
    if (yy < 0 || yy >= c->height * c->scale) continue;
    uint32 *row = (uint32 *)(c->pixels + yy * c->pitch);
    for (int xx = x * c->scale; xx < (x + w) * c->scale; xx++)
      if (xx >= 0 && xx < c->width * c->scale)
        row[xx] = color;
  }
}

static void DimScreen(DrawCtx *c) {
  for (int y = 0; y < c->height * c->scale; y++) {
    uint32 *row = (uint32 *)(c->pixels + y * c->pitch);
    for (int x = 0; x < c->width * c->scale; x++)
      row[x] = (row[x] >> 2) & 0x3f3f3f;
  }
}

// Maps one UTF-8 code point to the game's alphabet index (USA layout). -1 if not drawable.
static int CharToGlyph(DrawCtx *c, uint32 cp) {
  if (cp >= 'A' && cp <= 'Z') return cp - 'A';
  if (cp >= 'a' && cp <= 'z') return cp - 'a' + 26;
  if (cp >= '0' && cp <= '9') return cp - '0' + 52;
  switch (cp) {
  case '!': return 62; case '?': return 63; case '-': return 64; case '.': return 65;
  case ',': return 66; case '>': return 68; case ' ': return 89; case '<': return 90;
  case ':': return 65;  // no colon in the font
  case '(': case ')': case '\'': case '"': case '/': case '+': case '=': return 89;
  }
  // Accented letters only exist in the PT-BR font (100 glyphs). Otherwise drop the accent.
  if (c->num_chars >= 100) {
    switch (cp) {
    case 0xEA: return 69; case 0xE3: return 70; case 0xE9: return 71; case 0xFA: return 72;
    case 0xF3: return 73; case 0xED: return 81; case 0xE7: return 96; case 0xE1: return 97;
    case 0xE2: return 98; case 0xF5: return 99;
    }
  }
  switch (cp) {
  case 0xE1: case 0xE0: case 0xE2: case 0xE3: return 'a' - 'a' + 26;
  case 0xE9: case 0xEA: return 'e' - 'a' + 26;
  case 0xED: return 'i' - 'a' + 26;
  case 0xF3: case 0xF4: case 0xF5: return 'o' - 'a' + 26;
  case 0xFA: return 'u' - 'a' + 26;
  case 0xE7: return 'c' - 'a' + 26;
  }
  return -1;
}

static uint32 NextCodePoint(const char **s) {
  const uint8 *p = (const uint8 *)*s;
  uint32 cp = *p++;
  if (cp >= 0xC0 && (*p & 0xC0) == 0x80)
    cp = ((cp & 0x1F) << 6) | (*p++ & 0x3F);
  *s = (const char *)p;
  return cp;
}

static int TextWidth(DrawCtx *c, const char *s) {
  int w = 0;
  while (*s) {
    int g = CharToGlyph(c, NextCodePoint(&s));
    if (g >= 0 && g < c->num_chars)
      w += c->widths[g];
  }
  return w;
}

static void DrawGlyphRow(DrawCtx *c, int x, int y, const uint8 *tile, uint32 fill, uint32 outline) {
  for (int r = 0; r < 8; r++) {
    uint8 d0 = tile[r * 2], d1 = tile[r * 2 + 1];
    for (int px = 0; px < 8; px++) {
      int v = ((d0 >> (7 - px)) & 1) | (((d1 >> (7 - px)) & 1) << 1);
      if (v)
        FillRect(c, x + px, y + r, 1, 1, v == 2 ? fill : v == 1 ? outline : 0x808080);
    }
  }
}

static int DrawText(DrawCtx *c, int x, int y, const char *s, uint32 fill) {
  while (*s) {
    int g = CharToGlyph(c, NextCodePoint(&s));
    if (g < 0 || g >= c->num_chars)
      continue;
    int tile = (g & 0x70) * 2 + (g & 0xf);
    DrawGlyphRow(c, x, y, c->font + tile * 16, fill, 0x101830);
    DrawGlyphRow(c, x, y + 8, c->font + (tile + 16) * 16, fill, 0x101830);
    x += c->widths[g];
  }
  return x;
}

static void DrawCentered(DrawCtx *c, int y, const char *s, uint32 fill) {
  DrawText(c, (c->width - TextWidth(c, s)) / 2, y, s, fill);
}

static void DrawBox(DrawCtx *c, int x, int y, int w, int h) {
  FillRect(c, x - 2, y - 2, w + 4, h + 4, 0xd8b048);
  FillRect(c, x, y, w, h, 0x102048);
}


void PortsMenu_Draw(uint8 *pixels, int pitch, int snes_width, int snes_height, int scale) {
  bool toast = g_toast[0] && !SDL_TICKS_PASSED(SDL_GetTicks(), g_toast_until);
  if (!g_menu_active && !toast)
    return;
  DrawCtx c = { pixels, pitch, scale, snes_width, snes_height };
  MemBlk widths = FindIndexInMemblk(g_zenv.dialogue_font_blk, 1);
  c.font = FindIndexInMemblk(g_zenv.dialogue_font_blk, 0).ptr;
  c.widths = widths.ptr;
  c.num_chars = (int)widths.size;

  if (toast) {
    int w = TextWidth(&c, g_toast) + 16, y = c.height - 30;
    if (g_menu_active)
      DimScreen(&c);
    DrawBox(&c, (c.width - w) / 2, y, w, 18);
    DrawCentered(&c, y + 1, g_toast, 0xf8d830);
    if (!g_menu_active)
      return;
  } else {
    DimScreen(&c);
  }
  const uint32 kWhite = 0xf8f8f8, kYellow = 0xf8d830, kGray = 0x98a0b8;
  const UiText *t = &kUiText;

  if (g_menu_screen == kScreen_Main) {
    int items[kItem_Max], n = MenuItems(items);
    int bw = 170, bh = 32 + n * 22, bx = (c.width - bw) / 2, by = (c.height - bh) / 2 - 8;
    DrawBox(&c, bx, by, bw, bh);
    DrawCentered(&c, by + 6, g_game_started ? t->paused : "A Link to the Past", kGray);
    char vol[48];
    snprintf(vol, sizeof(vol), "%s  < %d >", t->volume, g_config.volume);
    for (int i = 0; i < n; i++) {
      const char *label = items[i] == kItem_Play ? (g_game_started ? t->resume : t->play) :
                          items[i] == kItem_Save ? t->save : items[i] == kItem_Load ? t->load :
                          items[i] == kItem_Controls ? t->controls : vol;
      int y = by + 28 + i * 22;
      bool sel = (i == g_menu_item);
      int x = bx + 30;
      if (sel)
        DrawText(&c, x - 14, y, ">", kYellow);
      DrawText(&c, x, y, label, sel ? kYellow : kWhite);
    }
  } else if (g_menu_screen == kScreen_Slots) {
    int bw = 190, bh = 30 + (kNumSlots + 1) * 22, bx = (c.width - bw) / 2, by = (c.height - bh) / 2 - 8;
    DrawBox(&c, bx, by, bw, bh);
    DrawCentered(&c, by + 4, g_slot_saving ? t->save : t->load, kYellow);
    for (int i = 0; i <= kNumSlots; i++) {
      int y = by + 26 + i * 22;
      bool sel = (i == g_slot_item);
      uint32 color = sel ? kYellow : kWhite;
      if (sel)
        DrawText(&c, bx + 8, y, ">", kYellow);
      if (i < kNumSlots) {
        char label[16], info[32];
        snprintf(label, sizeof(label), "%s %d", t->slot, i + 1);
        DrawText(&c, bx + 22, y, label, color);
        bool used = SlotInfo(i, info, sizeof(info));
        DrawText(&c, bx + 76, y, used ? info : t->empty, used ? color : kGray);
      } else {
        DrawText(&c, bx + 22, y, t->back, color);
      }
    }
  } else {
    int row = 13, bw = 200, bh = 20 + kCtl_Count * row + 6;
    int bx = (c.width - bw) / 2, by = (c.height - bh) / 2;
    DrawBox(&c, bx, by, bw, bh);
    DrawCentered(&c, by + 2, t->controls, kYellow);
    for (int i = 0; i < kCtl_Count; i++) {
      int y = by + 18 + i * row;
      bool sel = (i == g_ctl_item);
      uint32 color = sel ? kYellow : kWhite;
      if (sel)
        DrawText(&c, bx + 6, y, ">", kYellow);
      if (i < kNumControls) {
        DrawText(&c, bx + 20, y, t->control_names[i], color);
        const char *key = (sel && g_waiting_for_key) ? t->press_key : SDL_GetKeyName(Config_GetControlKey(i));
        DrawText(&c, bx + 96, y, key, sel && g_waiting_for_key ? kGray : color);
      } else {
        DrawText(&c, bx + 20, y, i == kCtl_Reset ? t->reset : t->back, color);
      }
    }
  }
}
