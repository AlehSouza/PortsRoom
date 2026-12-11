// PortsRoom: Majora's Mask settings for the shared N64 frontend (ports/n64-common).
#define GAME_TITLE "The Legend of Zelda - Majora's Mask"
#define GAME_ROM_NAME "ZELDA MAJORA'S MASK"
// PortsRoom standard: start menu first (Jogar/Controles/Volume/Idioma), Esc pauses with the
// music lowered.
#define GAME_START_MENU 1
#define GAME_MENU_SMALL "The Legend of Zelda"
#define GAME_MENU_BIG "MAJORA'S MASK"
#define GAME_MENU_BG1 0x2a0c3a  // purple sky
#define GAME_MENU_BG2 0x080210
// Our PT-BR translation (traducao/*.json, see n64-common/src/zelda_texto.c), for the USA ROM.
#define GAME_TEXTO_DMADATA 0x1A500      // ROM offset of the file table
#define GAME_TEXTO_FONT_DMA 28          // nes_font_static
#define GAME_TEXTO_MSG_VROM 0xAD1000    // message_data_static
#define GAME_TEXTO_TABLE 0x801C6B98     // message table inside "code" (RDRAM)
