// PortsRoom: the PPSSPP data files (fonts, compat.ini, VFPU tables...) linked into the
// executable as one .xz (tools/empacotar_sistema.py). No game data in here.
#if defined(_WIN32)
  .section .rdata,"dr"
#else
  .section .rodata
#endif
  .balign 16
  .global portsroom_sistema
  .global portsroom_sistema_end
portsroom_sistema:
  .incbin PORTSROOM_SISTEMA_PATH
portsroom_sistema_end:
#if defined(__linux__) && defined(__ELF__)
  .section .note.GNU-stack,"",%progbits
#endif
