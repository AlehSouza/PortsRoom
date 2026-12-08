// PortsRoom: the owner's ROM linked into the executable, for PRIVATE builds only
// (build_windows.sh --private-with-rom). Never publish an .exe built this way.
#if defined(_WIN32)
  .section .rdata,"dr"
#else
  .section .rodata
#endif
  .balign 16
  .global portsroom_rom
  .global portsroom_rom_end
portsroom_rom:
  .incbin PORTSROOM_ROM_PATH
portsroom_rom_end:
#if defined(__linux__) && defined(__ELF__)
  .section .note.GNU-stack,"",%progbits
#endif
