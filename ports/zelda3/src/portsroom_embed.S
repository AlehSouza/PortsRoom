// PortsRoom: data linked into the executable.
// - zelda3.ini (always): written next to the executable on first launch if missing.
// - zelda3_assets.dat (only with ZELDA3_EMBEDDED_ASSETS): PRIVATE single-file builds made from
//   the player's own ROM. Never publish a build that contains the assets.
// - portsroom_extract.exe (only with PORTSROOM_EMBED_EXTRACTOR): public Windows build. The asset
//   extractor (Python code frozen with PyInstaller, no game data) run on first launch.
#if defined(_WIN32)
  .section .rdata,"dr"
#elif defined(__APPLE__)
  .const_data
#else
  .section .rodata
#endif

#if defined(__APPLE__)
#define SYM(x) _##x
#else
#define SYM(x) x
#endif

  .global SYM(zelda3_default_ini)
  .global SYM(zelda3_default_ini_end)
SYM(zelda3_default_ini):
  .incbin "zelda3.ini"
SYM(zelda3_default_ini_end):

#if defined(ZELDA3_EMBEDDED_ASSETS)
  .balign 16
  .global SYM(zelda3_embedded_assets)
  .global SYM(zelda3_embedded_assets_end)
SYM(zelda3_embedded_assets):
  .incbin ZELDA3_ASSETS_PATH
SYM(zelda3_embedded_assets_end):
#endif

#if defined(PORTSROOM_EMBED_EXTRACTOR)
  .balign 16
  .global SYM(portsroom_extractor)
  .global SYM(portsroom_extractor_end)
SYM(portsroom_extractor):
  .incbin PORTSROOM_EXTRACTOR_PATH
SYM(portsroom_extractor_end):
#endif

#if defined(__linux__) && defined(__ELF__)
  .section .note.GNU-stack,"",%progbits
#endif
