#ifndef PORTSROOM_FIRSTRUN_H_
#define PORTSROOM_FIRSTRUN_H_

#include <stdbool.h>

// Windows public build only: asks for the player's ROM and creates zelda3_assets.dat with the
// embedded extractor. Returns true when the file was created.
bool PortsRoom_BuildAssetsFromRom(void);

#endif  // PORTSROOM_FIRSTRUN_H_
