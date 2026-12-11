# psp-common — frontend e build compartilhados dos ports de PSP

- `src/frontend.c`: SDL2 + OpenGL 3.3 core, menu padrão do Port's Room (com Idioma do jogo e
  Resolução), pausa com música baixa via estado serializado, acha a ISO e confere o serial.
- `build_game.sh`: baixa o PPSSPP (tag fixa), aplica `patches/`, compila o FFmpeg e o zlib com
  MinGW, compila o núcleo libretro como biblioteca estática e linka um .exe sem DLLs.
- `patches/`: 0001 tira o dx9sdk do MinGW, 0002 desliga o asm do zstd (o Makefile arquivaria o .S
  cru), 0003 evita o travamento do PPSSPP ao serializar com a thread de emulação parada num
  readback (a pausa pedia o estado e as duas threads ficavam esperando uma a outra).
- `tools/empacotar_sistema.py`: empacota os dados do PPSSPP que vão dentro do .exe.

Jogo novo de PSP = pasta com `build_windows.sh`, `src/game.h` (GAME_DISC_IDS, GAME_LANGS,
GAME_DEFAULT_KEYS, GAME_LABELS_PT/EN...), `src/<id>.ico` e `LEIA-ME.txt`. Veja `ports/gow`.
