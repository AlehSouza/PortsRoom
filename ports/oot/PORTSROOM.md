# The Legend of Zelda: Ocarina of Time — port para Windows (PortsRoom)

Base escolhida pelo xande: a ROM **"Ocarina of Time Redux (T1.8)" em PT-BR** (romsportugues.com),
feita em cima da americana N64 v1.0. O Ship of Harkinian (port da decompilação) só aceita ROMs
originais, então este port leva um **núcleo de Nintendo 64 embutido no .exe**, no mesmo modelo dos
ports de SNES: o [mupen64plus-libretro-nx](https://github.com/libretro/mupen64plus-libretro-nx)
(GPLv2, commit `8623e49`, renderizador GLideN64 em OpenGL 3.3, recompilador dinâmico) linkado
estaticamente, com um frontend SDL2 próprio. Núcleo, frontend e build ficam em
[`ports/n64-common`](../n64-common); aqui ficam só `src/game.h`, o ícone e o LEIA-ME.

**Regra do repositório:** nenhuma ROM, save ou build com o jogo entra no git (`ports/.gitignore`).

## O que tem

- Sem menu inicial (pedido do xande): o jogo abre direto na intro.
- Esc (ou Guide no controle) pausa e abre um menu por cima da imagem congelada: Continuar,
  Controles (troca das 19 teclas, com "Restaurar padrão"), Volume, Tela cheia, Salvar/Carregar
  estado, Sair. O menu é desenhado na CPU (font8x8) e copiado com glBlitFramebuffer, salvando e
  restaurando o estado de GL que o GLideN64 guarda em cache. F5 salva estado, F9 carrega.
  F11 ou Alt+Enter: tela cheia. Imagem 4:3 centralizada, render interno 1280x960 (ajustável no .ini).
- Save do cartucho (SRAM) em `saves/cartucho.sav`, gravado alguns segundos depois de cada
  mudança e ao fechar. Patch nosso (`n64-common/patches/0001-zelda-savetype.patch`): ROMs de OoT que
  não estão no banco do mupen (hacks/traduções) usam SRAM em vez de EEPROM.
- Teclado (WASD = analógico, K = A, J = B, Q = Z, E = R, Tab = L, Enter = Start, setas = C,
  Shift = andar devagar) e controles de Xbox/PlayStation (analógico direito = C). Teclas no .ini.
- Teste sem janela no Linux: `./build_windows.sh --linux`, depois com Xvfb:
  `PORTSROOM_TESTE_A_CADA=100 PORTSROOM_TESTE_TECLAS="1300:S,1306:" build/linux/oot --teste 2000 shot rom.z64`.

## ROMs (verificadas em 2026-12-08)

| ROM | SHA-1 |
|---|---|
| OoT Redux (T1.8) PT-BR — a usada | `db757847a2a506d9012c104c7ac2b10c87026cb5` |
| OoT Redux Master Quest (T1.8) PT-BR | `6d360761696d9da4645ff12f241865a96e34b31e` |

Varredura das duas: cabeçalho N64 válido, checksum de boot CIC-6105 confere, 1510 arquivos na
tabela interna (dmadata) todos dentro dos limites e nenhum byte fora deles (só zeros no fim).
Sem executáveis, scripts ou arquivos compactados embutidos.
