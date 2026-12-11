// PortsRoom: a game's own translation (our text, no game data) linked into the executable.
// Built by build_game.sh from <game>/traducao/*.json with tools/gerar_texto.py.
#if defined(_WIN32)
  .section .rdata,"dr"
#else
  .section .rodata
#endif
  .balign 16
  .global portsroom_texto
  .global portsroom_texto_end
portsroom_texto:
  .incbin PORTSROOM_TEXTO_PATH
portsroom_texto_end:
#if defined(__linux__) && defined(__ELF__)
  .section .note.GNU-stack,"",%progbits
#endif
