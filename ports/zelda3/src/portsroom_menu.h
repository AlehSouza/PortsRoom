// PortsRoom: start menu (Jogar / Controles / Volume / Idioma) shown before the save selection.
#ifndef ZELDA3_PORTSROOM_MENU_H_
#define ZELDA3_PORTSROOM_MENU_H_

#include "types.h"

enum {
  kMenuAction_Up, kMenuAction_Down, kMenuAction_Left, kMenuAction_Right,
  kMenuAction_Ok, kMenuAction_Back,
};

void PortsMenu_Init(void);
bool PortsMenu_IsActive(void);
// Return true when the menu consumed the event.
bool PortsMenu_HandleKey(int key);
bool PortsMenu_HandleGamepadButton(int button);
// Filters the joypad state passed to the game (no input while the menu is open).
int PortsMenu_FilterInput(int inputs);
// Volume chosen in the menu, scaled for SDL_MixAudioFormat (0..SDL_MIX_MAXVOLUME).
int PortsMenu_MixerVolume(void);
void PortsMenu_Draw(uint8 *pixels, int pitch, int snes_width, int snes_height, int scale);

#endif  // ZELDA3_PORTSROOM_MENU_H_
